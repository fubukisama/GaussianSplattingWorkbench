# RC28 产品与验证交接

**推荐后续验收使用 [RC28 原版](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/aba4ad1540495ed7a01639a99a4bb69d1b725729)。** 产品提交 `aba4ad1540495ed7a01639a99a4bb69d1b725729`，树 `f8c3c37128699f84707cd5cddea4a23d908e151e`。这是一份源码候选。Windows 双机、物理 GPU、实际工程和安装均未验收，本页不授权更新。

本轮核对时点为 2026-12-26 11:13:35 UTC。保留[此前 RC26 索引](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/3bdb59c810a28acfff22ad7f89c269785d514c1a/docs/rc26-final-progress/README.zh-CN.md)。本次只复核公开源码、已有 Linux 合成证据和提交关系，未重跑桌面程序。

## 使用前须知

- **先保存，再切换历史。** 临时替换的 PLY 若要留存，应在该层仍可见时把工程另存一份。RC27 新快照使用 Qt 计算工作 PLY 的 SHA-256，旧记录若无摘要仍需提示身份未知。RC28 针对工程中已有的 `unavailable-history/` 占位路径拒绝恢复未收录模型，保留当前编辑。摘要不能找回丢失的文件，保护范围不限于新摘要记录，也不保证所有外部依赖都存在。
- **保留源 GLB。** [RC27 搬移及恢复对照](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/3662943564171123f6fe8b78e8f8e545d05728f5/docs/validation/rc27-glb-provenance-2026-12-26.zh-CN.md) 中三份工程包保留工作 PLY 和 `sceneCollection.objects[].glbImport` 来源记录，均未收录原始 GLB。需要原始文件时请使用独立备份。
- **双击设定导航支点。** 约 100 m 处 m 和 cm 合成对照的 **48.817698 mm** 轴向差仍未修复。RC28 增加说明和默认关闭的诊断，没有更改测量、投影或拾取算法。精度研究仍需独立参考和明确单位。

## 选择对应的证据

1. [RC26 干净复建](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/4c7b5e4f6519a46681ad8b2492732fc0ace5f77a/docs/validation/rc26-linux-build-2026-12-26.md) 在早期依赖预检之后，从空构建目录成功编译链接原版。RC27 合并 LAS 取消与错误框修复、默认 Qt 摘要。RC28 的两个直接父提交分别来自导航提示和旧历史保护，均基于 RC27。OpenSSL 性能候选保持独立。
2. [RC28 桌面记录](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/aba4ad1540495ed7a01639a99a4bb69d1b725729/docs/validation/rc28-2026-12-26.zh-CN.md) 覆盖旧包拒绝、正常恢复另存、导航提示、LAS 取消和错误后重试。工程包 QtTest 27 项、恢复存储 8 项通过，包含初始化与清理。[后续回归](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/2f50a919f90c437021a94e64fd96d4ab4a892e6a/docs/validation/rc28-regression/README.zh-CN.md) 覆盖分页 LAS、E57、文本导入和扫描窗口。**原版照片检查 8/12，退出码 2**，失败阶段为 `3dgs-whole`、`2dgs-whole`、`3dgs-depth`、`2dgs-depth`。
3. [独立测试组合](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/6a15ab7aca11ae83ab4b9a59acf1ed1b2387ca79/docs/validation/rc28-test-harness-2026-12-26.zh-CN.md) 单父为 RC28，复用 CTest 注册、照片菜单驱动和合成样本调整、文本测试目录生命周期修订。**测试组合照片 12/12**，仅适用于该测试程序。Linux Xvfb、XCB、Mesa llvmpipe 下，实际通过 5 项测试（照片审查、质量比较、常驻文本、分页文本、覆盖层光栅）和 2 项前置检查。主项目注册 192 项，未全跑。缺显示环境的对照中，前置检查失败，关联测试未执行。不能把测试驱动改进计为产品照片精度提升。
4. [锁诊断](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/eb83efd3bf37beae351f5496167ec4af6a06ed65/docs/validation/rc28-text-lock/README.zh-CN.md) 将合成文本测试退出警告定位到临时目录清理时序。普通双窗口对照中，另一窗口的过期保存会收到提示。应另存保留两份修改，勿手工删锁。测试组合未修改产品锁逻辑。

