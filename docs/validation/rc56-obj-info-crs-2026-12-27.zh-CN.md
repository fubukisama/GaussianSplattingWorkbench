# RC56 · 模型定尺度时保留 PLY 的输入坐标参考系声明

基于 [RC56 `33973a649fc09af959c3d87b0f1b551335f23db1`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/33973a649fc09af959c3d87b0f1b551335f23db1)。仅涉及[已有 PLY 的定尺度导出](../../native/backend/model_scale_version.py)与[测试](../../native/backend/tests/test_model_scale_version.py)，未改动原生读取器、求解、训练或检查点。

## 可复现的问题

[原生 PLY 读取器](../../native/src/PlyPointCloudLoader.cpp)会将 `comment` 和 `obj_info` 交给[坐标解析器](../../native/src/SceneCoordinates.cpp)。用 `create-version` 新建局部米制模型时，两处旧坐标参考系（CRS）声明都会从输出 PLY 移除，但旧版仅从 `comment` 提取 `scaled.camera-scale.json` 的 `input_declared_crs`。因此，仅在 `obj_info` 声明的源 CRS 在新文件的来源记录中缺失，尽管源文件仍在归档里。

新版本从同一次读取的已核验归档原件提取以 CRS、coordinate_system、coordinate system 或 EPSG 键开头的声明，沿用已有格式化与去重规则。先列注释，再列对象声明。不同声明并列保留，未判定哪一个正确。保留原始输入身份和纹理注释序号。按[定尺度约定](../CAMERA_SCALE_P1.md)，局部变换不建立目标 CRS，也不执行重投影。原模型、历史输出及仅保存变换的版本不改写。旧版本需查阅归档原件，如需新来源记录可另建版本。

## 真实 CLI 对照

同一组三个带红色通道的点，通过 `native/worker/scale_constraints.py` 执行 `inspect` 和 `create-version`，用两源单位对应六米的合成距离约束做三倍定尺度。下表空值表示空字符串。

| 样例 | RC56 来源字段 | 修复后来源字段 |
|---|---|---|
| ASCII，`obj_info CRS: EPSG:32654` | 空 | `EPSG:32654` |
| 小端，`obj_info EPSG:32654` | 空 | `EPSG:32654` |
| 大端，`obj_info coordinate_system=site-grid` | 空 | `coordinate_system=site-grid` |
| 注释与对象均声明 32654 | `EPSG:32654` | `EPSG:32654` |
| 注释声明 32654，对象声明 32653 | `EPSG:32654` | `EPSG:32654; EPSG:32653` |
| 不声明 CRS | 空 | 空 |

新增一个测试方法、六个子用例。原版通过 2/6，失败 4/6，命令退出 1。修复后通过 6/6。加上原有的注释 CRS、单位、纹理与元素注释、归档原件回归，共 5/5 个方法通过，失败、错误、跳过均为 0，退出 0。检查了输出 PLY 的局部米制标记、X 坐标、红色通道、普通对象备注、归档和输入原字节，以及未产生 `output_crs`。

另用一行 ASCII 2DGS 与一行大端 3DGS，分别在两版运行 `inspect → solve → create-version`，复用原版输入身份和解摘要，共 12 次 CLI 调用。两版检查报告、解及写出的 PLY 字节相同，除 `input_declared_crs` 外附属文件字段相同。核对了相应轴数的对数尺度、透明度、红色通道和源文件 SHA-256。2DGS 的自由备注 `survey note mentions EPSG:32654` 未被认定为声明，3DGS 的显式声明从空值修正为 `EPSG:32654`。两份工作 PLY 的 SHA-256 分别为 `4612f947ba33407fb6f8326a1f3208371bf077b929f8525dc75061cbd2065183`、`b6715e3fa55648aaa7533d4c5ddd6fb7c6c9eb605bee5d2e586776fdac167dfe`。

## 复跑

Linux CPU，Python 3.12.16，NumPy 2.3.5，Pillow 13.0.0，plyfile 1.0.3。复用已有依赖，在源码根目录运行。若已可导入 plyfile，省略第一行。TEST_TMP 指向独立可写的临时目录。重现基线时只把新增测试带到 RC56 的独立副本，单独运行首个方法。

```bash
export PYTHONPATH="$PLYFILE_DIR"
export TMPDIR="$TEST_TMP" GSW_CAMERA_P1_TEST_ROOT="$TEST_TMP"
python3 -B -m unittest -v native.backend.tests.test_model_scale_version.ModelScaleVersionTests.test_metric_version_keeps_obj_info_crs_only_as_input_provenance \
  native.backend.tests.test_model_scale_version.ModelScaleVersionTests.test_metric_output_removes_obsolete_crs_but_retains_source_declaration \
  native.backend.tests.test_model_scale_version.ModelScaleVersionTests.test_native_unit_comment_syntaxes_do_not_survive_baked_metric_output \
  native.backend.tests.test_model_scale_version.ModelScaleVersionTests.test_element_texture_and_metadata_comments_rebind_in_the_original_global_order \
  native.backend.tests.test_model_scale_version.ModelScaleVersionTests.test_baked_model_uses_archived_source_even_if_live_file_changes_and_reverts
```

仅使用微型合成文件，未运行 GUI、完整原生测试、Windows、GPU、真实训练或现场精度验证。未安装或发布。
