"""UTF-8 JSON CLI for offline camera preparation. No training or SfM entry."""
import argparse
import json
from pathlib import Path
import sys

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from native.worker.camera_import import _InputCancellation


def _text(key):
    entry = _CATALOG[key]
    return " / ".join(entry[language] for language in ("zh_CN", "en_US", "ja_JP"))


_CATALOG = json.loads((Path(__file__).resolve().parents[1] / "i18n/catalog.json").read_text(encoding="utf-8"))
_MESSAGES = {
    "inspection": "已核对标定、原片和采样范围。",
    "masked_export_only": "存在无效像素。仅供带掩码导出，不可作为锁定相机数据集导入。",
    "locked_import": "所有像素均在有效范围内，已核对锁定相机清单。",
    "cancelled": "相机数据准备已取消。",
    "failed": "无法准备或核对相机数据。请检查错误代码和输入。",
}


class _Parser(argparse.ArgumentParser):
    def error(self, message):
        self.print_usage(sys.stderr)
        self.exit(2, _text(_MESSAGES["failed"]) + "\n" + message + "\n")


def main(argv=None):
    for stream in (sys.stdout, sys.stderr):
        if hasattr(stream, "reconfigure"):
            stream.reconfigure(encoding="utf-8")
    parser = _Parser(allow_abbrev=False, description=_text("仅准备已知四参数相机数据，保留原图、位姿及分组。"))
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument("--source", type=Path, help=_text("指定标定 JSON、新目录及输出内参策略。"))
    group.add_argument("--verify", type=Path, help=_text("用先前保存的版本值核对导出目录。"))
    parser.add_argument("--output-directory", type=Path)
    parser.add_argument("--policy", choices=("keep-k", "explicit-k"))
    parser.add_argument("--expected-version")
    group.add_argument("--inspect", type=Path)
    parser.add_argument("--photo-root", type=Path)
    parser.add_argument("--expected-plan")
    args = parser.parse_args(argv)
    try:
        from native.backend.camera_undistort import inspect_inputs, prepare, verify
        cancel = _InputCancellation()
        if args.verify is not None:
            if (not args.expected_version or args.output_directory is not None or args.policy
                    or args.photo_root is not None or args.expected_plan is not None):
                parser.error("--verify DIR --expected-version SHA256")
            result = verify(args.verify, args.expected_version, cancel)
        else:
            if not args.policy or args.output_directory is None or args.expected_version is not None:
                parser.error("--source JSON --output-directory DIR --policy {keep-k,explicit-k}")
            if args.inspect is not None:
                if args.photo_root is None or args.expected_plan is not None:
                    parser.error("--inspect JSON --photo-root DIR --output-directory DIR --policy {keep-k,explicit-k}")
                result = inspect_inputs(args.inspect, args.output_directory, args.policy, args.photo_root, cancel)
            else:
                result = prepare(args.source, args.output_directory, args.policy, cancel,
                                 photo_root=args.photo_root, expected_plan=args.expected_plan)
        status, rc = result["scope"], 0
    except (Exception, KeyboardInterrupt) as error:
        code = getattr(error, "code", "undistort_failed")
        if isinstance(error, KeyboardInterrupt) or code == "camera_import_cancelled":
            code, status, rc = "camera_import_cancelled", "cancelled", 130
        else:
            status, rc = "failed", 2
        result = {"success": False, "code": code, "detail": getattr(error, "detail", str(error))}
    result["message"] = _text(_MESSAGES[status])
    print(json.dumps(result, ensure_ascii=True, allow_nan=False), flush=True)
    return rc


if __name__ == "__main__":
    sys.exit(main())