## 公开提交与来源

表中“已纳入”指该提交是 RC28 的祖先。“独立”也包括以 RC28 为父的后续报告和测试程序。测试组合复用部分文件或补丁，与把其来源提交合并进产品有区别。点击名称看证据，点击短码看完整提交。[结构化索引](index.json) 保存完整 SHA、树、父提交和以各条目为起点、RC28 为终点的 GitHub 比较。

| 资料 | 固定提交 | 相对 RC28 | Git 树 |
| --- | --- | --- | --- |
| [RC26 原版](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a31f9bbcc05b48abb639d8768d6861ca0ab2be2f/CHANGELOG.zh-CN.md) | [`a31f9bbc`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/a31f9bbcc05b48abb639d8768d6861ca0ab2be2f) | 已纳入 | `f174a35d047768472ec3904de62644315e132967` |
| [RC26 干净复建记录](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/4c7b5e4f6519a46681ad8b2492732fc0ace5f77a/docs/validation/rc26-linux-build-2026-12-26.md) | [`4c7b5e4f`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/4c7b5e4f6519a46681ad8b2492732fc0ace5f77a) | 独立 | `d22d9b9b08271272202ec2fb2c8e67a78ccdddbf` |
| [工作 PLY 默认 Qt 摘要](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/6d1e54279b0c3bdeb61754226042bb037dba4dbb/docs/SNAPSHOT_INTEGRITY_CANDIDATE.zh-CN.md) | [`6d1e5427`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/6d1e54279b0c3bdeb61754226042bb037dba4dbb) | 已纳入 | `d23978e06d7de658f103d598c2cf1f31a72d2f3e` |
| [可选 OpenSSL 对照](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/e7e1286b2075475873a002c9a881c056ed9cc518/docs/SNAPSHOT_INTEGRITY_PERFORMANCE.zh-CN.md) | [`e7e1286b`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/e7e1286b2075475873a002c9a881c056ed9cc518) | 独立 | `d45db9e4ee506f2a35f64ce4f0bf5fd3c185ac28` |
| [LAS 取消与错误框](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/28e55021c75bf158ad65e46d93b8da12103e02cf/docs/validation/las-import-dialogs-2026-12-26.zh-CN.md) | [`28e55021`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/28e55021c75bf158ad65e46d93b8da12103e02cf) | 已纳入 | `81c430f37e4b229d395cc9e86c185e03f31c904c` |
| [Linux CTest 平台实验](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/2bd42730e45be20c08350cc6629c25930b2eea87/native/tests/LinuxQtTestPlatform.md) | [`2bd42730`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/2bd42730e45be20c08350cc6629c25930b2eea87) | 独立 | `f2d181800e973f5310e05fb2ebcebf7c4e6019b1` |
| [RC27 累计产品](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/dae3f3ac744b7d22940b91f5935792f8e60d736d/docs/validation/rc27-2026-12-26.zh-CN.md) | [`dae3f3ac`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/dae3f3ac744b7d22940b91f5935792f8e60d736d) | 已纳入 | `98f2fe28b8e8e313884fda5feb95fe546180f02f` |
| [导航提示和可选诊断](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/ebc6a53e8b879afbd5f424d092e344c7698827f4/docs/validation/navigation-pick-2026-12-26.zh-CN.md) | [`ebc6a53e`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/ebc6a53e8b879afbd5f424d092e344c7698827f4) | 已纳入 | `23cbd5a178b68e36c17497a1558ba38f49a9b64e` |
| [RC27 GLB 来源验证](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/3662943564171123f6fe8b78e8f8e545d05728f5/docs/validation/rc27-glb-provenance-2026-12-26.zh-CN.md) | [`36629435`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/3662943564171123f6fe8b78e8f8e545d05728f5) | 独立 | `eb44350e2bae84deb0a34905b540475c8a7d8535` |
| [旧历史未收录保护](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8a4d415f5de7d2e70a2e85d36e769b79d07f61fe/docs/validation/rc27-temporary-history-2026-12-26.zh-CN.md) | [`8a4d415f`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/8a4d415f5de7d2e70a2e85d36e769b79d07f61fe) | 已纳入 | `1e095acfb58e6b411ee8a50b51088c4221092950` |
| [RC28 推荐产品](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/aba4ad1540495ed7a01639a99a4bb69d1b725729/docs/validation/rc28-2026-12-26.zh-CN.md) | [`aba4ad15`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/aba4ad1540495ed7a01639a99a4bb69d1b725729) | 推荐产品 | `f8c3c37128699f84707cd5cddea4a23d908e151e` |
| [RC28 原版回归记录](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/2f50a919f90c437021a94e64fd96d4ab4a892e6a/docs/validation/rc28-regression/README.zh-CN.md) | [`2f50a919`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/2f50a919f90c437021a94e64fd96d4ab4a892e6a) | 独立 | `ff83e9eb2028b4a96d481e05ff99c0cb7e4c6ac4` |
| [文本锁警告诊断](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/eb83efd3bf37beae351f5496167ec4af6a06ed65/docs/validation/rc28-text-lock/README.zh-CN.md) | [`eb83efd3`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/eb83efd3bf37beae351f5496167ec4af6a06ed65) | 独立 | `c8d81148a62f1bcd187e57329bf89c5e21579dcb` |
| [RC28 独立测试组合](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/6a15ab7aca11ae83ab4b9a59acf1ed1b2387ca79/docs/validation/rc28-test-harness-2026-12-26.zh-CN.md) | [`6a15ab7a`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/6a15ab7aca11ae83ab4b9a59acf1ed1b2387ca79) | 独立 | `54daf25aa42428a2061b1b6161236bbd0a7bb6f3` |
| [RC26 双机计划](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/cdf3aefe0e500e174692b5c2eccfb52739633c70/docs/WINDOWS_ACCEPTANCE.zh-CN.md) | [`cdf3aefe`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/cdf3aefe0e500e174692b5c2eccfb52739633c70) | 独立 | `7a1f786106042f893e608432e40f2ca179aa418f` |

