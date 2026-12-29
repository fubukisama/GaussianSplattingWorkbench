"""Run after bench.py compare from same private directory. Synthetic data only."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import time
from types import SimpleNamespace

from bench import BASE, ALT, OUT, FIX, WORKER, INIT, command, digest, snapshot, write


def driver(root, scenario, *args):
    return subprocess.run([sys.executable, "-B", Path(__file__).resolve(), scenario, *args],
                          cwd=root, check=True, capture_output=True, timeout=45).stdout


def identity(dataset):
    from native.backend.training_batch_plan import _source_fingerprints
    from native.worker.training_checkpoint import training_identity
    spec = SimpleNamespace(source_path=str(dataset), model_path="unused",
                           _gsw_camera_contract={"schema": "gsw.training_camera_contract/1"})
    value = training_identity(spec, SimpleNamespace(), SimpleNamespace())
    print(json.dumps({"checkpoint": value, "batch": _source_fingerprints(Path.cwd(), None)}))


def grid():
    """Differential cases including held out views, off-axis poses, and the cancel callback."""
    from native.backend.initialization import check_initialization_visibility as query, InitializationError
    import numpy as np
    import math
    rng = np.random.RandomState(81)
    norm = {"s": .875, "R": [[0., -1., 0.], [1., 0., 0.], [0., 0., 1.]], "t": [.3, -.2, .04]}
    views = []
    for i in range(10):
        angle, tilt = i * .24 - 1., i * .09
        c, s, t, u = math.cos(angle), math.sin(angle), math.cos(tilt), math.sin(tilt)
        views.append({"view_id": str(i), "width": 63, "height": 47, "split": ("val" if i == 4 else
                      "test" if i == 0 else "train"), "K": [[37., 0., 30.25], [0., 40., 23.5], [0., 0., 1.]],
                      "c2w_opencv": [[c, s*u, s*t, i*.041], [0., t, -u, .036], [-s, c*u, c*t, -.25],
                                     [0., 0., 0., 1.]]})
    data = {"views": views}
    for n in (1, 3, 4, 7, 8, 15, 16, 17, 32, 127, 1024, 4097, 65536):
        xyz = rng.normal(size=(n, 3))
        for res in (-1, 1, 2, 4, 8, 53):
            result = query(data, xyz, norm, res)
            assert len(result["per_view"]) == 8
            print(json.dumps(result, sort_keys=True, allow_nan=False))
    polls = []
    def stop():
        polls.append(True)
        return len(polls) == 7
    try:
        query(data, xyz, norm, 1, stop)
    except InitializationError as ex:
        assert ex.code == "camera_import_cancelled" and len(polls) == 7
    else:
        raise AssertionError("cancel ignored")


def probe():
    sys.path.insert(0, str(BASE))
    import numpy as np
    from PIL import Image
    from native.backend import camera_dataset as cd
    from native.worker.training_batch import create_training_batch_plan, load_training_batch_plan, TrainingBatchError
    from native.worker.initialization import _projection_reason
    import hashlib
    results = {}
    with tempfile.TemporaryDirectory() as root:
        folder = Path(root).resolve()
        src = folder / "scene"
        src.mkdir()
        # IEEE binary32, explicit training normalization. 12 ULP is still within the original margin.
        near = float(np.float32(.2))
        step = float(np.spacing(np.float32(.2)))
        points = [(0., 0., z) for z in [-.1, 0., .05, *(near + step*j for j in
                  (-13, -12, -1, 0, 1, 12, 13)), .4]]
        for axis, limit in ((0, 1.), (1, .75)):
            for sign in (-1, 1):
                edge = np.float32(limit * sign)
                for value in (np.nextafter(edge, np.float32(-2)), edge, np.nextafter(edge, np.float32(2))):
                    points.append((float(value), 0., 1.) if axis == 0 else (0., float(value), 1.))
        points += [(0., 0., 1.)] * 2
        point_file = src / "points3D.txt"
        point_file.write_text("".join(f"{i} {x} {y} {z} {i} 0 80 0\n"
                              for i, (x,y,z) in enumerate(points, 1)), encoding="ascii")
        views = []
        for i, (ident, split, x, z) in enumerate((("ref","train",0.,0.), ("same","train",0.,0.),
                ("hidden","test",-2.,0.), ("shift","train",2.,0.), ("outside","train",4.,0.),
                ("near","train",0.,.95), ("behind","train",0.,1.5))):
            name = ident + ".png"
            Image.new("RGB", (32,24), (i,70,80)).save(src / name)
            views.append({"view_id":ident, "split":split, "image_path":name, "pixel_coordinates":"pixel_border",
                "K":[[16.,0.,16.],[0.,16.,12.],[0.,0.,1.]],
                "c2w_opencv":[[1.,0.,0.,x],[0.,1.,0.,0.],[0.,0.,1.,z],[0.,0.,0.,1.]]})
        data = {"schema":cd.SCHEMA, "pose_policy":"locked", "source":{"kind":"synthetic"},
                "scale":{"status":"arbitrary"}, "views":views, "transforms":{"canonical_to_training":{
                    "mode":"explicit", "s":1., "R":np.eye(3).tolist(), "t":[0.,0.,0.]}}}
        manifest = src / cd.MANIFEST_NAME
        cd.write_camera_dataset(data, manifest)
        data = cd.load_camera_dataset(src)
        cd.write_camera_dataset(data, manifest)
        initial = snapshot(src)
        recipe = {"kind":"sfm_sparse", "format":"colmap_txt", "path":point_file.name,
                  "sha256":digest(point_file), "frame":"source", "priors":[]}
        for backend in ("3dgs", "2dgs"):
            request = folder / (backend + ".json")
            write(request, {"schema":"gsw.initialization_request/1","backend":backend,"resolution":1,
                 "input_data_identity":data["data_identity"], "initialization":recipe})
            both = []
            for version in (BASE, ALT):
                dest = folder / (backend + version.name + ".json")
                args = [sys.executable,"-B",version / WORKER,"--operation","inspect","--request",request,
                        "--dataset",src,"--report",dest,"--expected-identity",data["data_identity"]]
                completed = subprocess.run(args, input=b"", capture_output=True, timeout=20)
                assert completed.returncode == 0, completed.stderr
                info = json.loads(dest.read_bytes())
                assert info["status"] == "invalid" and info["clipping"]["minimum_positive_view_z"] == .2
                assert info["initialization"]["sha256"] == digest(point_file)
                cov = info["coverage"]
                rows = {r["view_id"]: r for r in cov["per_view"]}
                counts = [[r[k] for k in ("initial_points","positive_depth","forward_past_backend_near",
                          "near_boundary_uncertain","inside_image")] for r in rows.values()]
                assert counts[0] == counts[1] == [25,23,16,5,10], counts
                # (1 - 2^-24) - 2 is a halfway tie, which rounds to -1 in float32.
                x = np.nextafter(np.float32(1.), np.float32(0.))
                assert x - np.float32(2.) == np.float32(-1.)
                assert counts[2:] == [[25,23,16,5,3], [25,23,16,5,0], [25,14,0,0,0], [25,0,0,0,0]]
                assert cov["any_training_view"] == 12
                reasons = {k:v["reason"] for k,v in info["training_view_diagnostics"].items()}
                assert reasons == {"ref":"inside","same":"inside","shift":"inside",
                                   "outside":"outside","near":"near","behind":"behind"}
                both.append(dest.read_bytes())
            assert both[0] == both[1]
            results[backend] = {"sha256":digest(dest), "counts":dict(zip(rows, counts)), "union":12,
                                "reasons":reasons, "source_sha256":digest(point_file)}
        assert _projection_reason({}) == "unknown"
        assert snapshot(src) == initial

        # No jobs launched. Compare both real plan-load directions without changing saved bytes.
        identities = [json.loads(driver(v, "identity", src)) for v in (BASE, ALT)]
        old, new = [value["batch"] for value in identities]
        assert old.keys() == new.keys() and len(old) == 18
        assert [k for k in old if old[k] != new[k]] == [INIT]
        assert identities[0]["checkpoint"] != identities[1]["checkpoint"]
        results["locks"] = {"batch_source":[old[INIT],new[INIT]],
                            "checkpoint_identities":[i["checkpoint"] for i in identities], "replay":[]}
        pinned = {"schema":"gsw.training_batch_plan/1", "datasets":[{"id":"T","path":str(src),
                    "data_identity":data["data_identity"]}], "matrix":{"trainingSeed":[234]},
                    "base":{"backend":"3dgs","quality":"quick","trainOptions":{"iterations":1000,"resolution":1}},
                    "initialization_policy":"dataset_declared","evaluation_policy":"declared_splits"}
        for current, other in ((BASE, ALT), (ALT, BASE)):
            plan = create_training_batch_plan(pinned, current, folder)["planPath"]
            before = snapshot(folder)
            load_training_batch_plan(plan, current)
            try:
                load_training_batch_plan(plan, other)
            except TrainingBatchError as ex:
                assert ex.code == "batch_source_fingerprint_changed", ex
                results["locks"]["replay"].append([current.name, "same-source ok", ex.code])
            else:
                raise AssertionError("cross-source replay accepted")
            assert before == snapshot(folder)
        assert snapshot(src) == initial
        results["source_files_unchanged"] = len(initial)

        comparison = [driver(v, "grid") for v in (BASE, ALT)]
        assert comparison[0] == comparison[1] and len(comparison[0].splitlines()) == 78
        results["grid"] = {"equal":78,"sha256":hashlib.sha256(comparison[0]).hexdigest(),"cancel_poll":7}
        before = snapshot(FIX)
        for v in (BASE, ALT):
            report = folder / (v.name + ".json")
            cmd = command(v, "large", report)
            before_cancel = snapshot(folder)
            start = time.perf_counter()
            proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            time.sleep(.35)
            assert proc.poll() is None
            sent = time.perf_counter()
            stdout, stderr = proc.communicate(b"cancel\n", timeout=30)
            assert proc.returncode == 130 and json.loads(stderr)["code"] == "camera_import_cancelled"
            assert not stdout and snapshot(folder) == before_cancel
            results[v.name] = {"cancel_exit":130, "sent_ms":round(1000*(sent-start), 2),
                               "reply_ms":round(1000*(time.perf_counter()-sent), 2)}
            ok = subprocess.run(cmd,input=b"",capture_output=True,timeout=30)
            assert ok.returncode == 0 and report.read_bytes() == (OUT/"base-large.json").read_bytes()
            unchanged = snapshot(folder)
            denied = subprocess.run(cmd,input=b"",capture_output=True,timeout=30)
            assert denied.returncode == 2 and snapshot(folder) == unchanged
            results[v.name].update(retry=0, occupied_target=2)
            versions = {}
            for backend in ("3dgs","2dgs"):
                req = json.loads((FIX/"small.json").read_bytes())
                req["backend"] = backend
                reqfile = folder / f"req-{backend}-{v.name}.json"
                write(reqfile, req)
                output = folder / f"version-{backend}-{v.name}"
                response = folder / f"reply-{backend}-{v.name}.json"
                args = command(v,"small",response)
                args[args.index("--request")+1] = str(reqfile)
                args[args.index("inspect")] = "create-version"
                proc = subprocess.run([*args, "--output-directory",output],input=b"",capture_output=True,timeout=30)
                assert proc.returncode == 0,proc.stderr
                files = snapshot(output)
                versions[backend] = {"files":len(files),"sha256":hashlib.sha256(json.dumps(files,
                    sort_keys=True).encode()).hexdigest(),"response":digest(response)}
                if v == ALT:
                    assert snapshot(folder / f"version-{backend}-source") == files
                    assert (folder / f"reply-{backend}-source.json").read_bytes() == response.read_bytes()
            results[v.name]["versions"] = versions
        assert snapshot(FIX) == before
        results["fixture_files_unchanged"] = len(before)
    print(json.dumps(results, indent=2))


if __name__ == "__main__":
    assert __debug__
    if len(sys.argv) == 1:
        probe()
    else:
        sys.path.insert(0, str(Path.cwd()))
        if sys.argv[1] == "grid":
            grid()
        elif sys.argv[1] == "identity":
            identity(sys.argv[2])
        else:
            raise ValueError("unrecognized control")
