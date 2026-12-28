# RC94 · 2026 年 12 月 28 日

[上一页 RC91](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/aa7d760a9fd6d70559ae8bf28e8fab4024a0f52d/docs/rc91-progress/README.zh-CN.md) · [首选源码候选](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/cef743e28c0ca408654946ca0a9c42d3ec1fafd6) · [三语操作卡](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/cef743e28c0ca408654946ca0a9c42d3ec1fafd6/docs/PLY_CACHE_REFRESH.md) · [累计复核](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/cef743e28c0ca408654946ca0a9c42d3ec1fafd6/docs/validation/rc94-cumulative-2026-12-28.zh-CN.md) · [测试回执](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/cef743e28c0ca408654946ca0a9c42d3ec1fafd6/docs/validation/rc94-cumulative-2026-12-28.json)

**独立点云被同名新版替换后，普通重开仍可能看到旧点。** 大小和修改时间相同时尤其要留意。先保留原件和旧工程。旧工程仍需原版时，将新版另取文件名并作为新图层核对，不要套用旧删点记录。

若确认只处理独立普通 PLY，等写入结束并关闭使用中的视图。包含此改动的原生程序提供参数 `--rebuild-point-cache "Survey 01.ply"`。等待退出码 0 和 `rebuilt`，用同一拼写重开并核对点数、单位、范围与颜色。重建不会打开工程、重绑历史记录或刷新现有视图。并发更改及最后检查之后的取消仍有时间窗口。

## 实测

- [路径大小写](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/cef743e28c0ca408654946ca0a9c42d3ec1fafd6/docs/validation/rc90-native-ply-loader-2026-12-28.zh-CN.md)在重编 RC91 上可复现错读。RC94 正确区分两份文件，有无删点均匹配独立对照。普通命中保留快速判断，12 组读取次数和字节数与基线相同。
- [同路径显式重建](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/cef743e28c0ca408654946ca0a9c42d3ec1fafd6/docs/validation/rc92-ply-cache-refresh-2026-12-28.zh-CN.md)的 ASCII、二进制结果均与新文件一致。提交前再换版 2/2 被拒。独立进程建库中取消退出 3，旧缓存完好，换信号路径重试成功。
- [混合工程](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/cef743e28c0ca408654946ca0a9c42d3ec1fafd6/docs/validation/rc91-cumulative-2026-12-28.py)含两个文本图层、三个 E57 站。原包、新包和移动副本各导出 8 行，CSV 字节一致。两份正常旧站包可读，两份错站包均拒绝。18 份旧计划及其迁移副本严格重开，训练尝试为零。旁文件和评价选测 9/9，Full Mip 选用 7 例、拒绝 33 例均符合预期。

## 版本与限制

`cloud/gsw-rc94-20261228`，提交 `cef743e28c0ca408654946ca0a9c42d3ec1fafd6`，树 `efd2d000aecdb160608acb689057b9b72bb20d0a`。依次继承 [RC91](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8bf840a36af430b3d19acd60b797dbdc6f274437) 和 [RC92](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/42d2ec120196972f28d4f768fa3c261dab683ee6)，包含 RC90 路径修复。三语变更日志保留两条分支的记录。

- [RC91 既有限制](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/cef743e28c0ca408654946ca0a9c42d3ec1fafd6/docs/validation/rc91-cumulative-2026-12-28.zh-CN.md)继续适用。站记录、布局和点数无法证明工作 PLY 全部字节。RC88/89 摘要实验仍独立，请保留实验原包，避免用本版回存丢字段。PTX 性能实验、控制点重准备、Full Mip 重绑及 RC93 的独立工作均未合入。
- Linux CPU 合成验证。主入口已编译并做局部链接，实跑的是同一命令函数的无窗口子进程。Windows 文件系统及启动器待实机复核。未验证完整应用、GUI、GPU、实际扫描或训练，未发布或安装。