## Windows 双机新增清单 · 全部待测

沿用[原 RC26 计划](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/cdf3aefe0e500e174692b5c2eccfb52739633c70/docs/WINDOWS_ACCEPTANCE.zh-CN.md)的独立工程、两机分开、三语、显示缩放、原件摘要和取消保护。原校验器没有绑定 RC28。请另建 RC28 记录，不套用旧版通过状态。每台分别记录产品提交和树、程序 SHA-256、系统、Qt、GPU、驱动、实际渲染器、语言、合成输入摘要、操作录像或日志及退出码。原版、测试组合分别存放和记录。每项明确标为待测、跳过及原因、通过或失败。

| 入口与独立样例 | 通过条件 |
| --- | --- |
| 文件 → 版本历史。备好双层工程、新摘要快照、同名同长但内容不同的工作 PLY 副本、旧无摘要可用快照 | 新摘要与原件匹配时可恢复，错误副本被拒绝且未保存编辑不变。旧无摘要显示未知，不冒充已核验。 |
| 按[旧包案例](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8a4d415f5de7d2e70a2e85d36e769b79d07f61fe/docs/validation/rc27-temporary-history-2026-12-26.zh-CN.md)在独立副本中选择带未打包标记的历史，保留第三个未保存层。再选可用双层历史，Ctrl+Shift+S 另存并重开 | 前者选中即提示、恢复时拒绝，保留三层、活动 ID 和修改状态。后者重开后两层顺序、来源及工作 PLY 摘要匹配，原包未变。 |
| 文件 → 导入模型和拖放。常驻与分页分别试有效 LAS、LAZ、取消及截断副本，再导入有效文件并按真实 Ctrl+E | 取消和错误不留下部分层或重弹进度框，错误可一次确认关闭。重试成功，导出窗口可打开，检查原坐标导出及输入摘要。 |
| 导入合成 GLB，另存、移包、重开、恢复，再检查工作层及来源记录 | 与独立原始 GLB 摘要和对应工作 PLY 一致，单独保存原件，不能以工作层存在代替原件验证。 |
| 按 V，Ctrl+Shift+L 锁定编辑，查看观察轨迹球说明，双击表面和空白。独立测试进程可设 `GSW_NAVIGATION_PICK_DIAGNOSTICS=1` | 默认无诊断，启用后能区分命中与未命中，三语提示清楚。复记 m/cm 差异，保留未解决风险，不能以 Linux 值作合格阈值。 |
| 两个窗口打开同一合成工程，分别修改后依次保存。常驻、分页文本分别取消、报错、重开、正常退出 | 过期写入须提示并能另存，首份保存不被静默覆盖。记录锁警告与遗留文件，区分产品操作和测试目录清理。 |
| 分开运行原版和测试程序的 `native_reconstruction_review`，逐项记录 3DGS、2DGS 菜单实际触发和深度叠加 | 以原版 12 个阶段逐项通过为产品照片检查目标。失败、缺条件和未运行均单列。测试版结果不得填入原版，也不得把 Linux XCB 注册数当作 Windows 实测。 |

