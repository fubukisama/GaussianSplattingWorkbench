# RC87 · 避免 E57 工程把其他站的点当作原站

[RC82 基线](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/00fb0fd7ba75110b622913657c4006be38418716) · [RC86 实测与所用依赖](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/2bd0acda5b4cfb1fb7d4eb1ccc6ace12026209f5/docs/validation/rc86-e57-compatibility-2026-12-28.zh-CN.md) · [工程核心](../../native/src/WorkspaceDocument.cpp) · [原生复测驱动](rc87-e57-project-roundtrip-2026-12-28.cpp) · [两版结果和文件摘要](rc87-e57-project-roundtrip-2026-12-28.json)

将链接工程移到新目录时，若误把另一站的工作 PLY 放到原路径，RC82 能打开并另存为单文件工程。重开后，第一站的记录、位姿和显示选择指向了第二站的点。两组都复现，一组同名，另一组均有 1,617 点。即使第一站已隐藏、当前选中第二站，错误仍会写入归档。

**用户处理方法**　保留原工程、全部工作副本和原始 E57。遇到核对失败，按提示的路径找回该工程原有的工作 PLY，再试打开或保存。无法核实时，从保留的原 E57 另建工程，单独复核删点及显示选择。旧错包不会自动重绑、修正或删除。重开匹配的单文件工程无需原 E57。

## 修复与复现

只改 `WorkspaceDocument.cpp`。应用工程清单前以及 `save`、`saveManifest` 发布前，对记录为 `gsw.e57_station/1` 的图层复用单独导入 PLY 时的站点解析，核对文件、布局、点数和完整的已解析站记录。缺件、无可用声明或不一致时返回出错的工作路径，沿用三语提示。没有增加工程字段、外部搜索、自动配准或对原始扫描的依赖。

|两组迁移，按场景计数|RC82|候选|
|---|---:|---:|
|缺失第一站工作 PLY 仍能打开链接工程|2/2|0/2|
|第二站 PLY 放到第一站路径仍能打开|2/2|0/2|
|打开后才放错文件，仍可打包|2/2|0/2|
|RC82 生成的错站包仍可打开|2/2|0/2|
|匹配的 RC82 旧包打开，或放回原件后原目标重试|各 2/2|各 2/2|

- 用官方 libE57Format 3.5.0 写出的三站样本与仓库双站样本，调用 `readE57Stations → adoptE57Stations → saveManifest / load → save / load`。移动含空格及中日文的路径，移开原扫描副本。五站工作 PLY 与 RC86 固定摘要一致，图层 ID、GUID、选中站、显隐、强度开关、站序、米单位、原始位姿和双精度记录保持。坐标与位姿没有重复变换。
- 对四份原版归档另用 Python 标准库读取 ZIP、`project.json` 与 PLY 站点注释，逐项核对 10 条记录及载荷长度。两处错站分别为 4 对 3 点、1,617 对 1,617 点。错误重开不替换当前工程，错误另存不产生新包，工作副本被放错时原单文件保存失败且其摘要未变。未带可选 `rgbMaximum` 的合成旧工作副本可重开。去掉站点注释的普通 PLY 可单独打开，但不能顶替工程中的站。
- 三站样本从 4、3、2 个有效坐标中分别删 1、1、0 个点。取消首次保存后无新包，重试成功。另移走链接工作树，再开移动后的单文件工程，核对两个删点掩码与所绑定 PLY 摘要。实际 `exportModelFile` 导出后重新导入，三站剩 3、2、2 点，有效强度 1、2、0 条。输出逐行匹配对应原记录，三份文件的 SHA-256 与原版相同。有效黑色、有效零强度、缺色但有原始通道值、缺测的 511 和 0、无传感器通道分别核对。
- 用改动后的核心重新链接[文本点云快照驱动](rc79-linked-attribute-export-2026-12-28.cpp)，跑[既有 CLI 核验](rc79-linked-attribute-export-2026-12-28.py)。10 点及删点后 8 点匹配单文件导出，25 项拒绝均未发布，32,768 点写入中取消后重试输出 32,766 点。结果 JSON 与 RC82 逐字节相同。对改动的翻译单元运行 `scripts/native_i18n.py`，62 个消息、3,108 条三语目录通过。初次验收驱动将需重命名的目录设成只读引用，已更正。文本探针初次链接缺 QtGui 四元数符号，补齐原依赖后通过。

## 证据边界

两个合成 E57 的 SHA-256 由驱动在导入前后及工程流程结束时独立核对，原件未变。[产品读取器](../../native/src/E57Import.cpp)结束时仍只比较源文件大小和修改时间。站记录相同且数据体被替换、文件并发改写等情况无法凭此次核对排除。已有删点来源校验继续执行。未测试 Windows、完整 GUI、GPU、真实扫描仪、大型工程时延、全量构建、安装或发布。

## 复跑

在已有依赖的 Linux 隔离目录准备两套源码，只需分别链接原版与候选的 `WorkspaceDocument.cpp`，其余单元共用。两轮输出分别一致，最后一轮用同一组选项重编这两个对象。实测复用已校对的 Qt 6.8.2 moc 对象、原生依赖和 RC86 编解码库。以下为等价的独立重建示例，未另做全新依赖构建。

