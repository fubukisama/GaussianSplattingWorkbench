# RC165 · 稀疏 PLY 的工程删点与显式分页

[固定产品源 RC162](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/6f5a7275f20da54e329a3ad7a81f5d38b7408031) · [运行记录与摘要](./rc165-sparse-preview-workspace-paging.json) · [Qt 回归](../../native/tests/WorkspaceDocumentTests.cpp) · [命令行复核](./rc165-sparse-workspace-cli.py)

**验收结果**　Linux CPU 新增工程用例 2/2、已有高斯对照 2/2、主程序命令 10/10 符合预期，其中包含预期拒绝。没有发现需要修改产品的偏差。此次只增加测试和证据。Qt 初始化、清理以及为统一浮点零符号而重复的命令不计入分母。

| 检查 | 实测与边界 |
|---|---|
| 常驻加载与源行选择 | ASCII、二进制小端各 12 行，按 0 起算。测试上限 4 命中的 0、3、6、9 全部缺坐标，回退取 1、4、8、10。CPU 矩形选择使用完整源位置，选中 2 和 8，其中 2 未入预览。1 与 4 坐标相同，属性不同。 |
| 两层单文件工程 | 用 `WorkspaceDocument` 保存 12 位删点记录，复制到另一目录并以含日文和空格的文件名重开，核对源 SHA-256、图层 ID 和原件。恢复、撤销、重做后可选的有限行分别为 4、6、4。另一图层 12 行未删。等长替代件只改一个传感器字节，绑定校验拒绝，场景和修改标志保持。取消另存无新工程，原文件未变，同目标重试重开成功。 |
| 诊断分页 | 仅在测试进程内临时启用 `GSW_FORCE_POINT_PAGING=1`。同一完整文件的叶页记录在未删、恢复工程删点、仅删 11 三种情况下分别为 6、4、5。按合成颜色标记逐点核对位置、颜色和强度显示码。分页记录不带源行号，不依赖页顺序，不要求两种预览显示相同子集。错误长度掩码与全无效源被拒。刷新中断保留原索引和载荷，重试成功。普通缓存命中不能证明全文件摘要。 |
| 完整记录与裁剪 | `writeFiltered` 拒绝回写源，导出到新文件时逐字节保留 10 条未删记录，含 6 条非有限位置及自定义标量。单独的空间裁剪命令要求有限坐标，稀疏源退出 2 且未发布目录。换全有限对照重用目标，完整 12 行与输入逐字节相同，碰撞拒绝且目标未变，换名成功。 |
| 主程序与高斯边界 | 显式重建缓存对同一稀疏二进制源报告 6 点，预取消退出 3。独立刷新拒绝 2DGS、3DGS。常规上限下加载这两类模型时诊断开关不会替换高斯属性。已有独立计数上限仍适用。 |

## 复跑 / Reproduce / 再実行

使用已配好项目依赖并开启 `BUILD_TESTING` 的 Linux 构建目录。测试仅使用各自新建的临时工程。下例用于已有构建目录，实际验收单独构建 Qt 测试目标，并重新编译 RC162 加载器，以 RC156 已核对的 144 个未改对象和原链接参数另行链接主程序。未全量重编主程序。

```sh
cmake --build "$BUILD" --target gsw_native_tests GaussianSceneWorkbench
"$BUILD/gsw_native_tests" sparsePreviewWorkspacePaging diagnosticPagingDoesNotReplaceGaussianOrSurfelAttributes
python3 -I -B docs/validation/rc165-sparse-workspace-cli.py "$BUILD/Gaussian Scene Workbench"
```

实际命令走 `--rebuild-point-cache` 与 `--crop-point-cloud` 两个无窗口入口。工程、编辑和矩形选择走 Qt 核心 API，未操作桌面控件、视口拾取或 GPU。未验 Windows、真实扫描、安装、训练或帧率。

**English**　The portable project preserved original-row edits across relocation. The paged leaf set matched the retained finite rows. The record filter kept all undeleted bytes, while spatial crop rejected non-finite XYZ. These synthetic CPU checks do not establish visible selection, rendering or GPU behavior.

**日本語**　移動後に単一ファイルのプロジェクトを開き直し、元の行に対する削除と取り消しを確認した。ページの並びから元の行番号は推定していない。行単位の出力は未削除レコードを保持した。空間切り出しは非有限座標を拒否した。Linux CPU の合成試験であり、実画面、Windows、GPU は未検証。
