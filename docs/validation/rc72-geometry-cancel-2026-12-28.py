"""Observe actual geometry CLI publication with a late control-pipe cancellation."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import subprocess
import sys
import tempfile
import time


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def fixture(root):
    mesh = root / "mesh.ply"
    n = 32
    with mesh.open("x", encoding="ascii") as stream:
        stream.write(f"ply\nformat ascii 1.0\nelement vertex {(n+1)**2}\n"
                     "property double x\nproperty double y\nproperty double z\n"
                     f"element face {2*n*n}\nproperty list uchar int vertex_indices\nend_header\n")
        for y in range(n+1):
            for x in range(n+1):
                stream.write(f"{x} {y} 0.125\n")
        for y in range(n):
            for x in range(n):
                a = y * (n+1) + x
                b = a + n + 1
                stream.write(f"3 {a} {a+1} {b}\n3 {b} {a+1} {b+1}\n")
    transform = {"s": 1, "R": [[1, 0, 0], [0, 1, 0], [0, 0, 1]], "t": [0, 0, 0],
                 "input_frame": "grid", "output_frame": "grid"}
    axes = [{"kind": "axis_extent", "id": f"width-{k}",
             "axis": [math.cos(k*math.pi/720), math.sin(k*math.pi/720), 0]} for k in range(720)]
    request = {
        "schema": "gsw.geometry_evaluation_request/1", "evaluation_frame": {"id": "grid", "unit": "m"},
        "candidate": {"kind": "mesh", "path": str(mesh), "sha256": digest(mesh), "unit": "m",
                      "frame": "grid", "to_evaluation": transform},
        "reference": {"kind": "plane_patch", "origin": [0, 0, 0], "unit": "m", "frame": "grid",
                      "to_evaluation": transform, "axis_u": [1, 0, 0], "axis_v": [0, 1, 0],
                      "range_u": [0, n], "range_v": [0, n],
                      "provenance": {"role": "independent_reference", "source": "analytic-plane"}},
        "sampling": {"seed": 72, "count": 64}, "coverage_threshold": .1, "dimensions": axes
    }
    config = root / "request.json"
    config.write_text(json.dumps(request), encoding="utf-8")
    return config, mesh


def worker(repo, args, dest, expected_size=None):
    command = [sys.executable, "-B", "native/worker/geometry_evaluation.py", *args,
               "--output-directory", str(dest)]
    observed = None
    with subprocess.Popen(command, cwd=repo, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE) as proc:
        if expected_size:
            # Only the observer waits. Never delay, suspend or signal the worker.
            while proc.poll() is None:
                staged = next((p for p in dest.parent.iterdir() if p != dest), None)
                if staged is not None and (staged / "report.json").is_file():
                    report = staged / "report.json"
                    try:
                        before = report.stat().st_size
                        if 0 < before < expected_size:
                            start = time.perf_counter()
                            proc.stdin.write(b"cancel\n")
                            proc.stdin.flush()
                            observed = report.stat().st_size
                            break
                    except (FileNotFoundError, BrokenPipeError):
                        break
                time.sleep(.0005)
        raw, err = proc.communicate()
    if expected_size and not (observed and observed < expected_size):
        raise RuntimeError("Missed the partial-report interval. Inconclusive run.")
    if err:
        raise RuntimeError(err)
    row = json.loads(raw.decode("utf-8"))
    if expected_size:
        return {"after_send_bytes": observed, "exit": proc.returncode, "success": row["success"],
                "code": row.get("code"), "destination": dest.exists(),
                "other_entries": len([p for p in dest.parent.iterdir() if p != dest]),
                "send_to_exit_ms": round(1000 * (time.perf_counter() - start), 3)}
    if proc.returncode or not row["success"] or (args[0] == "--replay-report" and not row["replayInputsVerified"]):
        raise RuntimeError(raw)
    return [(dest / filename).read_bytes() for filename in ("report.json", "distances.npz")]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baseline", type=Path, required=True)
    parser.add_argument("--candidate", type=Path)
    args = parser.parse_args()
    repos = {"rc71": args.baseline.resolve()}
    if args.candidate:
        repos["rc72"] = args.candidate.resolve()
    with tempfile.TemporaryDirectory() as folder:
        root = Path(folder).resolve()
        config, mesh = fixture(root)
        normal = ["--config", str(config), "--mesh-search", "bvh"]
        control = root / "control"
        expected = worker(repos["rc71"], normal, control)
        report = control / "report.json"
        archive = control / "distances.npz"
        replay = ["--replay-report", str(report), "--report-sha256", digest(report),
                  "--candidate-input", str(mesh)]
        initial = {p: digest(p) for p in (config, mesh, report, archive)}
        parsed = json.loads(expected[0])
        if len(parsed["dimensions"]) != 720 or parsed["completeness"]["missing_count"] != 64:
            raise ValueError("unexpected control")
        results = {"mesh_sha256": initial[mesh], "npz_sha256": initial[archive],
                   "report_bytes": len(expected[0]), "runs": []}
        for name, repo in repos.items():
            for label, request in (("config", normal), ("replay", replay)):
                for i in range(3):
                    parent = root / f"{name}-{label}-{i}"
                    parent.mkdir()
                    dest = parent / "measurement"
                    row = worker(repo, request, dest, len(expected[0]))
                    if name == "rc71":
                        if (row["exit"], row["success"], row["destination"], row["other_entries"]) != (0, True, True, 0):
                            raise ValueError(row)
                        preserved = [(dest / filename).read_bytes() for filename in ("report.json", "distances.npz")]
                    else:
                        if ((row["exit"], row["success"], row["destination"], row["other_entries"]) != (130, False, False, 0)
                                or row["code"] != "geometry_evaluation_cancelled"):
                            raise ValueError(row)
                        preserved = worker(repo, request, dest)
                    if preserved != expected or any(digest(p) != saved for p, saved in initial.items()):
                        raise ValueError("control, original input or published artifacts changed")
                    results["runs"].append(dict(row, version=name, request=label, retried=(name == "rc72")))
        print(json.dumps(results, indent=2))


if __name__ == "__main__":
    main()
