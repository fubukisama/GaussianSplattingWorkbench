"""Identity and cross-check probes. No training, checkpoint payloads or plan execution."""
from pathlib import Path
from types import SimpleNamespace
import hashlib
import json
import subprocess
import sys
import tempfile
import time

from bench import BASE, ALT, FIX, OUT, CASES, SCRIPT, command, digest, snapshot, write


def driver(root, op, *args):
    p = subprocess.run([sys.executable, "-B", Path(__file__).resolve(), root, op, *args],
                       capture_output=True, timeout=40, input=b"")
    assert p.returncode == 0, p.stderr
    return json.loads(p.stdout)


def plan(root, workspace, action, path=None):
    from native.backend.training_batch_plan import _source_fingerprints
    from native.worker.training_batch import create_training_batch_plan, load_training_batch_plan
    from native.worker.canonical_training import prepare_training_dataset
    from native.worker.training_checkpoint import training_identity
    src = FIX / "small"
    data = json.loads((src/"camera_dataset.json").read_bytes())
    cmd = {"schema":"gsw.training_batch_plan/1","datasets":[{"id":"sample","path":str(src),
           "data_identity":data["data_identity"]}], "matrix":{"backend":["3dgs","2dgs"],"trainingSeed":[137]},
           "base":{"quality":"quick","trainOptions":{"iterations":1000,"resolution":1}},
           "initialization_policy":"dataset_declared","evaluation_policy":"declared_splits"}
    if action == "create":
        path = create_training_batch_plan(cmd,root,workspace)["planPath"]
    loaded = load_training_batch_plan(path,root)
    assert loaded["state"]["status"] == "ready"
    assert loaded["plan"]["source_fingerprints"] == _source_fingerprints(root,None)
    assert len(loaded["plan"]["runs"]) == 2
    prepared = prepare_training_dataset(src,workspace/"prepared", resolution=1)
    contract = prepared["contract"]
    assert contract["input_data_identity"] == data["data_identity"]
    identities = {}
    for backend in ("3dgs","2dgs"):
        spec = SimpleNamespace(source_path=str(src), model_path=str(workspace/"unused"),
                    training_seed=137, _gsw_camera_contract=contract, _gsw_quality_plan={"backend":backend})
        identities[backend] = training_identity(spec, SimpleNamespace(iterations=1000), SimpleNamespace())
    return {"path":str(path),"pins":loaded["plan"]["source_fingerprints"],
            "plan_sha256":loaded["plan"]["plan_sha256"],"checkpoint_identities":identities,
            "camera_contract_sha256":digest(Path(prepared["contractPath"]))}


def coverage():
    from native.backend import initialization as init
    from native.backend.camera_admission import admit_locked_dataset
    from scripts import initialization_projection as fast
    result = {}
    for name, (n,count,backend,res,_) in CASES.items():
        d = admit_locked_dataset(FIX/name)["dataset"]
        req = {"schema":init.REQUEST_SCHEMA, "backend":backend,"resolution":res,
               "input_data_identity":d["data_identity"],"initialization":d["initialization"]}
        ref = init.inspect_initialization(d,FIX/name,req)
        new = fast.inspect_diagnostic(d,FIX/name,req,None)
        for key in ("per_view","any_training_view"):
            assert ref["coverage"][key] == new["coverage"][key]
        for key in ("errors","clipping","point_count","point_sha256","initialization"):
            assert ref[key] == new[key]
        assert ref["transforms"]["canonical_to_training"] == new["transforms"]["canonical_to_training"]
        result[name] = {"all_reference_rows_equal":len(ref["coverage"]["per_view"]),
                        "union":ref["coverage"]["any_training_view"],
                        "point_sha256":ref["point_sha256"], "checks":new["fast_diagnostic"]}
    return result


