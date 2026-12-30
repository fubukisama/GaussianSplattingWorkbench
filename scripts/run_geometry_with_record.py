# SPDX-License-Identifier: MIT
"""Run geometry evaluation and emit one comparison declaration on stdout.
运行几何评价并在标准输出给出一条未认证的声明。幾何評価を実行し、未検証の申告を標準出力に表示します。
"""
import argparse
import contextlib
import hashlib
import io
import json
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "native/backend/geometry_evaluation.py"


def _environment():
    # Only versions of these modules loaded by this run. Never dump environment variables.
    versions = ["Python=" + ".".join(map(str, sys.version_info[:3]))]
    for name in ("numpy", "scipy", "plyfile"):
        module = sys.modules.get(name)
        if module is None:
            version = "not-loaded"
        else:
            version = getattr(module, "__version__", None)
            if name == "plyfile" and version is None:
                # Some plyfile wheels only publish a version in adjacent distribution metadata.
                from importlib.metadata import Distribution
                source = Path(module.__file__).resolve()
                matches = [d for d in Distribution.discover(name=name, path=[str(source.parent)])
                           if Path(d.locate_file("plyfile.py")).resolve() == source]
                version = matches[0].version if len(matches) == 1 else None
            if not isinstance(version, str) or not re.fullmatch(r"[0-9][a-zA-Z0-9.+_-]{0,47}", version):
                return None
        versions.append(name + "=" + version)
    return " ".join(versions)


def _source_digest(before, evaluate):
    # Check the entry point against the source read before import, including when a pyc was loaded.
    live = evaluate.__code__
    if Path(live.co_filename).resolve() != SOURCE or SOURCE.read_bytes() != before:
        return None
    compiled = compile(before, live.co_filename, "exec", dont_inherit=True)
    if live not in compiled.co_consts:
        return None
    return hashlib.sha256(before).hexdigest()


def main():
    for stream in (sys.stdout, sys.stderr):
        if hasattr(stream, "reconfigure"):
            stream.reconfigure(encoding="utf-8")
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument("label", help="Short label / 简短标签 / 短いラベル")
    parser.add_argument("worker", nargs=argparse.REMAINDER,
                        help="Geometry arguments / 几何评价参数 / 幾何評価の引数 "
                             "(--config ... or --replay-report ... --output-directory ...)")
    args = parser.parse_args()
    if not args.label.strip() or not args.label.isprintable() or len(args.label) > 128 or not args.worker:
        parser.error("Invalid label or missing arguments / 标签无效或缺少参数 / ラベル不正または引数不足")

    sys.path.insert(0, str(ROOT))
    receipt = io.StringIO()
    try:
        before = SOURCE.read_bytes()
        from native.worker import geometry_evaluation as worker
        # Keep worker paths, including failure details, out of the portable record.
        with contextlib.redirect_stdout(receipt), contextlib.redirect_stderr(io.StringIO()):
            code = worker.main(args.worker)
    except SystemExit:
        code = 2
    except (ImportError, OSError):
        code = 2
    if code:
        print("No record. Check evaluation inputs / 未生成记录，请检查评价输入 / 記録なし。評価入力を確認してください",
              file=sys.stderr)
        return code

    row = dict(report_sha256=None, source_sha256=None, environment=None)
    try:
        report = Path(json.loads(receipt.getvalue())["reportPath"])
        row["report_sha256"] = hashlib.sha256(report.read_bytes()).hexdigest()
        row["source_sha256"] = _source_digest(before, worker.evaluate_geometry)
        row["environment"] = _environment()
    except (AttributeError, KeyError, OSError, TypeError, ValueError, SyntaxError):
        pass  # The worker already published its results. Keep unavailable fields explicitly unknown.
    print(json.dumps({args.label: row}, allow_nan=False))
    if None in row.values():
        print("Evaluation complete, record incomplete / 评价已完成，记录不完整 / 評価完了、記録は不完全です",
              file=sys.stderr)
        return 3
    return 0


if __name__ == "__main__":
    sys.exit(main())
