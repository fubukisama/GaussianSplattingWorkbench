# RC84 · 2026 年 12 月 28 日

[上一页 RC82](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/f2dbaa413ad70cf59a7cc39f961d61e18b165e47/docs/rc82-progress/README.zh-CN.md) · [首选源码候选](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/6e9c9b21c10cab2964f0dabdf50f3a449c94ab52) · [累计实测](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/6e9c9b21c10cab2964f0dabdf50f3a449c94ab52/docs/validation/rc84-cumulative-2026-12-28.zh-CN.md) · [逐轮数据](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/6e9c9b21c10cab2964f0dabdf50f3a449c94ab52/docs/validation/rc84-cumulative-2026-12-28.json) · [三语操作指南](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/6e9c9b21c10cab2964f0dabdf50f3a449c94ab52/docs/TEXT_POINT_IMPORT.md)

`cloud/gsw-rc84-20261228` 固定于 `6e9c9b21c10cab2964f0dabdf50f3a449c94ab52`，树 `f3a881584fe3285ed62570998d6f2b6d2b59ff35`。第一父为[累计 RC82](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/00fb0fd7ba75110b622913657c4006be38418716)，第二父为[独立 RC81](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/60b8c686ac7c20b2580c10da7ff77365bedba9c3)。只纳入保存版本与活动图层入口，沿用 RC82 文本解析器。未合并独立 PTX 或 E57 专项。现阶段供源码构建和无窗口复核，Windows 桌面仍待验收，未发布或安装。

## 要导出哪一层

两次保存可能看到完全相同的图层列表，删点结果却不同。符合条件的已保存单文件工程可在 Ctrl+E 的当前模型 XYZ/CSV 页复制版本与图层标识。关闭窗口，在对应源码根目录用 Python 3.11 以上版本执行[属性脚本](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/6e9c9b21c10cab2964f0dabdf50f3a449c94ab52/scripts/export_text_point_attributes.py)，自行替换工程、标识和全新的输出文件名。

```sh
python scripts/export_text_point_attributes.py "FILE.gsw" --saved-layer KEY --output "NEW.csv"
```

标识只核对所选版本与图层，无法认证来源或文件是否最新。窗口内普通导出仍只写坐标和显示色。历史快照继续要求明确给出可信工作 PLY 和必要删点记录。旧工程缺少单位或原始属性时，请从保留的原始资料核实后另导。

## 已验证和仍待验证的范围

- Linux CPU 无窗口合成联测。切换图层时未保存不给标识。明确另存并重开后，原包、另存件、搬移件分别导出 8、10、10 点，后两份 CSV 字节相同。误用旧标识和覆盖已有目标均拒绝。单文件属性往返 8 组，普通输出 16 份不变。17 份旧锁定计划及其 17 份迁移副本严格重开，旁文件与评价选测 9/9。
- 32,768 点文本导入相对 RC79 的 24 对合成计时中，23 对较快、1 对较慢，工作 PLY 一致。没有测得相对 RC82 的新加速，也不能推断整机耗时。
- 重编 MainWindow、导出对话框、工程文档、文本导入及相应元对象。局部链接核对新调用。脚本与说明两条安装规则已在隔离前缀验证。正式 CMake 配置停在 Qt6Svg 缺失。完整应用链接、CTest、窗口和剪贴板、E57、Windows、GPU、真实工程与训练未验。

## 每台 Windows 电脑分别待验收

1. 获授权后先保存可回退版本并备份工程、原件及配置。核对上方提交和树、构建配置、随附脚本与说明位置。由常用快捷方式启动，单独记录快捷方式目标、实际进程 EXE 路径和 SHA-256。版本号相同仍要核对文件。
2. 只用可丢弃的双层副本。切换三语和当前模型、集合范围，核对 Ctrl+E 显示条件。复制后关闭窗口，确认剪贴板仅含标识，没有保存、启动命令或写文件。未保存编辑时不提供旧标识。
3. 主动另存新副本再重开，用新标识导出，核对源摘要、活动层和删点。交叉使用旧标识应拒绝，原有目标字节不变，取消后可在空闲新目标重试。保留每台机器各自的验收记录，未执行项保持未验证。

[Full Mip 留存预检](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/1da32626590020faf729ab054153711ec207c8c6/docs/validation/rc77-full-mip-rescale-2026-12-28.zh-CN.md)与[控制点重准备](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/59eb0ca9b26a09fc09ad15302066d16420e1a79a/docs/validation/rc63-control-reprepare-2026-12-28.zh-CN.md)仍独立。单模型定尺度不能重绑融合质量。旧成对标签需从原件复核，不更改原批次、来源指纹或锁定记录。
