# 2026-12-28 进度 · RC66 固定相机导入

**后续验证优先使用 [RC66 固定源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/ad4a29e03f172b191f919f152cd3894f219af09a)。** [cloud/gsw-rc66-20261228](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/cloud/gsw-rc66-20261228) 的提交为 [`ad4a29e03f172b191f919f152cd3894f219af09a`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ad4a29e03f172b191f919f152cd3894f219af09a)，Git tree 为 `dc8fc4cab92d5bb82127edb13bb97b1c1f13104a`。本次只合入相机导入保护、相应测试、说明和三语日志，沿用 RC65 的 PLY 读取保护及几何评价器。

| 顺序 | 来源与记录 |
| --- | --- |
| 第一父提交 | [`e81ccf229ba8d2db78c230c385828bbca4d4b779`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/e81ccf229ba8d2db78c230c385828bbca4d4b779) · [RC65 旧工程与几何评价记录](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/5b2d94a51a28841ae5134f0a4ae833631b7fb556/docs/rc65-progress/README.zh-CN.md) |
| 第二父提交 | [`47d459423c4cc487207e734f0d7d258eb98b608b`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/47d459423c4cc487207e734f0d7d258eb98b608b) · [cloud/gsw-rc66-training-input-20261228](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/cloud/gsw-rc66-training-input-20261228) · [原件路径丢失的旧版复现及独立测试](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/47d459423c4cc487207e734f0d7d258eb98b608b/docs/validation/rc66-camera-input-overwrite-2026-12-28.zh-CN.md) |

## 旧场景怎样处理

外部清单可能仍引用覆盖目标里的照片、初始化点表或标定文件。[导入服务](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/ad4a29e03f172b191f919f152cd3894f219af09a/native/worker/camera_import.py) 检出这种冲突会在替换前停止。若 `camera_invalid_output_path` 指向目标内的原件，请保留原清单和目录，换一个未使用的场景名重试，核对实际来源路径和 SHA-256 后再使用。旧版已丢失的文件须先从独立备份核实恢复，旧回执的 `sourceUnchanged` 单独不足为据。

**这项检查只保护本次导入引用的来源。** 若旧工程或锁定计划依赖原场景，始终使用新场景名。来源全部在目标外时，明确覆盖仍会替换所选场景。保留原工程、标定、定尺度请求和报告、训练计划及检查点。

## 本轮 Linux CPU 实测

使用 Python 3.12.16、Pillow 13.0.0、NumPy 2.3.5、SciPy 1.17.0、plyfile 1.0.3，另复用 Qt 6.8.2 无窗口探针。仅使用合成数据。下列方法数与工作流对照分别记录。

- **回归 25/25，0 跳过。** [相机导入](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/ad4a29e03f172b191f919f152cd3894f219af09a/native/worker/test_camera_import.py) 20 项，加 [XML 与 COLMAP](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/ad4a29e03f172b191f919f152cd3894f219af09a/native/worker/test_metashape_xml.py) 5 项，采用上方独立报告中的原命令。覆盖照片、非空及空点表、标定文件、归档重导入和取消。
- **命令行导入 8 组。** 用 RC65 的 [gsw_worker.py](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/e81ccf229ba8d2db78c230c385828bbca4d4b779/native/worker/gsw_worker.py) 先建立有效托管场景 `images`。在包含中文、日文和空格的工程目录中，用 RC66 执行 `--task import --config …`。设置为通用 JSON、自动识别通用 JSON、米制相机 JSON、Blender、TUM 轨迹、COLMAP 文本、Metashape XML 内部及本地坐标。8/8 拒绝覆盖清单引用的照片所在目录，退出 1，指明相对路径且无成功回执。8 份旧场景共 64 个文件的路径和字节均保留。
- **事务与重开。** 首次检查发现上级目录的事务日志会更新。分开核验后，8/8 失败均留下 `staging` 日志，调用 `--task import-recovery` 得到 `rolled_back`，旧场景仍可按原身份读取。改用新显示名“新场景 写真 再取込”后 8/8 成功，独立复制并按锁定身份重开 8/8。逐项核对 18 个照片引用及 10 个标定或来源档案引用。对来源完全在目标外的可丢弃旧副本 `images_other`，两版各 8/8 合法覆盖成功，同名目标内的 60 个文件逐字节相同。
- **计划与迁移。** 新建 RC65 合成计划，连同 RC62–64 的既有计划，原目录 4/4 和迁移副本 4/4 均严格重开。每批保留 18 项来源指纹及 4 个任务，涉及 2DGS 和 3DGS，未尝试训练。照片变化、来源指纹不符和求解记录不匹配仍被拒绝。另用一份 RC65 锁定工程副本，拒绝后在清理旧事务前立即换名成功，再重导入定尺度清单并迁移，原有 27 份文件和计划摘要不变。
- **定尺度重导入边界。** 初检以为新目录会另带请求及报告 JSON。两版对照确认，重导入的 10 个文件逐字节一致，输入档案摘要正确，规范清单内嵌的请求和求解结果与原件内容相同。两版均不额外复制独立的 `requests` 和 `reports` 文件。重导入不能替代原工程完整备份。
- **RC65 保护仍在。** 复用未变的原生模块重开并另存两份旧 `.gsw`。五层正常，六层中仅重名轴层被拒绝，图层清单和删点掩码未丢失。普通评价与旧报告回放通过，重名轴和两种原始高斯中心仍被拒绝。携带真实运行声明时，RC65 与 RC66 对照可比，RC64 与 RC66 因评价器不同退出 4，CSV 只有表头。不能据此认证实景精度。

**[控制点重准备修复](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/59eb0ca9b26a09fc09ad15302066d16420e1a79a/docs/validation/rc63-control-reprepare-2026-12-28.zh-CN.md)仍独立。** 成对标签冲突可能漏检，旧计划可重开不能证明检核合格。须从原始资料逐对核查，合格后另建版本和批次，禁止改写旧指纹。

## Windows 最小验收 · 尚未执行

两台电脑各自使用可丢弃的合成工程。先记录构建来源、正常快捷方式实际进程路径和 EXE 摘要，并核对实际调用的 `native/worker/camera_import.py` 的 SHA-256 为 `7dcfc2e5820f75726d1003b9bd82ecba2cc3013f780b0005da70ea71f20863e3`。

1. 准备已有场景 `images`，把合法相机清单放在其上级，引用 `images/右/same.png` 等文件。保存原清单、被引用路径及整个旧场景各文件的 SHA-256 和数据身份。
2. 通过固定相机导入选择清单，仅对该测试场景明确勾选覆盖。应拒绝，核对技术错误及原件相对路径。关闭后重开旧场景，逐项复核路径、摘要与身份。允许上级目录的工作事务日志变化。
3. 用同一清单换未占用的中文或日文带空格名称，关闭覆盖，重试并重开新旧场景。确认各自的照片、内外参、分组和身份与对应清单一致。若任何原件消失或改变，停止验收并保留副本。

本轮没有执行 Windows、完整 GUI、硬件 GPU、完整构建、安装、真实训练、检查点恢复或发布。未验证 Windows 路径别名、并发改名及磁盘故障。
