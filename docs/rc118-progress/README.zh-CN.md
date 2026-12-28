# RC118 · 照片导入正式复测补充

[继续使用 RC117 双机交接页](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/e250aef27541f769c1a75454aef8f39e8f689cac/docs/rc117-progress/README.zh-CN.md) · [RC118 复测报告](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/482ad5a594bd1abf90ded72695f3658fecfaae5e/docs/validation/rc118-registered-python-recheck-2026-12-28.zh-CN.md) · [命令、环境与摘要](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/482ad5a594bd1abf90ded72695f3658fecfaae5e/docs/validation/rc118-registered-python-recheck-2026-12-28.json)

**正式 CTest `native_compute_import` 复测 1/1 通过，内部用例 2/2，退出 0。** 通过原有 CMake 选项 `Python3_EXECUTABLE` 选取已核实的虚拟环境，在单独的 Linux 配置目录中只运行这一项。参数、工作目录与超时保持原样。确认首次照片导入、拒绝重名覆盖、图片摘要不变及只读任务观察。

- 现有虚拟环境可从自身加载 plyfile 1.0.3，并使用可信基础环境的 NumPy 2.3.5 和 Pillow 13.0.0。两台电脑请分别验证所选解释器的隔离导入能力。仅核对 Python 程序摘要不能区分两个环境。
- 首次配置没在默认路径找到 Qt 翻译，退出 1。明确指定已核实的中日文文件后配置退出 0，才进入正式测试。
- [RC111 首轮失败](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/3c22499babd10c51853d40f00e11687f2e135590/docs/validation/rc111-pure-cpu-regression-2026-12-28.zh-CN.md)继续保留。190 项中整组选过 42 项，首轮 41 通过、1 环境失败，另外 148 项未整组选测。没有把复测计成新增覆盖。

RC118 只追加两份证据。交接检查仍以 [RC117 源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/3c22499babd10c51853d40f00e11687f2e135590) 的提交和整树为准。未重新构建主程序，Windows、完整 GUI、硬件 GPU、真实训练与安装仍待独立验收。
