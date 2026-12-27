# Gaussian Splatting Workbench · RC34 进度

**2026 年 12 月 27 日 · 截至 RC34**　[查看源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/a23a1473cb8b7ccd1f2d0b55becfa9e3b948e787) · [查看实测记录](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a23a1473cb8b7ccd1f2d0b55becfa9e3b948e787/docs/validation/rc34-2026-12-27.zh-CN.md) · [机器索引](index.json)

[累计源码](#累计源码) · [已合入专项](#已合入的专项) · [F11 移植](#仅移植产品改动) · [未合入候选](#尚未合入的产品候选) · [独立测试](#独立测试分支)

本页记录 15 个公开分支。请从上方的源码链接查看 RC34。进度分支沿用昨日文档基线，仓库首页原有的 Windows 预览安装器不包含本次更新。RC35 在本快照时仍进行中。

**RC34 的 14 个应用入口共运行 23 次，通过 20 次。** 另有 9 个桌面会话全部完成，涵盖 F11、工程恢复和源坐标导出。以下三次失败仍保留在分母内。

- **网格显示**有一次超过原时限。未优化构建用 11,216 毫秒完成显示，门槛为 10,000 毫秒。常驻与默认显示均保留 2,097,152 个预览三角形。
- **工程保存**在含符号链接的临时路径下两次失败，直接路径 3/3 通过。RC31 对照也能复现。复测时宜用不含符号链接的独立临时目录和工程副本。

**点云**在 110,592 点样本上连续三次稳定，中位数 5.834 秒。10,077,696 点拖放后隐藏图层，24 MiB 读取预留归零。再次显示用 19.878 秒稳定，切回时两层和源文件保持。千万点样本未显示提速。Linux 内存读取使用真实 procfs，受限 cgroup 仅用隔离样例验证。

所有结果来自已有 Linux 合成验证。图形测试使用 Mesa 软件渲染或 Qt 离屏环境。本页只核对公开提交和已有证据，未重跑程序。没有验证 Windows、硬件 GPU、实际工程、现场测量精度或安装状态。各组可能复用同一会话，不能相加。局部优化只把网格缓存和 PLY 载入两个文件从 `-O0` 改用 `-O2` 编译，未改默认构建参数。

## 累计源码

从最新到最早排列。各条标题打开对应提交中的验证报告。短提交号链接到 GitHub 提交详情，父提交按原顺序列出。

### [RC34 · 当前累计源码](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a23a1473cb8b7ccd1f2d0b55becfa9e3b948e787/docs/validation/rc34-2026-12-27.zh-CN.md)

合并 RC33 与点云修复，保留工程历史、导航、扫描导入、F11 和网格修复。

14 个应用入口，跨配置与复跑共 23 次，通过 20 次。网格未优化 2/3、局部优化 5/5，分页 3/3。桌面 9/9、扫描 7/7 和 4/4、导航 8/8。未优化网格超过完整显示时限，含符号链接的临时路径保存两次失败。未跑完整 CTest。常驻点云两张初始截图有差异，独立补拍一致，临时锁警告仍在。

[`a23a1473`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a23a1473cb8b7ccd1f2d0b55becfa9e3b948e787) · 父提交 [`fe580c10`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fe580c10dfe2ae12e742875ecd9b7ceb5d6a22c1)、[`8c66b09d`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8c66b09dbc663a149456cd2114defbe53536ed1b)

### [RC33 · 合并网格内存修复](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/fe580c10dfe2ae12e742875ecd9b7ceb5d6a22c1/docs/validation/rc33-2026-12-27.zh-CN.md)

组合 RC32 焦点处理与网格分页。

11 个应用入口，跨配置及复跑共 15 次，通过 11 次。网格未优化 0/3，局部优化 5/5。历史 3/3，扫描 4/4，导航 8/8。另 179 个注册项未纳入。核心入口首轮 5/6，`#136` 英文坐标提示原样复跑通过，首次失败原因未定。

[`fe580c10`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fe580c10dfe2ae12e742875ecd9b7ceb5d6a22c1) · 父提交 [`72353a3d`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/72353a3d205f181fbce1e076b4aca471b2c625a3)、[`1fd500a6`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/1fd500a680f359a8ff27ea83fc89c9dfeb488782)

### [RC32 · 浮动面板](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/72353a3d205f181fbce1e076b4aca471b2c625a3/docs/validation/rc32-2026-12-27.zh-CN.md)

F11 只切换当前焦点所在的窗口，Esc 退出全屏。

桌面 26/26，551 步、167 帧，含 31 次 F11。扫描 22/22，导航 8/8，拖放检查点 211/211。语言检查首次被 120 秒外层上限中断，按原 300 秒限制复跑通过。未复测直接迁移已加载视口。

[`72353a3d`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/72353a3d205f181fbce1e076b4aca471b2c625a3) · 父提交 [`6b83014b`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/6b83014b10350ba54ec0b7fb6e627d968342ed37)

### [RC31 · 合并扫描保护](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/6b83014b10350ba54ec0b7fb6e627d968342ed37/docs/validation/rc31-2026-12-27.zh-CN.md)

在历史恢复和导航基础上合入批量导入保护。单个 PTX 或 E57 的各站一起加入。

拖放检查点 211/211，视口 5/5，扫描场景 22/22，导航 8/8，截断追加后的导出核对 7,408/7,408 行。工程相关测试 139 通过、0 失败、2 跳过，缺真实网格与已知坐标 PLY。取消时序测试分支未合入。

[`6b83014b`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/6b83014b10350ba54ec0b7fb6e627d968342ed37) · 父提交 [`4de12135`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/4de121350c18082cfe599fcac4ee932547a2ac3c)、[`b15879b6`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b15879b6d1b5237e4579d32971d65aa7f8aa07e2)

### [RC30 · 恢复与导航](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/4de121350c18082cfe599fcac4ee932547a2ac3c/docs/validation/rc30-2026-12-27.zh-CN.md)

合并 RC29 和导航专项，增加浮点资源不可用时的回退。

工程包 29/29，视口 5/5，固定点云探针 8/8，模拟回退 10/10，标定网格 42/42。 23 对帧中 22 对一致。首轮 2DGS 有一帧差异。测试程序直接跨顶层窗口迁移已加载视口时，RC29、RC30 均退出 139，普通菜单没有这个入口。

[`4de12135`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/4de121350c18082cfe599fcac4ee932547a2ac3c) · 父提交 [`1b101c30`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/1b101c3050b0c41971c9e29f0f47b28a7b77e063)、[`9be39389`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/9be3938928600cbb3ceefe9439391df97e0f15a2)

### [RC29 · 工程历史](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/1b101c3050b0c41971c9e29f0f47b28a7b77e063/docs/validation/rc29-2026-12-27.zh-CN.md)

单文件工程优先标明未打包的模型，选择历史时提示缺失的工作 PLY，恢复时核对内容。

CTest 选跑 6/6，另 184 项未跑。6 个桌面会话完成目标，其中 2 次验证正常退出，其余由驱动结束。未跑照片审查。选中记录只检查元数据，无法找回缺失原件。

[`1b101c30`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/1b101c3050b0c41971c9e29f0f47b28a7b77e063) · 父提交 [`aba4ad15`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/aba4ad1540495ed7a01639a99a4bb69d1b725729)

## 已合入的专项

点云、网格、扫描和导航的提交均在 RC34 父链内。F11 只合入对应的源文件，单独列在这四项之后。

### [RC31 专项 · 点云和 Linux 内存](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8c66b09dbc663a149456cd2114defbe53536ed1b/docs/validation/rc31-point-budget-2026-12-27.zh-CN.md)

同次绘制复用索引校验，页面放得下时略过淘汰扫描。Linux 读取可用内存及可见的 cgroup 限制。

原入口从 6/7 到 7/7。普通点云两版各 3/3，稳定中位数从 16.751 秒降到 6.223 秒。原探针 2/4 到 4/4，扩展后 9/9。千万点样本各一次，18.330 秒与 18.510 秒，无速度收益。仅验证 cgroup 解析样例，XCB 启动失败。

[`8c66b09d`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8c66b09dbc663a149456cd2114defbe53536ed1b) · 父提交 [`6b83014b`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/6b83014b10350ba54ec0b7fb6e627d968342ed37)

### [RC31 专项 · 网格内存](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/1fd500a680f359a8ff27ea83fc89c9dfeb488782/docs/validation/rc31-mesh-2026-12-27.zh-CN.md)

分阶段回收分桶暂存与上传缓冲，保留原预算和几何质量。

未优化时两版均 0/3。仅优化两文件时由 1/3 到 3/3，候选关联入口 2/2。几何 9/9、账本 12/12，均不含初始化和清理。未优化时 `#45`、`#118`、`#126` 仍失败。诊断程序的另一次通过不替代原结果。

[`1fd500a6`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/1fd500a680f359a8ff27ea83fc89c9dfeb488782) · 父提交 [`6b83014b`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/6b83014b10350ba54ec0b7fb6e627d968342ed37)

### [RC28 专项 · 批量扫描](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/b15879b6d1b5237e4579d32971d65aa7f8aa07e2/docs/validation/rc28-scan-batch-2026-12-27.zh-CN.md)

按文件顺序导入，截断的 PLY 不加入图层。替换确认期间源文件消失时保留未保存的删点。

拖放检查点 211/211，混合场景 22/22，扫描工作盘 10/10，内存盘 9/10。四套测试 137 通过、2 跳过。 PTX 后段取消在内存盘单独复测 2/6。未提供真实网格和坐标文件的两项跳过。

[`b15879b6`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b15879b6d1b5237e4579d32971d65aa7f8aa07e2) · 父提交 [`aba4ad15`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/aba4ad1540495ed7a01639a99a4bb69d1b725729)

### [RC28 专项 · 透视导航](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/9be3938928600cbb3ceefe9439391df97e0f15a2/docs/validation/rc28-nav-unit-2026-12-27.zh-CN.md)

在 100 米合成后墙上，米与厘米场景的导航支点局部 Y 差从 48.817698 毫米降为这次读数的 0。

两版各 24 个主窗口进程、64 次双击，候选视口检查 4/4，翻译测试 17/17。同相机的 36 对诊断一致。连续转动后有 6 对诊断不同。RC30 另补浮点目标绑定失败回退，支点差不能代表现场测量精度。

[`9be39389`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/9be3938928600cbb3ceefe9439391df97e0f15a2) · 父提交 [`aba4ad15`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/aba4ad1540495ed7a01639a99a4bb69d1b725729)

## 仅移植产品改动

### [RC30 专项 · F11 焦点](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/18a26a4f55b0e3494f354fec3f5b6084da24d3d5/docs/validation/rc30-lifecycle-2026-12-27.zh-CN.md)

只移植 WindowUi.cpp 到 RC32，原专项提交及测试探针不在 RC34 父链中。

候选 13 个桌面会话、358 步。三档窗口按键 36/36、射线检查 68/68，补齐桌面目录后入口 7/7。缺少桌面目录时基线和候选各一次失败。RC30 初测面板焦点 0/2。直接迁移视口的退出 139 未修复。

[`18a26a4f`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/18a26a4f55b0e3494f354fec3f5b6084da24d3d5) · 父提交 [`4de12135`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/4de121350c18082cfe599fcac4ee932547a2ac3c)

## 尚未合入的产品候选

### [RC32 专项 · 小屏布局](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/02225085ecd4b7e316d44d298f9c551d94d4a01c/docs/validation/rc32-layout-2026-12-27.zh-CN.md)

调整日文提示换行、停靠标题高度和编辑历史滚动区域。

报告中的候选外观 4/4，内置布局 12/12，窄屏编辑 3/3，双倍缩放提示 9/9，自动比例面板 3/3。 800×500 逻辑屏幕、日文手动 150% 的面板检查 0/1，任务表仅 4 像素，工程树为 0。额外 GUI 验证未完成。未重试。

[`02225085`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/02225085ecd4b7e316d44d298f9c551d94d4a01c) · 父提交 [`72353a3d`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/72353a3d205f181fbce1e076b4aca471b2c625a3)

### [RC33 专项 · 任务状态与日志](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/181a3e00f984b1d89d17f5f7f0c95b7302b27d5f/docs/validation/rc33-training-log-2026-12-27.zh-CN.md)

防止同步回调重复启动任务，修正日志在 CR 与 LF 之间截断时的选择偏移。

进程监控 29 通过、0 失败、15 跳过。任务记录 10/10，详情选区从 5/9 到 9/9，三语片段各 8/8，合成子进程 5/5。跳过项涉及 Windows 进程树、持久身份及批处理控制。未跑完整任务窗口、工程关闭恢复或训练。

[`181a3e00`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/181a3e00f984b1d89d17f5f7f0c95b7302b27d5f) · 父提交 [`fe580c10`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/fe580c10dfe2ae12e742875ecd9b7ceb5d6a22c1)

## 独立测试分支

这两条分支仅用于验证，均未合入 RC34。新的定向结果不改写既有的广泛回归。

### [RC29 · 广泛回归](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/27b112ab7ec9e43e243211d0c4698567be89e3ea/docs/validation/rc29-native-regression-2026-12-27.zh-CN.md)

独立测试程序调整平台探针、照片审查和文本测试。

注册 194 项，执行 190 项。末次 182 项通过、8 项失败、4 项未跑。通过数含 3 个新增探针。原版照片对照第二轮 10/12，测试版 12/12。`#43` 在 Linux 返回成功，未执行 Windows 标题栏操作。

[`27b112ab`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/27b112ab7ec9e43e243211d0c4698567be89e3ea) · 父提交 [`1b101c30`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/1b101c3050b0c41971c9e29f0f47b28a7b77e063)

- 主项目末次失败为 `#45 网格升降档`、`#60 日文外观`、`#76 点云稳定`、`#79 自适应布局`、`#118 隐藏网格重显`、`#126 默认网格时限`、`#160 系统内存`。另一个失败是更新器的 `#1 update_ui_public_boundary`。更新器使用测试辅助进程，未运行真实 Windows 更新。
- 未跑的是 `#50` 大网格以及 `#114`、`#119`、`#120` 三个高负载高斯交互入口。内部 QtTest 跳过 22 项，Python 跳过 56 项，与这四项分开计数。

### [扫描取消时序](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/0db11dab506dd800152d562d4cc23b67460de464/docs/validation/rc28-scan-cancel-2026-12-27.zh-CN.md)

分开记录实际点击取消、读完尚未接纳以及按钮消失的时机。

正式进程 64/66，通过受控检查 54/54，原计时检查 10/12，0 跳过。两次内存盘试验在点击前已完成，仍计失败。早期三次联合断言缺少点击证据。受控边界不能估计自然发生率。

[`0db11dab`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/0db11dab506dd800152d562d4cc23b67460de464) · 父提交 [`b15879b6`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/b15879b6d1b5237e4579d32971d65aa7f8aa07e2)

## 核对版本

- 本次源码提交为 `a23a1473cb8b7ccd1f2d0b55becfa9e3b948e787`，树为 `b7ecd0860cba68713fcb7b63f9ff73c050e27e2a`。
- 快照时 `main` 为 [`8ef45bb5`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8ef45bb5b224fb339f3739cac0c34e308ebe1166)。[昨日 RC28 进度](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/ce21ba44e1484b3fc58094cce8d599f6d05a6c03/docs/rc28-progress/README.zh-CN.md)保留原始结论。
- [index.json](index.json) 记录每项的分支、完整提交、树、顺序父提交、报告地址与文件对象。`inRC34` 仅表示提交本身是否在 RC34 的历史中。`inclusion` 为 `partial` 时只采用指定文件。
- 后续候选请保留本次固定链接和分母，另记新提交与新结果。