## 离线核对索引

在仓库根目录保留相邻的 RC26 最终索引和本目录，使用现有 Python 3.10 或更新版本。

```sh
python3 -IBS docs/rc28-progress/check_index.py
python3 -IBS docs/rc28-progress/test_index.py -v
```

校验器检查 15 条记录的身份与祖先关系，Windows 计划沿用已固定的 RC26 分叉记录。它不联网、不运行产品，也不证明真实验收通过。

- [RC28 Windows 双机回执核对工具](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/3c6a9a8793e412da0b01abb166c23485063155e5/docs/RC28_RECEIPT.zh-CN.md) 只读指定回执，产品和测试版分别核对，缺测保留未知。尚未在 Windows 验收，不授权安装。

## RC28 之后的独立记录与离线补丁

推荐产品仍为 [RC28 原版](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/aba4ad1540495ed7a01639a99a4bb69d1b725729)。以下两项各自直接基于 RC28，均未合入该产品。

- [历史状态提示候选 e1a31478](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/e1a31478222f0d39a6a44b535f06f96628ba2188/docs/validation/rc28-history-status-2026-12-26.zh-CN.md) 在选中符合条件的快照时提醒工作 PLY 缺失或不可用。仅检查文件元数据，实际恢复仍需核对原件及摘要。此项为独立可选源码。
- [几何报告回归记录 2e57d9ce](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/2e57d9cee0016ff0f9914ae387b173940dbc045c/docs/validation/rc28-report-provenance-2026-12-26.zh-CN.md) 只增加证据文档，未改产品。另存和历史恢复不会自动收录工程外的报告。请独立保管请求、两侧输入、`report.json` 和 `distances.npz`。单位或变换改变时需要重新评价。

[RC26 到 RC28 的源码差异](https://github.com/fubukisama/GaussianSplattingWorkbench/compare/a31f9bbcc05b48abb639d8768d6861ca0ab2be2f...aba4ad1540495ed7a01639a99a4bb69d1b725729) 涉及 24 个路径。离线补丁仅适用于精确 RC26 提交 `a31f9bbcc05b48abb639d8768d6861ca0ab2be2f`、树 `f174a35d047768472ec3904de62644315e132967` 和 RC28 提交 `aba4ad1540495ed7a01639a99a4bb69d1b725729`、树 `f8c3c37128699f84707cd5cddea4a23d908e151e`。两套独立 Git 临时索引已分别完成正反向往返，所有树都与目标一致。

| 文件 | SHA-256 |
| --- | --- |
| `RC26-to-RC28.patch` | `e560eca43b0e37b1e6d2f5ac96fa0ff7472180b5eddddc58fd0a8c120155fa10` |
| `RC28-to-RC26.patch` | `35105b3ab669c92378760d948a9863847b1cc89c141244c4340084f12abd6aeb` |

请先在实际设备核对 HEAD、索引树和工作区状态，仅在新建的干净工作树或备份后的精确基线上使用。补丁只改变源码树，不生成合并历史，不包含独立 OpenSSL 候选或测试组合，不代表已经构建、安装或通过 Windows 验收。
