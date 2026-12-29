"""Linux / Qt 6.8. Run with assertions and the RC177 filter probe linked to each loader."""
from pathlib import Path
import json
import runpy
import statistics
import subprocess
import sys
import tempfile

assert __debug__ and len(sys.argv) == 3
tools = runpy.run_path(str(Path(__file__).with_name("rc177-binary-row-filter-throughput-2026-12-29.py")))
invoke, keep, sha = (tools[k] for k in ("invoke", "keep", "sha"))
first, second = (Path(s).resolve(strict=True) for s in sys.argv[1:])
profile = second.name == "phase"
programs = [first] if profile else [first, second]
N = 98317
summary = {}


def signature(r):
    return {k: r[k] for k in ("ok", "exit", "cancelled", "progress", "kept", "error", "retry") if k in r}


def make(path):
    head = (f"ply\nformat ascii 1.0\ncomment units m\nelement vertex {N}\n"
            "property double X\nproperty double y\nproperty double z\nproperty uint source_id\n"
            "property float intensity\nproperty uchar intensity_valid\nproperty uchar red\n"
            "property uchar green\nproperty uchar blue\nend_header\n").encode()
    expected = {"sparse": bytearray(), "dense": bytearray()}
    with path.open("xb") as f:
        f.write(head)
        for i in range(N):
            prefix = b"\t \v\f\r\n\n" if i % 67 == 0 else b""
            rgb = f"{i % 256} {i * 3 % 256} {i * 7 % 256}".encode()
            reading = b"nan 0" if i % 17 == 1 else f"{i % 256}.00 1".encode()
            line = (prefix + f" +{650000+i}.125\t-4200000.00  1.00e-3 {i} ".encode()
                    + reading + b" " + rgb + (b" \r\n" if i % 2 else b"\n"))
            f.write(line)
            for mask, buf in expected.items():
                if keep(i, N, mask):
                    buf.extend(line)
        f.write(b"\r\n\t ")
    for mask in expected:
        n = sum(keep(i, N, mask) for i in range(N))
        expected[mask] = head.replace(f"vertex {N}".encode(), f"vertex {n}".encode()) + expected[mask] + b"\r\n\t "
    return expected


def controls(folder):
    path = folder / "controls.ply"
    h = (b"ply\nformat ascii 1.0\nelement vertex 5\nproperty float x\nproperty float y\n"
         b"property float z\n")
    rows = [b" \r\n\t\n1.25\t -1 0\r\n", b"2 0 0\n", b"3 0 0\n",
            b"\v\n\f\n 4 0 0\n", b" \t\n5 +0 -0.00"]
    result = {}
    for mode in ("filter", "export"):
        def check(label, head, body, ok=True, count=5, mask="dense", tail=b""):
            data = head + b"".join(body) + tail
            path.write_bytes(data)
            expected = None
            if ok:
                ending = b"\r\n" if b"vertex 5\r\n" in head else b"\n"
                head = head.replace(b"vertex 5" + ending, b"vertex 4" + (ending if mode == "filter" else b"\n"))
                expected = head + b"".join(b for i, b in enumerate(body) if i != 3) + tail
            runs = []
            for exe in programs:
                runs.append(signature(invoke(exe, path, count, mode, mask, expected, guard=not ok)))
                assert path.read_bytes() == data
            assert runs[0] == runs[-1]
            result[mode + "_" + label] = dict(runs[0], source=sha(data), output=sha(expected) if ok else None)

        plain = h + b"end_header\n"
        check("spaces_eof", plain, rows)
        check("crlf_tail", plain.replace(b"\n", b"\r\n"), rows[:-1]+[b"5 0 0\r\n"], tail=b"\n \t")
        check("long", plain, [b" " * 17001 + rows[0]] + rows[1:])
        check("empty_last", plain, rows[:-1]+[b"\f \r\n"], False)
        check("wrong_mask", plain, rows, False, count=4)
        check("remove_all", plain, rows, False, mask="all")
        check("bad_type", h.replace(b"float x", b"unknown x") + b"end_header\n", rows, False)
        check("bad_list_type", h + b"property list uchar unknown samples\nend_header\n", rows, False)
        lists = h + b"property list uchar ushort samples\nend_header\n"
        listed = [f"{i} 0 0 2 {i} {i+1}\n".encode() for i in range(5)]
        check("list", lists, listed)
        # Raw-copy scope only. Document pre-existing opaque body handling.
        check("opaque_list", lists, listed[:-1]+[b"4 0 0 2 4\n"])
        check("opaque_scalar", plain, rows[:-1]+[b"5 bad\n"])
    return result


with tempfile.TemporaryDirectory(prefix="rc181-") as work:
    root = Path(work)
    src = root / "source.ply"
    expected = make(src)
    base = sha(src.read_bytes())
    summary.update(n=N, source=base, bytes=src.stat().st_size)
    if profile:
        p = subprocess.run([second, src], capture_output=True, timeout=20,
                           check=True, preexec_fn=tools["limits"])
        summary["attribution"] = json.loads(p.stdout)
    for mode, mask in [("filter", "sparse"), ("export", "dense")]:
        runs = []
        order = [0] if profile else [0,1,1,0,0,1,1,0]
        for who in order:
            row = invoke(programs[who], src, N, mode, mask, expected[mask])
            assert sha(src.read_bytes()) == base
            if not runs:
                reference = signature(row)
            assert signature(row) == reference
            runs.append(dict(version=who, **{k: row[k] for k in ("cpuMs", "wallMs", "peakKiB")}))
        summary[mode] = dict(output=sha(expected[mask]), result=reference, samples=runs,
                             medians=[tools["overview"]([x for x in runs if x["version"] == v])
                                      for v in range(len(programs))])
    for mode, guard in [("cancel", False), ("late", True)]:
        a = [signature(invoke(exe, src, N, mode, "dense", None, guard,
                              retry=None if guard else expected["dense"])) for exe in programs]
        assert a[0] == a[-1] and sha(src.read_bytes()) == base
        summary[mode] = a[0]
    summary["controls"] = controls(root)
print(json.dumps(summary, indent=2))
