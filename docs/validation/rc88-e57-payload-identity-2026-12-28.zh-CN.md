# RC88 · 对新导入的 E57 工作 PLY 核对完整内容

[RC87 固定父提交](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/6e619030372542c63c9829373d8a2ed5028df13e) · [原生验收](rc88-e57-payload-identity-2026-12-28.cpp) · [配对计时](rc88-e57-payload-identity-2026-12-28.py) · [实测结果与全部轮次](rc88-e57-payload-identity-2026-12-28.json)

**独立候选，暂不建议直接替代累计版本。** 新导入能识别站记录相同、点数相同、文件等长的错误版本。代价是每次完整核对都要处理全部工作 PLY 字节，图层接收和链接工程尤其明显。大型桌面工程仍需评估后台执行和取消响应。

## 用户怎样保留证据

1. 保留原 E57、新版工程和工作副本。在新版显式导入后保存工程。图层记录中的 `e57PlySha256` 绑定整份工作 PLY，包括头部。可从工程清单 `sceneCollection.objects` 查阅。单文件工程内的清单是 `project.json`，图层路径对应归档中 `data/` 下的工作 PLY。
2. 遇到不一致时，先保留当前文件。只在能确认原工作副本时放回对应路径并重试。无法确认时，使用独立副本从原 E57 重建并复核。相同的站名、GUID、文件长度或点数不能证明字节相同。
3. **旧工程无摘要时只执行原有核对。** 打开、迁移、另存旧图层均不回填摘要。旧版本无法证明历史内容。实测 RC87 打开含 3 个绑定图层的新包后另存，副本保留 3 份相同的工作 PLY 和站记录，摘要字段从 3 个降至 0 个。不要用旧程序另存的副本替代新版原包。
4. 重新导入独立站点 PLY 或新建裁剪分块会为该新对象记录当前文件身份，不证明它此前的来源。摘要随工程保存，不能防止数据和清单同时改写，也不能证明物理测量准确。

## 实际复现及结果

沿用 [RC86 官方依赖](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/2bd0acda5b4cfb1fb7d4eb1ccc6ace12026209f5/docs/validation/rc86-e57-compatibility-2026-12-28.zh-CN.md)。用 libE57Format 3.5.0 Writer 分别写两版三站合成 E57。同名站各自有独立 GUID，两个版本仅在第一站有一处坐标相差 0.0625 m。两个工作 PLY 均为 1,549 字节，站记录相同，摘要分别以 `cbf468b9` 和 `5a2a67c7` 开头。

|真实核心入口|RC87|RC88|
|---|---|---|
|隐藏第一站，选中第二站后错放第一站 PLY，打开链接工程|接受错误数据|拒绝，原工程和选择保留|
|在打开的工程中错放文件后另存单文件|错误数据进入工程|拒绝且未生成目标，原件放回后同名重试成功|
|旧清单或旧包没有摘要|无此字段|正常旧资料仍可读，旧错版也无法靠相同站记录识别，3 份旧资料另存后均未补写|

- [读取器](../../native/src/E57Import.cpp)在写入临时 PLY 时计算 SHA-256。[工程核心](../../native/src/WorkspaceDocument.cpp)接收时复核，暂存错版不追加图层。独立站点 PLY 在准备时计算自己的摘要。工作 PLY 格式、源 E57、旧删点掩码和快照定义保持原样。源 E57 的 SHA-256 由测试在前后独立核对，产品读取 E57 结束时仍检查大小和修改时间。
- 链接工程移到含中文和空格的新目录后完成 `finalizeDataMigration` 并重开。再次错放文件时，保存失败，恢复后可重试。空值、空串、过短摘要、另一版摘要 4/4 均拒绝。已有工作会话重新载入也拒绝错版。已有单文件保存失败或中途取消时旧包未变，打开中途取消保留当前工程，两种取消后重试均成功。
- [单文件归档](../../native/src/PortableProject.cpp)在打包回调中核对交给 miniz 的实际字节，解包时核对写入工作区的字节。RC87 的旧归档写入器还生成了一份只用于测试的矛盾样本，ZIP 本身完整，清单声明的是第一版摘要，载荷是第二版。RC88 拒绝打开，保留当前工程和旧包。
- 删点导出并重新导入的 7 点对象、原生完整源裁剪的 4 点对象各有独立摘要，父对象仍保持原值。独立解包检查 10 份测试归档，包括上述故意矛盾的样本。4 份正常新包共 15 条图层记录，15/15 匹配实际 PLY 字节及站点注释。
- 用新头文件重新编译 [RC87 驱动](rc87-e57-project-roundtrip-2026-12-28.cpp)和[文本快照驱动](rc79-linked-attribute-export-2026-12-28.cpp)。RC87 同名及等点数错站、缺件、旧包、有效零值、取消、删点导出与此前回执逐字节一致。文本导出回执与 RC82 一致，25 项拒绝未发布，32,768 点写入中取消后重试输出 32,766 点。修改单元的本地化检查覆盖 84 条消息和 3,108 条三语目录。编译保留既有 Qt 时间接口弃用警告。

## 成本