def grid():
    import numpy as np
    from native.backend import initialization as init
    from scripts import initialization_projection as fast
    rng = np.random.RandomState(139)
    norm = {"s": .875, "R": [[0.,-1.,0.],[1.,0.,0.],[0.,0.,1.]], "t":[.3,-.2,.04]}
    views = []
    for i in range(10):
        angle, tilt = i*.24-1., i*.09
        c,s,t,u = np.cos(angle),np.sin(angle),np.cos(tilt),np.sin(tilt)
        views.append({"view_id":str(i), "width":63,"height":47,"split":("val" if i==4 else
                      "test" if i==0 else "train"), "K":[[37.,0.,30.25],[0.,40.,23.5],[0.,0.,1.]],
                      "c2w_opencv":[[c,s*u,s*t,i*.041],[0.,t,-u,.036],[-s,c*u,c*t,-.25],[0.,0.,0.,1.]]})
    train = [v for v in views if v["split"]=="train"]
    total = 0
    for n in (1,3,4,7,8,15,16,17,32,127,1024,4097,65536):
        points = rng.normal(size=(n,3))
        for res in (-1,1,2,4,8,53):
            ref = init.check_initialization_visibility({"views":views},points,norm,res)
            rows,witnesses,union = fast._project(train,points,norm,res,None)
            checks = fast._confirm(train,points,norm,res,None,rows,witnesses,union)
            assert checks["full_reference_views"]+checks["witness_reference_views"] == 8
            assert rows == ref["per_view"] and union == ref["any_training_view"]
            total += 1
    return total


def probe():
    before = snapshot(FIX)
    results = {}
    with tempfile.TemporaryDirectory() as temp:
        for current,other in ((BASE,ALT),(ALT,BASE)):
            workspace = Path(temp)/current.name
            workspace.mkdir()
            first = driver(current,"plan",workspace,"create")
            path = first.pop("path")
            files = snapshot(workspace)
            other_result = driver(other,"plan",workspace,"load",path)
            assert other_result.pop("path") == path
            assert first == other_result and snapshot(workspace) == files and len(first["pins"]) == 18
            results[current.name] = dict(first,replay_on=other.name,files_unchanged=len(files))
    assert results["baseline"]["checkpoint_identities"] == results["candidate"]["checkpoint_identities"]
    assert results["baseline"]["plan_sha256"] == results["candidate"]["plan_sha256"]
    results["coverage"] = driver(ALT,"coverage")
    results["grid"] = driver(ALT,"grid")
    cmd = command(ALT, "large", True)
    start = time.perf_counter()
    proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    time.sleep(.35)
    assert proc.poll() is None
    sent = time.perf_counter()
    stdout,stderr = proc.communicate(b"cancel\n",timeout=30)
    assert proc.returncode == 130 and json.loads(stdout)["status"]=="not_checked"
    assert json.loads(stdout)["error"]=="camera_import_cancelled" and not stderr
    results["cancel"] = dict(exit=130, sent_ms=round(1000*(sent-start),2),
                             reply_ms=round(1000*(time.perf_counter()-sent),2))
    retry = subprocess.run(cmd,input=b"",capture_output=True,timeout=25)
    assert retry.returncode==0 and retry.stdout == (OUT/"fast-large.stdout").read_bytes()
    results["retry"] = {"exit":0,"bytes_equal":True}
    assert snapshot(FIX) == before
    results["fixture_files_unchanged"] = len(before)
    write(OUT/"controls.json",results)
    print("plans, fingerprints and complete checkpoint identity match",results["baseline"]["plan_sha256"])
    print(results["coverage"],results["grid"],results["cancel"],results["retry"])


if __name__=="__main__":
    assert __debug__
    if len(sys.argv)==1:
        probe()
    else:
        root = Path(sys.argv[1])
        sys.path.insert(0,str(root))
        if sys.argv[2]=="plan":
            answer = plan(root,Path(sys.argv[3]),*sys.argv[4:])
        elif sys.argv[2]=="coverage":
            answer = coverage()
        elif sys.argv[2]=="grid":
            answer = grid()
        else:
            raise ValueError("unknown check")
        print(json.dumps(answer))
