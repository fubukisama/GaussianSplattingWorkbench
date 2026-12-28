# RC68 · 2026 年 12 月 28 日

[上一页 RC67](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/f70d20531fd0d61f4da134d04fe5294cefc71b23/docs/rc67-progress/README.zh-CN.md) · [当前累计源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/ac260c1a8908894306227ac6c117cb487151d1c1) · [定尺度归档验证与恢复说明](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/80199efd8cf6b2dcf492b8c0ec7dbbc42d68d888/docs/validation/rc68-model-source-archive-2026-12-28.zh-CN.md)

**首选源码**为 `cloud/gsw-rc68-20261228`，提交 `ac260c1a8908894306227ac6c117cb487151d1c1`，树 `b860aa99addf3e69a0830c8f4a1b753d3e6d819c`。第一父为 [RC67](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b6665a3624feb37031e8d644379501b5da755efc)，第二父为[归档修复](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/80199efd8cf6b2dcf492b8c0ec7dbbc42d68d888)。相对 RC67 的产品变化仅限模型定尺度写出。未安装、未发布。

## 移动定尺度版本后再次导出

1. 保留原始文件，移动时复制整个版本目录。新归档按坐标记录中的原名保存相机文件。重新导出原输入时选 `source/original.ply`，不要将原相机直接配给新的 `scaled.ply`。
2. 相机缺失、相机或纹理摘要冲突时，恢复同一次导出的匹配附件，重新核对输入身份后再建新版本。旧记录本来没有相机引用仍可使用。旧包不会自动修复，找不到原件时保留未确认状态。
3. **Full Mip 仍不支持仅模型定尺度重绑**。保留原始及融合 PLY、滤波宽度、质量、坐标、相机和清单。需要已有坐标系时可使用完整融合包的坐标导出。不要删除质量记录或改写声明。

| 累计源实际复核 | 结果 |
| --- | --- |
| 定尺度、相机坐标、Full Mip 与两项 PLY 导出 | Linux CPU 合成回归 79/79，未跳过。涉及带引用与旧无引用格式、纹理、缺件、冲突和恢复 |
| 另用旧自动交付合成包串联 CLI | 2DGS、3DGS 移走输入及整组版本后，归档再次导出 2/2，原 PLY、坐标、相机逐字节一致，视图一致。完整 Full Mip 包拒绝仅模型定尺度，未生成版本，附件保留 |
| RC62 至 RC67 锁定批次 | 六份正常计划与六份迁移副本均严格重开，每份 18 项来源指纹、4 个任务、0 次尝试。旧计划和迁移副本各 27 个文件内容一致。改图、来源指纹变化及求解重放冲突仍拒绝 |
| RC67 原生回执 | 复用源码未变的无窗口探针。普通高斯正常 34/34 可选，8/8 错误成功回执跳过。RC68 累计源仍拒绝本轮六个证据完整的 Full Mip 合成包 |

## 以下两项保持独立

- [Full Mip 自动选用候选](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/9f55f71a8df5611eddb088eb5cb0db85182b6a25)（`cloud/gsw-rc68-full-mip-selection-20261228`）及[核验与复跑说明](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/9f55f71a8df5611eddb088eb5cb0db85182b6a25/docs/validation/rc68-full-mip-selection-2026-12-28.zh-CN.md)。原始模型和融合模型作用不同。六份旧样本缺清单且相机视图不一致，仍全部拒绝。现有生成器另建的六份完整合成包从 0/6 变为 6/6，整组迁移副本 1/1，共 7/7 实际读取指定米制交付。错迭代 7/7、错配或缺件 26/26 拒绝。旧普通高斯和失败回执行为保留。此项未进入 RC68，不改变定尺度限制或 `quality_accepted`。
- [控制点成对标签冲突与显式重准备](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/59eb0ca9b26a09fc09ad15302066d16420e1a79a/docs/validation/rc63-control-reprepare-2026-12-28.zh-CN.md)。旧版可能漏掉不合格的检查对。请保留原项目与锁定批次，从原始资料逐对复核，通过后另建版本及新计划。不能仅凭旧批次能打开认定检核合格。

Windows 上仍需用可丢弃副本从常用快捷方式启动，核对实际 EXE 路径、构建来源及 SHA，检查移包重开、缺件拒绝、补齐后新目标重试与原件保全。当前仅为 Linux CPU 与无窗口原生模块验证，未验 Windows、完整 GUI、硬件 GPU、训练、续训、实景精度、整套构建或安装。