Linux x86_64，GCC 14.2，Qt 6.8.2，Xerces-C 3.2.4。同一尺度做 6 对，先后顺序交替，子进程独立，单轮按下表顺序执行。不计造数和事后独立复核。每格为**经过时间 / 进程 CPU 中位数，单位毫秒**。两档分别合计 24,576 点和 393,216 点，工作 PLY 总大小 1,526,916 和 24,382,626 字节。每档 12 次运行的合成源与三份工作 PLY 摘要完全一致。

|阶段|小 RC87|小 RC88|大 RC87|大 RC88|
|---|---:|---:|---:|---:|
|E57 解码及生成工作 PLY|36.30 / 30.57|50.31 / 42.44|286.56 / 272.89|448.22 / 433.88|
|工程接收三站|0.28 / 0.28|15.46 / 15.47|0.39 / 0.39|232.17 / 232.14|
|链接清单保存|2.50 / 1.12|16.86 / 15.04|2.62 / 1.08|232.70 / 226.93|
|链接清单打开|0.41 / 0.41|14.69 / 14.69|0.38 / 0.38|213.76 / 213.64|
|首次转单文件|23.02 / 13.87|33.23 / 24.94|155.20 / 138.33|479.77 / 459.50|
|单文件重开|15.68 / 10.41|28.17 / 22.64|159.36 / 153.15|391.63 / 386.06|
|同路径再次保存|15.60 / 10.39|32.34 / 26.54|168.96 / 154.17|394.51 / 380.94|

较大样本首次转单文件 6/6 配对耗时增加，重开 5/6 增加。打开时的配对差值从 −40.47 至 +380.90 ms。未剔除波动轮次，共享云端调度、文件缓存和哈希实现都会影响结果。工程接收与链接保存的完整读回目前是同步操作，不能据此推断大工程界面响应。现有归档取消可用，未验证每个同步核对阶段可即时取消。未测并发改写、Windows、GUI、GPU、真实扫描仪、完整构建、安装或发布。

## 复跑

使用已有的两套源码和上方 RC86 依赖环境。按 [RC87 构建示例](rc87-e57-project-roundtrip-2026-12-28.zh-CN.md)分别编译两个无窗口驱动，将示例中的验收源码换成当前目录下的 `rc88-e57-payload-identity-2026-12-28.cpp`，并加入各自的 `SourceCropPartition.cpp` 和 `SourceCropPly.cpp`。务必分别使用各自版本的 `SceneObject.h`、`WorkspaceDocument.h`、`E57Import.h`、对应 moc 对象及各自的 `E57Import.cpp`、`WorkspaceDocument.cpp` 和 `PortableProject.cpp`。其余相同源码的对象可复用。此次仅重建相关单元。计时后补了归档冲突和裁剪断言，计时函数与产品代码未变。

两个可执行文件绝对路径分别设为 `BEFORE` 和 `AFTER`，在当前候选源码根目录运行。目录须为新建的测试专用目录。以下校验只使用上述合成输入。

```bash
set -eu
q=$(mktemp -d)
mkdir "$q/old" "$q/new"
export TMPDIR="$q"
"$BEFORE" rc87 check "$q/old" "$q/old"
"$AFTER" candidate check "$q/new" "$q/old"
python3 -B docs/validation/rc88-e57-payload-identity-2026-12-28.py "$BEFORE" "$AFTER" > "$q/paired.json"
```

独立检查合成归档。外部依赖或写入器版本变化可能改变 E57 源摘要，需另行复核。

```bash
python3 -B - "$q/old" "$q/new" <<'PY'
import base64, hashlib, json, sys, zipfile
from pathlib import Path
prior, current = map(Path, sys.argv[1:])
sha = lambda b: hashlib.sha256(b).hexdigest()
out = {}
for root in (prior,current):
    tag = "rc87/" if root==prior else "candidate/"
    for package in sorted(root.glob("*.gsw")):
        with zipfile.ZipFile(package) as z:
            assert z.testzip() is None
            layers=json.loads(z.read("project.json"))["sceneCollection"]["objects"]
            bad = package.name=="conflict.gsw"
            new = root==current and not package.name.startswith("legacy-")
            for i,x in enumerate(layers):
                raw=z.read("data/"+x["path"])
                header,payload=raw.split(b"end_header\n",1)
                assert b"comment unit m" in header
                entry=next(t for t in header.splitlines() if t.startswith(b"comment gsw_e57_station "))
                station=json.loads(base64.b64decode(entry.split()[-1],validate=True))
                assert station==x["e57Station"] and len(payload)==station["pointCount"]*62
                assert ("e57PlySha256" in x)==(new or (bad and not i))
                if new:
                    assert sha(raw)==x["e57PlySha256"]
                elif bad and not i:
                    assert sha(raw)!=x["e57PlySha256"]
            out[tag+package.name]={"layers":len(layers),"verified":len(layers) if new else 0,"conflicting":int(bad)}
for sub,name in [(prior,"station.e57"),(current,"station.e57.archive")]:
    assert sha((sub/name).read_bytes())=="3c388bb33572f5459c6b7dc8c3defdca051b1e4c7b4efc9fa849f20e16d70db7"
    assert sha((sub/"other/station.e57").read_bytes())=="17e987d08f4f4404b80b543a67cd6091bd51b3083c4fd9b03546aa8d116ddafc"
print(json.dumps(out))
PY
```
