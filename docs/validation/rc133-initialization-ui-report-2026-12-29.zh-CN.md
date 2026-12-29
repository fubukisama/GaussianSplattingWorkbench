# RC133　从初始化检查表定位未通过的训练图像

基于 [RC132](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fe82c350212505cc58e0d82ee6dfb4ab9f05a8be) 的独立源码候选。只在 Linux CPU 上用合成数据测试。未合入首选版本、未发版、未安装。[运行记录与摘要](rc133-initialization-ui-report-2026-12-29.json)

## 怎样看结果

在初始化窗口选择 3DGS 或 2DGS，点击“检查范围与可见性”。新版表格最左两列显示相对图名和点中心投影结果，后面保留视图 ID、原始计数和比例。长图名可悬停查看。切换中、英、日语言沿用当前结果。另存检查报告会包含可用的训练图像相对路径，分享前请确认这些名字可以公开。

| 结果 | 依据 |
| --- | --- |
| 图像内有点中心 | 至少一个点中心通过近裁剪并投影到图像内 |
| 通过近裁剪的点均在画外 | 通过近裁剪的点数大于零，但图像内点数为零 |
| 无点通过近裁剪 | 有正深度点，但没有点中心安全越过后端近裁剪面 |
| 均在相机平面上或后方 | 点集非空且没有正深度点 |
| 未能判定 | 计数缺失或不满足嵌套关系，或无法识别逐行说明 |

固定后端要求相机 Z 大于 0.2，按训练坐标单位计算并留出 float32 舍入余量。该值不能直接解释成米。界面从现有报告读取门槛。这里只检查初始化点中心，不验证表面覆盖、2DGS 实际像素交点、掩码绑定、颜色来源、真实精度或训练就绪。缺少范围时显示需要输入，不为任何相机推断失败原因。

## 修复依据与兼容性

原版 worker 已统计所有训练视图，但原表只有 ID 和计数，多个失败视图没有图名或逐行解释。合成 COLMAP 输入含六个初始点、五个训练图像和一个保留测试图像。可见并集仍为 4/6。下表的原始计数来自真实检查结果。

| 训练图像 | 正深度 | 通过近裁剪 | 图像内 | 新增说明代码 |
| --- | ---: | ---: | ---: | --- |
| images/正面.png | 5 | 4 | 4 | inside |
| images/left A.png | 5 | 4 | 0 | outside |
| images/右 B.png | 5 | 4 | 0 | outside |
| images/near.png | 4 | 0 | 0 | near |
| images/behind.png | 0 | 0 | 0 | behind |

- [worker](../../native/worker/initialization.py) 仅在 `--operation inspect` 的 `gsw.initialization_report/1` 报告添加可选 `training_view_diagnostics[view_id]`，含 `image_path` 和 `reason`。从已核验的数据集按训练视图 ID 关联，复用现有逐视图计数，不重扫、不读取外部路径、不增加输出文件。归档版本、建议、训练准备、点集、相机选择、历史摘要及锁定来源逻辑不变。
- `success=true` 意味着检查报告已生成。上例仍返回 `status=invalid`，初始化版本创建仍拒绝。仅 `ready` 能满足现有创建按钮的状态条件。资料不全仍为 `needs_input`。新字段不参与任何准入判断。
- [对话框](../../native/src/InitializationDialog.cpp) 保留原六列的逻辑索引及 4096 行显示上限。旧 worker 无扩展时仍显示原统计。若新增内容令 worker 编码超出 16 MiB，回到未扩展的完整报告，原报告自身超限仍拒绝。Qt 主动另存时遇到更深的缩进超限，可改用紧凑 JSON 并继续核对同一上限及禁止覆盖。未实测 Qt 恰在上限处另存或第三方严格键集解析器。
- 未改后端投影、近裁剪、相机、尺度和点云。若几何检查失败，应复核原始相机方向、坐标框架、范围及点集出处。此处不会为通过检查而删视图、缩放或改裁剪面。

