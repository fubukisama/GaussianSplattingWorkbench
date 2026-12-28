# RC68　模型定尺度后能否单独重开归档

基线为 [RC67 固定源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a351ecbcb7176c47bfb3330106029bd900a6ddff)。本次只改变“当前模型定尺度”创建新版本时的附件处理。独立源码候选，未发布、未安装。

## 保留和恢复

- 从坐标导出包创建新版本时，`source/original.ply` 和 `source/original.camera-scale.json` 保留原始字节。相机 JSON 按记录中明确引用的原名独立复制到 `source/`。移动版本时应保留整个目录。相机记录属于归档的输入坐标系，不能直接套到新定尺度的 `scaled.ply`。
- 若相机缺失或错配，先从保留的同一导出包恢复对应的相机文件。若记录的纹理不符，恢复纹理并重新检查输入身份，再重试。不要改写哈希或拿其他单位导出的同名文件替代。旧归档不会自动补齐。找不到原附件时，无法证明该归档完整。
- 仅模型定尺度无法把 Full Mip 的强制质量绑定转到改名的来源和新 PLY。存在同名 `.quality.json` 时，`create-version` 返回 `model_scale_unsupported_sidecar`。只有强制标记或质量引用而缺附件时返回 `quality_mip_sidecar_required`。对合法融合模型可继续使用原有坐标导出功能保留质量记录。它不提供本次定尺度求解。不要删除质量文件或标记以求通过。

## 复现和结果

在 Linux 上用合成小文件调用 [定尺度 CLI](../../native/worker/scale_constraints.py) 的 `--operation inspect` 与 `--operation create-version --model`，并使用 [坐标导出](../../native/backend/camera_scale_export.py) 重开来源。前后运行同一批 [五项新增回归](../../native/backend/tests/test_model_scale_version.py)。RC67 只有旧格式对照通过。其余四项分别出现三个子用例报错和三项断言失败。修复后五项均通过。

| 场景 | RC67 | 本候选 |
| --- | --- | --- |
| 2DGS、3DGS、普通点云，移走输入和新版本 | 3/3 返回创建成功，但归档都缺引用的相机 | 3/3 归档含原名相机，PLY、坐标记录和相机字节一致，可独立读回并再次导出 |
| 米制包缺相机或误放厘米版相机 | 两种情况均能创建残缺归档 | 分别返回 `camera_scale_export_camera_reference_missing` 和 `camera_scale_export_camera_hash_mismatch`，无版本目录，恢复原件后同一目标可用 |
| 带两张纹理的网格，第一张误换为第二张 | 仍返回创建成功 | `camera_scale_export_asset_hash_mismatch`，恢复后重检重试成功，移走版本后两份纹理均符合记录 |
| Full Mip 融合包完整或缺少质量记录 | 两种情况都写出带强制标记却无质量记录的 `scaled.ply` | 两种均不发布定尺度版本，恢复完整包后原有坐标导出可重开 |
| 旧版外层无相机引用的坐标记录 | 通过 | 通过，未凭文件名添加相机 |

另以 `python -B -m native.backend.camera_scale_export` 和定尺度 CLI 串联比较七个合成输入。2DGS、3DGS 归档再次导出从 0/2 成功变为 2/2。四个不完整或无法重绑的输入从全部写出变为全部拒绝，普通无附件 PLY 仍能创建。两轮各 7/7 输入目录在定尺度前后文件名和 SHA-256 均不变。两份高斯及普通 PLY 的原始 PLY、缩放 PLY、约束、解和变换，另加两份高斯原坐标记录，共 17/17 摘要与 RC67 相同。包含临时输入路径的描述文件及引用其哈希的记录未计入逐字节一致项。

合成高斯的训练到米制比例为 1/20，训练相机 X 为 5，原归档相机 X 为 0.25 m。把原模型 X 为 1/20 m 的点按约束放大三倍后，缩放模型 X 为 0.15 m。未改相机位姿、单位定义、求解规则、训练来源或检查点指纹。原来的检查和求解阶段仍可能通过，创建阶段会额外核对附件。

## 复跑范围

Python 3.12.16、NumPy 2.3.5、Pillow 13.0.0、plyfile 1.0.3。在已有依赖的仓库根目录运行下列命令，含上述五项在内共 79/79 通过，无跳过。

```sh
python3 -B -m unittest \
  native.backend.tests.test_model_scale_version \
  native.backend.tests.test_camera_scale_export \
  native.backend.tests.test_quality_mip_export \
  native.backend.tests.test_recorded_ply_export.RecordedPlyExportTests.test_textured_mesh_copies_and_binds_assets_and_reexport_remains_usable \
  native.backend.tests.test_recorded_ply_export.RecordedPlyExportTests.test_v3_validation_checks_active_edit_history_and_camera_semantics_not_hashes_alone
```

[版本写出实现](../../native/backend/model_scale_version.py) 沿用既有分阶段写出和独占复制机制，未自动修改旧包。未验证超大附件的额外读取成本、并发替换、断电、Windows 路径、原生 Qt 界面、完整构建、GPU、实际训练、实景精度或安装。
