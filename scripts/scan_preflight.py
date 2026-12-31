# SPDX-License-Identifier: MIT
"""Read-only scan preflight for explicit PLY, LAS, LAZ, PTX and E57 files.
只读预检明确指定的点云文件。按输入顺序编号，不遍历目录。
指定した点群ファイルを読み取り専用で確認します。フォルダーは走査しません。
"""
import argparse
from decimal import InvalidOperation
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import e57_station_preflight as e57
import las_coordinate_precision as las
import ptx_station_preflight as ptx


FORMATS = {".ply", ".las", ".laz", ".ptx", ".e57"}


def grid(report, text):
    if report["scope"] == "source_vertex_xyz_only":
        label = text("顶点坐标存储间距", "Vertex coordinate spacing", "頂点座標の格納間隔")
        lines = [f"{label} · {report['format']} · vertices={report['vertices']} · "
                 f"{report['unit']} ({report['unit_source']})"]
        for axis, field in report["axes"].items():
            lines.append(f"{axis.upper()} {field['type']} · step={field['step']} · step_mm={field['step_mm']}")
    else:
        label = text("仅文件头，未解码点流", "Header only, points not decoded", "ヘッダーのみ、点データは未復号")
        count = text("声明点数", "declared points", "宣言点数")
        lines = [f"{label} · {count} {report['declared_points']} · payload={report['payload_extent']}"]
        for axis, field in report["axes"].items():
            lines.append(f"{axis.upper()} scale={field['scale']} offset={field['offset']} · "
                         f"{field['unit']} ({field['unit_source']}) · step_mm={field['step_mm']}")
    return "\n".join(lines)


def review(path, options, text):
    suffix = path.suffix.lower()
    if suffix not in FORMATS:
        return False, text("不支持此扩展名。", "Unsupported extension.", "未対応の拡張子です。")
    if not path.is_file():
        return False, text("请指定普通文件。", "Expected a regular file.", "通常のファイルを指定してください。")
    if suffix == ".ply":
        # The PLY inspector validates the complete format declaration and vertex layout.
        with path.open("rb") as stream:
            if stream.readline(128).strip() != b"ply":
                return False, text("PLY 签名不符。", "PLY signature mismatch.", "PLY の署名が一致しません。")
        try:
            import ply_coordinate_precision as ply
        except ImportError:
            return False, text("请检查项目的 NumPy 和 plyfile 环境。", "Check the project NumPy and plyfile environment.",
                               "プロジェクトの NumPy と plyfile の環境を確認してください。")
        return True, grid(ply.inspect(path), text)

    # These readers already check LASF plus compression declarations, the ten-line
    # Cyclone station header, or ASTM-E57 and XML. Never retry as a different format.
    if suffix in (".las", ".laz"):
        report = las.inspect(path)
        if report["format"].lower() != suffix[1:]:
            return False, text("LAS/LAZ 扩展名与压缩声明不符。", "LAS/LAZ extension and compression disagree.",
                               "LAS/LAZ の拡張子と圧縮宣言が一致しません。")
        result = grid(report, text)
        if report["payload_extent"] in ("absent", "short_for_declared_count"):
            note = text("点数据缺失或长度不足。", "Point data absent or too short.", "点データがないか、長さが不足しています。")
            return False, result + "\n" + note
        return True, result
    with path.open("rb", buffering=-1 if suffix == ".ptx" and options.ptx_full else 0) as stream:
        if suffix == ".ptx":
            report = ptx.review(stream, options.ptx_full, options.confirm_cyclone_metres)
            note = text("按 Cyclone ASCII 规则，方言未自动判定。", "Cyclone ASCII rules. Dialect unverified.",
                        "Cyclone ASCII の規則で確認します。方言は未判定です。")
            return "issue" not in report, note + "\n" + ptx.summary(report, options.summary)
        report = e57.review(stream)
        return "issue" not in report, e57.summary(report, options.summary)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter,
                                     allow_abbrev=False)
    parser.add_argument("files", type=Path, nargs="+", help="PLY / LAS / LAZ / PTX / E57")
    parser.add_argument("--summary", choices=ptx.LANGUAGES, default="zh_CN", help="Language / 语言 / 言語")
    parser.add_argument("--ptx-full", action="store_true",
                        help="Check all PTX records / 核对全部 PTX 记录 / PTX の全レコードを確認")
    parser.add_argument("--confirm-cyclone-metres", action="store_true",
                        help="One independently confirmed PTX / 仅限一个单独确认米制的 PTX / メートル単位を確認した PTX 1 件のみ")
    args = parser.parse_args(argv)

    def text(zh, en, ja):
        return (zh, en, ja)[ptx.LANGUAGES.index(args.summary)]

    count = sum(path.suffix.lower() == ".ptx" for path in args.files)
    if args.confirm_cyclone_metres and (not args.ptx_full or count != 1):
        parser.error(text("米制确认需 --ptx-full 且恰好一个 PTX。", "Confirmation requires --ptx-full and exactly one PTX.",
                          "単位の確認には --ptx-full と PTX 1 件のみが必要です。"))
    if args.ptx_full and not count:
        parser.error(text("未指定 PTX。", "No PTX specified.", "PTX が指定されていません。"))

    print(text("只读预检。不能据此保证可导入或判断实测精度。",
               "Read-only preflight. Importability and survey accuracy remain unknown.",
               "読み取り専用の事前確認です。インポートの可否と測定精度は不明です。"))
    failed = False
    try:
        for index, path in enumerate(args.files, 1):
            suffix = path.suffix.lower()
            label = suffix[1:].upper() if suffix in FORMATS else "?"
            print(f"\n[{index}] {label}", flush=True)
            try:
                ok, detail = review(path, args, text)
            except (OSError, ValueError, InvalidOperation, OverflowError):
                ok = False
                detail = text("读取失败，请核对签名、声明及记录。", "Cannot read. Check signature, declarations and records.",
                              "読み取れません。署名、宣言、レコードを確認してください。")
            if not ok:
                failed = True
                print(text("需要核对", "Review needed", "要確認"))
            print(detail)
    except KeyboardInterrupt:
        print(text("已取消，尚未核对全部文件。", "Cancelled. Remaining files unchecked.", "中止しました。未確認のファイルがあります。"))
        return 130
    return 2 if failed else 0


if __name__ == "__main__":
    # Redirected summaries, help and diagnostics are UTF-8. Leave terminals
    # and imported main() alone, as in compare_geometry_reports.py.
    for stream in (sys.stdout, sys.stderr):
        if hasattr(stream, "reconfigure") and not stream.isatty():
            stream.reconfigure(encoding="utf-8", errors=stream.errors)
    sys.exit(main())