## 验收

- [新增 Python 测试](../../scripts/test_initialization_view_report.py) 4/4，通过原始导入 worker 和初始化 CLI。检查两后端的按 ID 绑定、训练组过滤、旧字段、缺范围、缺计数、仅新版本归档、身份不符退出 2、取消退出 130、拒绝覆盖及原目标重试。已有 RC132 五项和后端／准备／worker 选测 43 项共 48/48，含准备失败不发布、两个后端无效创建退出 2 和边界舍入。没有启动训练。
- 4 份检查结果移除唯一可选字段后，按原 worker 编码与对应 RC132 报告逐字节一致。正常 2DGS 对照的两版 `create-version` 输出报告一致，版本目录各 12 个文件逐字节一致。所有探针运行后，拒绝组和正常组原有文件分别有 29/29、23/23 个 SHA-256 不变。另用有界内存样本核对 worker 超限回退、超限拒绝和回退取消，均符合预期。
- [原生离屏探针](../../native/tests/InitializationCoverageProbe.cpp) 以同一个测试对象分别链接原版和新版对话框。两版对话框 × 两版真实 worker × 两个后端 × 两组输入，共 16/16 次退出 0。每组通过按钮启动一次检查，三语切换不重复启动。四种配对下拒绝组创建按钮均禁用，正常组均启用。两端均更新时，三语逐行图名和原因在拒绝组从 0/5 到 5/5，正常组从 0/2 到 2/2。每组还检查另存防覆盖、编辑清除旧结果、缺范围、取消后清空及同配置重试。
- 使用 Qt 6.8.2 与 GCC 14.2，复用已核验的运行库和离屏插件，缺少的三个 Debian 开发包只在隔离目录解包。原生翻译检查覆盖此次编译范围内 115 条界面源消息及完整 3125 项目录，三语均生成 3125 条译文。探针单独链接，未重建完整应用或执行全量 CTest，未验证 Windows、实际显示器布局、硬件 GPU、真实照片和训练。

## 定向复验

在有可信项目依赖的独立测试环境和新的临时 HOME 下，从源码根目录运行下列 Python 测试。附录 JSON 保留其余选测名称与探针原始退出记录。

```sh
python3 -B -m unittest -v scripts.test_initialization_view_report scripts.test_check_training_initialization
```

原生探针不加入默认构建。用 Qt 6 Core、Gui、Widgets 和 C++20 将探针与 `AppLanguage`、`InitializationDialog`、`InitializationEditor`、`InitializationPreview` 四个产品翻译单元、相应 moc 及应用原有 i18n 资源链接。使用 `scripts/native_i18n.py --emit-ts`、lrelease 和 rcc，将三语 workbench 与中日文 qtbase 译文置于 `:/i18n/`。仅用新建的临时合成项目。示例中的 `PROBE` 指向新探针，`CASE` 为新建空临时目录。

```sh
python3 -B - "$CASE" <<'PY'
from pathlib import Path
import sys
from scripts.test_check_training_initialization import imported, VIEWS
for label, views in [("mixed", VIEWS), ("good", [VIEWS[0], ("second.png", .02, 0.), ("holdout.png", 0., 1.5)])]:
    directory = Path(sys.argv[1]).resolve() / label
    directory.mkdir()
    imported(directory, views)
PY
for group in mixed good; do
  for backend in 3dgs 2dgs; do
    QT_QPA_PLATFORM=offscreen "$PROBE" "$PWD" "$(command -v python3)" \
      "$CASE/$group/project/datasets/small" "$group" details "$backend" || exit 1
  done
done
```

与 RC132 交叉验证时，第一个参数指定相应 worker 所在可信源码根目录。任一端为原版时，将 `details` 换成 `legacy`，验证六列兼容模式。两端都为新版时必须使用 `details`。
