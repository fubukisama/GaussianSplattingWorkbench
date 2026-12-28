# RC105 · 源码交接与验收摘要

[获取固定源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/5a6325b849806cd7471eeea685450371ac20208e) · [上次交接](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/4aac1cc4dbf1ad3a5229e896162faea4b83b05de/docs/rc102-progress/README.zh-CN.md)

**源码候选，未发布或安装。** 分支 `cloud/gsw-rc105-20261228`，提交 `5a6325b849806cd7471eeea685450371ac20208e`，树 `0cb51efd1be6cab92f74c2164e25005bd5e0c6d2`。在 RC102 上原样增加 9 份验证材料。应用、训练与脚本均未改变。

## 按工作选择入口

- **扫描和点云**　[E57 多站](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/5a6325b849806cd7471eeea685450371ac20208e/docs/E57_STATIONS.md)搬移后逐站核对，缺件或站点不符时保留原包。[PTX](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/5a6325b849806cd7471eeea685450371ac20208e/docs/PTX_SCANS.md)按站检查变换与空采样。[普通 PLY](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/5a6325b849806cd7471eeea685450371ac20208e/docs/PLY_CACHE_REFRESH.md)同路径、同长度和同修改时间替换后可能仍见旧点。给新版另取名，确认需要重建时用原生参数 `--rebuild-point-cache "Survey 01.ply"`。重建无法认证旧来源。
- **文本属性**　[XYZ / CSV](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/5a6325b849806cd7471eeea685450371ac20208e/docs/TEXT_POINT_IMPORT.md)导入时核实单位、原始列和有效位。普通窗口导出仅有坐标与显示色。原始属性请在源码根目录运行 `python scripts/export_text_point_attributes.py "FILE.gsw" --saved-layer KEY --output "NEW.csv"`，替换已保存版本的图层标识和新文件名。
- **模型交付**　[LAS / LAZ](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/5a6325b849806cd7471eeea685450371ac20208e/docs/LAS_POINT_CLOUDS.md)保留原始记录与工程版本。[SPZ](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/5a6325b849806cd7471eeea685450371ac20208e/docs/validation/rc104-gaussian-spz-roundtrip-2026-12-28.zh-CN.md)是有损 3DGS 交付格式，须另存原始 Gaussian PLY。两轴 2DGS 不可直接按三轴导出。
- **图像有效区**　按[显式映射与固定视图步骤](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/5a6325b849806cd7471eeea685450371ac20208e/docs/validation/rc99-cumulative-2026-12-28.zh-CN.md)核对版本、分组和预测清单。需要时用[逐指标诊断](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/5a6325b849806cd7471eeea685450371ac20208e/docs/validation/rc100-masked-metric-availability-2026-12-28.zh-CN.md)。有效黑像素照常计入，缺图保留分母。无完整 11×11 有效窗时 SSIM 未知。退出 3 为 `hold`，2 为拒绝。没有掩膜训练或独立盲测认证。

## 实测范围

**本轮 Linux CPU**　核对 1047 个原生文件和两组探针源码摘要，原生树 `9ed17db1a4f10236122407cbef4b2d24047bb999`。复用已构建程序，未重编主程序。

- [RC101](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/5a6325b849806cd7471eeea685450371ac20208e/docs/validation/rc101-las-laz-exchange-2026-12-28.zh-CN.md) 的 `native/tests/las/run.py codec` 直接复跑通过。独立读回 25 份、123 条记录，与原报告逐项一致，坐标最大差 0。工程搬移、删点与裁剪为原轮证据。
- [RC104](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/5a6325b849806cd7471eeea685450371ac20208e/docs/validation/rc104-gaussian-spz-roundtrip-2026-12-28.json) 的 SPZ 原生方法 2/2，v3、v4 往返 18/18，拒绝或取消 13/13，合法重试 13/13。结果 JSON 逐字节相同。最大单轴误差 0.0001220703125 源单位，旋转约 0.0983°。

**沿用证据**　[RC96 链接的 Linux 主程序](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/5a6325b849806cd7471eeea685450371ac20208e/docs/validation/rc96-rc94-build-and-cli-2026-12-28.zh-CN.md) 当时选测 CTest 20/20，170 项未选，QtTest 另有 7 行跳过。[离屏检查](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/5a6325b849806cd7471eeea685450371ac20208e/docs/validation/rc98-rc94-ui-smoke-2026-12-28.zh-CN.md)三语启动 3/3，独立对话框 6/6。**多模型 0/1**，等待模型就绪失败，未到导出动作，OpenGL 和 Xvfb 受限。[RC102 合成测试](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/5a6325b849806cd7471eeea685450371ac20208e/docs/validation/rc102-cumulative-2026-12-28.zh-CN.md) 59/59。旧锁定计划不得重绑。

[RC82 导入计时](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/5a6325b849806cd7471eeea685450371ac20208e/docs/validation/rc82-cumulative-2026-12-28.zh-CN.md)仅覆盖 32,768 点合成样本与 RC79 的配对对照。首次 XYZ、CSV 中位耗时分别下降 75.4%、74.3%，再次导入下降 27.3%、23.5%。未测 RC105 整机速度或帧率。

## 两台 Windows 电脑分别待验

1. 备份程序、配置、工程和原件并确认能回滚。按上述提交和树隔离构建，记录工具链、配置及 EXE SHA-256。未经授权不覆盖安装。
2. 用可丢弃副本实测三维视口、多模型加载、Ctrl+E、跨应用粘贴、导出取消与重试、工程搬移及重开。部署获准后从日常快捷方式启动，逐台核对目标、实际进程路径与 EXE 摘要。
3. 真实模型、硬件 GPU 和训练需另行验收，核对实际数据、锁定来源及产物。RC103、RC88/89、PTX 性能实验、控制点重准备和 Full Mip 质量重绑继续独立。
