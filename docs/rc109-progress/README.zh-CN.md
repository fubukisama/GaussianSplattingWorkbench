# RC109 · Windows 两台电脑交接单

[打开固定源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/a6a75210f92b138842f68e52e3862947af82ed94) · [只读预检脚本](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a6a75210f92b138842f68e52e3862947af82ed94/scripts/check_windows_handoff.py) · [参数说明](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a6a75210f92b138842f68e52e3862947af82ed94/docs/validation/rc108-windows-handoff-2026-12-28.zh-CN.md) · [上次交接](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/1d4dfa631394f2648fe566f334e5fd8f1204fa26/docs/rc107-progress/README.zh-CN.md)

**源码候选，未发布或安装。** 分支 `cloud/gsw-rc109-20261228`。下方已固定本次提交与完整树。RC108 说明仍以 RC105 为例，核对 RC109 时请用本页命令。不要从待查仓库的 HEAD 生成期望值。

## 逐台预检

在各自的 PowerShell 中指定可信绝对路径。用 Python 3.12、支持 `--no-lazy-fetch` 的 Git、仓库外的固定脚本和完整、静止的普通 Git 工作副本。脚本文件 SHA-256 为 `fb1239e1d64739bab61550c9ce2e18e6c6867f31d2261c1a55eb81b8a7586d5c`。A 机用 A，B 机改成 B 并重新指定本机路径。最后两行依赖参数按实际提供，缺项可省，删行时一并调整续行符。

```powershell
$Slot = 'A'
& $Python -I -B -S $Tool --slot $Slot --repo $Repo --git $Git `
  --commit a6a75210f92b138842f68e52e3862947af82ed94 --tree d668f6e9e3eb26749a4c9808a02a6d26c01ce9dd `
  --cmake $CMakeRoot --qt $QtPrefix --codec $CodecPrefix `
  --msvc $CompilerBin --vs-tools $VsTools --python $QaPrefix
$LASTEXITCODE
```

分别在本地留存 JSON 和退出码。**2** 表示源码不符、本地有更改、分歧或证据不全，保留原件并停止。**3** 按 `missing_groups` 核实依赖。**0** 仅供人工复核，`file_only` 不证明版本、ABI 或可运行。无有效回执也要停。脚本不联网、不更新。A/B 是人工标签，不能证明设备身份。

**部署待验。** 先备份配置、旧程序、工程、原件与锁定计划，确认可回滚。另行获准后隔离构建，逐机记录工具链、配置、测试结果和程序 SHA-256。用可丢弃工程验证三语、视口、多模型、Ctrl+E、系统粘贴、取消与重开。部署获准后从日常快捷方式启动，核对目标、实际进程路径及 EXE 摘要。Windows、硬件 GPU、完整桌面操作和真实训练均待验。

## 证据归属

- **RC109** 仅合入 RC106 证据、RC108 工具与测试、说明及三语日志。原生树 `a9182867429d0c96402eb1be4a063a16bec19dd2` 与 RC107 相同，未重编。训练、旧计划、指纹规则和原报告不变。Linux 合成仓库运行 [9 项测试](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a6a75210f92b138842f68e52e3862947af82ed94/scripts/test_check_windows_handoff.py) 全通过，含分歧和假依赖。另从独立模板预先固定新旧两组提交和树，再复制为 A/B。按各自目标、交叉目标、B 修改后及复查 A 的顺序，6 次退出为 `3 3 2 2 2 3`，每次所有合成文件及 Git 索引的内容和修改时间保持不变。
- [RC107 新 Linux 程序](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a6a75210f92b138842f68e52e3862947af82ed94/docs/validation/rc107-cumulative-2026-12-28.zh-CN.md) SHA-256 前缀 `ce6cfc56c583`。裁剪、缓存重建、取消及重试实跑，CTest 选测 9/9，未选 181，QtTest 内跳过 3 行。[RC94 旧程序](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a6a75210f92b138842f68e52e3862947af82ed94/docs/validation/rc96-rc94-build-and-cli-2026-12-28.zh-CN.md) 前缀 `4d5c99de8169`，选测 20/20，未选 170，内跳过 7 行。[旧版离屏](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a6a75210f92b138842f68e52e3862947af82ed94/docs/validation/rc98-rc94-ui-smoke-2026-12-28.zh-CN.md) 三语启动 3/3，独立控件 6/6，多模型 **0/1**，模型未就绪即退出 2，未触发导出。OpenGL 与 Xvfb 受限。两版结果分开保留。

## 使用要点

- [文本导入](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a6a75210f92b138842f68e52e3862947af82ed94/docs/validation/rc82-cumulative-2026-12-28.zh-CN.md) 在 32,768 点合成数据上，RC82 相对 RC79 首次 XYZ、CSV 中位耗时分别下降 75.4%、74.3%，工作 PLY 逐字节一致。仅限该阶段。[等长且修改时间相同的替换](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a6a75210f92b138842f68e52e3862947af82ed94/docs/PLY_CACHE_REFRESH.md) 仍可能命中旧缓存，保留原件并核实来源。
- [SPZ 选档](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a6a75210f92b138842f68e52e3862947af82ed94/docs/validation/rc106-spz-size-quality-2026-12-28.zh-CN.md) 保留 RC105 上的 [48 轮合成测量](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a6a75210f92b138842f68e52e3862947af82ed94/docs/validation/rc106-spz-size-quality-2026-12-28.json)，未重测。接收端支持 v4 时先试默认平衡档。65,536 点 SH3 示例中紧凑、平衡、高质量分别占 1,796,446、2,145,844、3,310,667 字节。全档有损，位置误差按源单位，未衡量视觉质量。保留三轴 3DGS 原始 PLY，2DGS 不适用。
- 固定相机无跨组重复摘要仍须核对位姿求解和分组。[掩膜诊断](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a6a75210f92b138842f68e52e3862947af82ed94/docs/validation/rc100-masked-metric-availability-2026-12-28.zh-CN.md) 保留缺测与 `hold`，不据此认证独立测试或训练。RC88/89、PTX 提速实验、控制点重准备和 Full Mip 质量重绑仍独立，不重绑旧批次。
