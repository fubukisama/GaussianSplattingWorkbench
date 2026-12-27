# 旧模型复核卡 · 一份原始米制相机 JSON

适用场景为 [固定相机导入修复 `682e8386`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/682e83863c9ed8a8ce1d01298c4417940a4faa44) 之前使用过 `conventions + cameras[]` 清单的项目。[问题说明和原导入对照](rc61-camera-lens-2026-12-27.zh-CN.md)记录了旧版如何丢失镜头声明。**请保留原始清单、照片、标定、预处理记录和旧模型。仅靠旧版生成的针孔字段无法判定原镜头或照片是否校正。**

## 本地只读检查

在本页所在分支的完整源码根目录，选择一份保留原字节的相机 JSON 副本。使用已有 Python 环境，读取期间不要改动文件。

```sh
python -B scripts/review_metric_lens.py --input "cameras_metric.json"
```

[脚本](../../scripts/review_metric_lens.py)仅检查显式指定的一份清单，不查找相邻文件，不读取照片，不写模型、报告或新版本。终端 JSON 中的 `file` 是清单文件名，`camera_number` 从 1 开始，`view_id` 和 `image_name` 来自原记录。重名时用序号定位。输出可能含私人文件名，请只在本地查看。

| 状态 | 含义和处理 |
| --- | --- |
| `supported_declaration` | 该视图明确声明 `PINHOLE` 或 `SIMPLE_PINHOLE`、`undistorted=true`，且 `distortion` 为空或全零数值数组。仍须核对照片与内参是否配套。 |
| `conflicting` | 逐项检查 `conflicts`。显式不支持的投影、未去畸变或非零系数与固定针孔导入要求冲突。暂停沿用该视图的校正结论。 |
| `missing_or_unknown` | 查看 `missing`、`unknown` 和 `unresolved_global_fields`。不补默认值，不把全局字段套给单个视图。即使旧格式能导入也要回查标定和处理记录。 |
| `not_verified` | 文件不可读、结构或约定不适用，或选择了已归一化的历史清单。请回到原始导出文件。 |

有明确冲突时退出 1，其他缺项或无法检查时退出 2，全部逐视图声明符合且没有未解析的全局声明时退出 0。**所有结果的 `photo_correction` 都是 `not_verified`。** 本卡只核对上述三个原始字段，不解释其他别名，不验证 K、位姿、像素、标定精度、来源真实性或能否完整导入。

## 复核后的选择

根据原标定工具保留的记录，选用经过正确去畸变的照片和与其画幅、裁剪及像素坐标一致的针孔内参。缺失证据时保留未知，不能通过清零系数、改投影名或改旧清单解决。确认配套后再另行授权导入新目录，核对每个视图和相机分组，保留旧版本供追溯。

**合成验证**　Linux CPU 上 12/12 次调用符合预期。六视图混合清单中，第 2、3、4 个视图分别报未去畸变、投影冲突、非零系数，第 5 个缺声明，第 1、6 个声明符合。另测一视图三项冲突、微小非零系数、缺项、全局声明、旧清单和不适用输入等。样本没有照片。逐次核对 15 个文件摘要和 18 个目录条目，均未改变。未重跑完整导入套件，未验证实拍照片、Windows、GUI、GPU 或训练。

English · Read one original metric JSON. A supported declaration does not verify image correction. Keep the originals.

日本語 · 元のメートル単位の JSON を一件だけ確認します。宣言が対応範囲内でも画像の補正状態は未確認です。原本は保存してください。
