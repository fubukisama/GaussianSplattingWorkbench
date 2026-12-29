# RC166 · 记录式 PLY 工程迁移 / 記録座標 PLY の移動 / Moving recorded PLY layers

[RC164 基线](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8e7363dd994bf313fbebfd2f6a21bb3cbf06a3d5) · [导出约定](../RECORDED_PLY_AND_BATCH.md) · [工程约定](../PORTABLE_PROJECTS.md) · [对照记录](rc166-recorded-roundtrip-2026-12-29.json)

## 操作 / 操作手順 / Workflow

**中文**　移动新版记录式导出模型时，保留同一次导出的 `sample.ply`、`sample.camera-scale.json`、`sample.cameras.json` 和记录引用的其他资源。两份同名模型分目录放置。链接工程 `.gsw.json` 仍需原路径可用。迁移请在原件完整时另存单文件 `.gsw`，复制后逐层复核相机、单位和变换。缺件时先保留上次有效工程，恢复正确的配套原件后再保存。使用记录坐标导出选项，按需只应用一次当前场景变换。请勿用附近的 `cameras.json` 补缺。旧档已丢失的来源无法自动还原。

**日本語**　記録座標で出力した新しいモデルは、同じ出力の PLY、`.camera-scale.json`、`.cameras.json` と参照される素材を一緒に保管します。同名モデルは別のフォルダーに置きます。リンク式 `.gsw.json` は元の参照先が必要です。移動前に付属ファイルをそろえて `.gsw` として別名保存し、コピーを開いて各レイヤーのカメラ、単位、変換を確認します。欠落時は最後の正常な保存を残し、対応する原本を戻してから再試行します。近くの `cameras.json` は代用できません。記録座標で出力し、必要な場合だけシーン変換を一度適用します。

**English**　Keep each current export's PLY, `.camera-scale.json`, `.cameras.json` and referenced assets together. Separate identical basenames by directory. A linked `.gsw.json` still needs its external paths. Save a complete portable `.gsw` under a new name before moving, reopen the copy and check each layer's cameras, units and transform. On failure retain the last good save and restore the original companions together. Avoid borrowing a nearby `cameras.json`. Use recorded export and apply the scene edit once if needed.

## 已复现和修复

RC164 把同时缺少两份附件的 `training` 帧模型当作可借用旧相机的模型。由原导出器生成的 3DGS、2DGS 两例都读入了位置为 (91, 92, 93) 的无关相机，且允许打包。相机仍标记为未验证。另一次在重开的副本中暂时移走隐藏层的两份附件，原版保存成功，未保住上次保存与工作清单的完整组合。所有缺件或错件例中，专用的记录式导出原来就能拒绝。问题涉及相机回退、工程打包及普通场景烘焙。

本次仅识别现有导出器写入的三种明确头行 `comment gsw_coordinate_frame training|source|canonical`。相机查找读到 `end_header` 为止，预算 1 MiB，与原生 PLY 读取器一致。标记表明需要验证附件，不能证明比例或标定。普通场景烘焙遇到标记就停止，完整记录继续走原有专用出口。缺少尺度记录时，带训练帧标记的层也会阻止单文件保存。无标记的传统模型继续使用原有规则。没有新增工程字段、历史签名、自动重绑或新单位推断。图层仍可加载供检查，打开工程本身不保证每个附件有效。

| 合成检查 | RC164 | RC166 |
|---|---|---|
| 缺两份附件的训练帧模型误用旧相机、允许打包 | 2/2 | 0/2 |
| 九个附件异常中可用普通变换写出的数量 | 5/9 | 0/9 |
| 同目标保存时移走两份附件 | 保存成功 | 拒绝，工程和工作清单均逐字节保留 |
| 未标记旧模型 | 旧相机、打包、普通变换可用 | 相同 |
| 五条新 QtTest 数据行 | 1 通过、4 失败 | 5 通过 |
| 另六项工程相机回归 | 6 通过 | 6 通过 |

**正确路径**　复用 [CameraScaleExportTests.fixture](../../native/backend/tests/test_camera_scale_export.py) 和其中的合成相机定义，通过真实 [Python 导出器](../../native/backend/camera_scale_export.py) 生成不同身份的两个 `sample.ply`。每个模型仅一个高斯，声明源单位 cm。A 为 3DGS，绕自身中心按 Z 轴旋转 90°、等比放大 2 倍、平移 (1, −2, 0.5)，随后隐藏。B 为 2DGS，使用另一归一化旋转，图层保持原位且为活动层。先保存并重开链接工程，再保存单文件、异目录复制并重开。两包最终各有六份与原始导出完全相同的模型及附件，ID、可见性、变换和相机关联各自独立。

通过 `exportModelFile` 的真实 QProcess 按源坐标导出，再按 `preserve` 导出。A 的中心和相机分别为 (10, 0, 20) 和 (0, 10, 30) cm，B 分别为 (10, −5, 17.5) 和 (15, −10, 22.5) cm。检查有效内参、视图 ID、坐标、对数尺度、维度和不透明度。每层第二次写出的 PLY 与第一次相同，两版本四份导出 PLY 的对应字节均相同。两次跑完各核对 44 份合成输入的 SHA-256。还覆盖错换同名记录、相机字节变更、非等比变换、旧目标相机文件冲突、完整目标冲突、打包取消和导出启动前取消、恢复后重试。此处未模拟写盘故障。

## 复跑 / 再実行 / Recheck

[原生探针](rc166-recorded-roundtrip-2026-12-29.cpp) · [合成驱动](rc166-recorded-roundtrip-2026-12-29.py) · [常规 QtTest](../../native/tests/WorkspaceDocumentTests.cpp)

Use a trusted Linux Qt test build. In a separate probe target, use the same compilation and link inputs as `gsw_native_tests`, replacing only the `WorkspaceDocumentTests.cpp` test entry with the probe source. Keep the normal test target intact. For the baseline link the same probe to RC164. Use a trusted Python environment with NumPy and plyfile directly importable, including in the isolated child process. Run from the repository root in a private test workspace.

```sh
python3 -B docs/validation/rc166-recorded-roundtrip-2026-12-29.py "$PROBE"
"$BUILD/gsw_native_tests" guardsOrphanRecordedPly
python3 -B scripts/native_i18n.py
```

Linux x86-64、Qt 6.8.2、Python 3.12.16、NumPy 2.3.5、plyfile 1.0.3。基线原生树 `ef583962722ce22c1143f294d631576308bded53`，候选 `e71d4100f00274be4197cc0549e86fafa7b50011`。复用已核对的 CMake/Ninja 依赖和未改对象，增量重编三个受影响的原生单元、测试及探针。QtTest 实际用例 11 + 12 + 7 全部通过，另有三组初始化与清理，不计入 30 项。基线定向工程测试退出 4，合成驱动退出 1，候选均为 0。三语目录校验通过。没有重新链接完整应用或跑全部 CTest。RC153 评价器、18 个训练来源及可选工具未改。

仅合成 Linux CPU 源码候选。未验证实际训练、实景精度、可见 GUI、GPU 或 Windows，未安装或发布。合成データのみ。実学習、実測精度、実機画面、GPU、Windows は未検証です。Synthetic fixtures only. No real training, physical accuracy, visible GUI, GPU, Windows or installation claims.