先按上方 RC86 报告在对应提交准备 `d`、`flags`、`links`、`QT_HEADERS`、`$d/reader.o` 和 `$d/probe`。保持这些变量和 Xerces 库路径，将 `QT_MOC` 指向匹配版本的 moc，切入本分支根目录。下面只读本地已有 Git 对象，在新临时目录生成测试文件。写入器或编译配置造成合成文件摘要变化时，须先重新独立核实，不能跳过驱动中的摘要约束。

```bash
set -eu
work=$(mktemp -d)
export TMPDIR="$work"
mkdir "$work/input" "$work/handoff"
"$d/probe" fixtures "$work/input"
python3 -B - "$work/input/測量.e57" <<'PY'
import base64, pathlib, sys, zlib
b = pathlib.Path("native/tests/e57/stations.e57.zlib.b64").read_bytes()
pathlib.Path(sys.argv[1]).write_bytes(zlib.decompress(base64.b64decode(b)))
PY
git show 00fb0fd7ba75110b622913657c4006be38418716:native/src/WorkspaceDocument.cpp > "$work/rc82.cpp"
src=native/src
spz=native/third_party/spz/src/cc
flags+=(-I"$QT_HEADERS/QtGui" -Inative/third_party/miniz -I"$spz" -ffunction-sections -fdata-sections)
"$QT_MOC" -I"$QT_HEADERS" -I"$QT_HEADERS/QtCore" -I"$QT_HEADERS/QtGui" "$src/WorkspaceDocument.h" -o "$work/moc.cpp"
gcc -O2 -fPIC -ffunction-sections -fdata-sections -c native/third_party/miniz/miniz.c -o "$work/miniz.o"
obj=("$work/miniz.o" "$d/reader.o")
for unit in "$work/moc.cpp" docs/validation/rc87-e57-project-roundtrip-2026-12-28.cpp \
  "$src"/{CameraDatasetInfo,PortableProject,RecoveryStore,UntitledWorkspaceStorage,ScenePointEdits}.cpp \
  "$src"/{ModelInteraction,ModelExport,GaussianGlb,SpzIO,CameraTrajectory,PlyPointCloudLoader}.cpp \
  "$src"/{SceneCoordinates,MeshCache,PointCloudCache,QualityMipModelContract,ResourceBudget,RuntimeComponentEnvironment}.cpp \
  "$spz"/{splat-types,load-spz}.cc
do
  out="$work/$(basename "$unit").o"
  g++ "${flags[@]}" -c "$unit" -o "$out"
  obj+=("$out")
done
for mode in rc82 candidate
do
  srcfile="$src/WorkspaceDocument.cpp"
  if [ "$mode" = rc82 ]; then srcfile="$work/rc82.cpp"; fi
  g++ "${flags[@]}" "$srcfile" "${obj[@]}" -Wl,--gc-sections "${links[@]}" -l:libQt6Gui.so.6 -lz -lzstd -o "$work/$mode"
  "$work/$mode" "$mode" "$work/input/站点 3.e57" "$work/input/測量.e57" "$work/handoff" > "$work/$mode.json"
  sha256sum "$work/$mode.json"
done
```

单独核对这两组原版工程的站号、GUID 和工作 PLY 摘要。

```bash
python3 -B - "$work/handoff" <<'PY'
import base64, hashlib, json, sys, zipfile
from pathlib import Path
d = Path(sys.argv[1])
observations = []
for fixture, count in enumerate((3, 2)):
    for suffix in ("-good", ""):
        with zipfile.ZipFile(d / f"{fixture}{suffix}.gsw") as z:
            assert z.testzip() is None
            c = json.loads(z.read("project.json"))["sceneCollection"]
            rows = c["objects"]
            assert len(rows) == count and c["activeId"] == rows[1]["id"]
            assert not rows[0]["visible"] and rows[0]["intensityView"] and not rows[1]["intensityView"]
            for i, r in enumerate(rows):
                binary = z.read("data/" + r["path"])
                header, payload = binary.split(b"end_header\n", 1)
                lines = header.splitlines()
                assert lines[2] == b"comment unit m"
                station = json.loads(base64.b64decode(lines[3].split()[-1], validate=True))
                expected = r["e57Station"]
                conflict = i == 0 and not suffix
                assert (station != expected) == conflict
                j = 1 if conflict else i
                assert station == rows[j]["e57Station"]
                assert len(payload) == station["pointCount"] * (24 + 28*station["hasRgb"] + 10*station["hasIntensity"])
                observations.append(dict(fixture=fixture, archive="swapped" if not suffix else "good",
                    layer=i+1, project_station=expected["index"], ply_station=station["index"],
                    guid_equal=station["guid"]==expected["guid"], project_count=expected["pointCount"],
                    actual_count=station["pointCount"], ply_sha256=hashlib.sha256(binary).hexdigest()))
print(json.dumps(observations))
PY
```
