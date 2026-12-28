# RC70 · 2026 年 12 月 28 日

[上一页 RC68](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/888bca7c80f51c8b02f1bb006074f8cb3c7d5f16/docs/rc68-progress/README.zh-CN.md) · [首选累计源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/ebd1117dbcb4150c50a557a4e4d502e2efc693bb) · [验收与复跑](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/ebd1117dbcb4150c50a557a4e4d502e2efc693bb/docs/validation/rc70-cumulative-2026-12-28.zh-CN.md) · [本轮实测数据](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/ebd1117dbcb4150c50a557a4e4d502e2efc693bb/docs/validation/rc70-cumulative-2026-12-28.json)

**首选源码**为 `cloud/gsw-rc70-20261228`，提交 `ebd1117dbcb4150c50a557a4e4d502e2efc693bb`，树 `e80f31984ea75d3ef50a64abb93e7d3272929786`。保留 [RC68](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ac260c1a8908894306227ac6c117cb487151d1c1)，采用 [RC69 分块读取](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/c6726262a0bd3cfd7bf17c2a83af3de89221877d)和[RC70 兼容保护](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/15d491485c01c432e7e5645e94e5e3eaddf7ba3d)的组合，并纳入已复核的 [Full Mip 自动选用](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/9f55f71a8df5611eddb088eb5cb0db85182b6a25)。不要单独采用未加强的 RC69。未发布或安装。

## 用户可见变化

- **PLY 坐标导出**对受支持的单表定长二进制输入分块读取。缺少已核对的读取器发行信息或接口不匹配时使用公开读取器。原始文件若已经短缺，返回结构化错误。登记后改变文件仍先拒绝摘要冲突。保留原件，恢复正确来源后在空目标重试。
- **Full Mip** 要保留完整输出目录。原始模型经融合后才是坐标导出的输入。清单、滤波、质量、相机或米制交付无法互相核对时不自动选用。不要删除质量记录，不能仅对模型定尺度后重新绑定 Full Mip。自动选用不代表质量通过。
- **旧批次**继续严格校验来源。七份 RC62 至 RC68 旧计划及七份迁移副本均重开。跨评价器声明不一致的比较仍退出 4，CSV 只有表头。[控制点重准备候选](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/59eb0ca9b26a09fc09ad15302066d16420e1a79a/docs/validation/rc63-control-reprepare-2026-12-28.zh-CN.md)保持独立。旧版成对标签冲突可能漏检，须以原始资料逐对复核，合格后另建版本和新批次。

## Linux CPU 合成验收

| 项目 | 实际结果 |
| --- | --- |
| 导出与归档 | plyfile 0.8.1 和 1.0.3 各 76/76，另测模型定尺度 36/36、交付 4/4。首次隔离副本漏带测试模块，补齐同源文件后原样重跑 |
| 两个正式包与公开回退 | 三种环境下 21/21 合法输出，共 84/84 摘要匹配 RC68，12/12 拒绝或取消符合预期 |
| Full Mip | 三种环境各 7/7 新包和迁移副本经原生读取，错迭代 7/7、错配或缺件 26/26 拒绝。旧样本不补写 |
| 普通高斯回执 | 历史 34/34 正常选用，8/8 手动编辑误报成功和 6/6 未成功回执跳过。8/8 同名冲突整组备份后可在空目标重试 |

三组有取消轮询的导出 CLI 各四对，RC70 比 RC68 耗时中位数下降 **74.2%–80.8%**，峰值 RSS 中位数增加 776–940 KiB。另一轮直接对照未加强的 RC69，兼容保护版耗时中位数增加 6.0–32.7 ms。计时仅限 plyfile 1.0.3、NumPy 2.3.5 的合成导出命令，不能外推为整套软件提速。未测固定的 NumPy 1.24.4 或 1.26.4 组合。

Windows 仍需用独立副本从正常快捷方式启动，核实 EXE 路径、构建来源和摘要，验证导出、取消、缺件拒绝、搬移后读取以及回滚。未测完整 GUI、硬件 GPU、真实训练及续训、实际精度、完整构建或安装。
