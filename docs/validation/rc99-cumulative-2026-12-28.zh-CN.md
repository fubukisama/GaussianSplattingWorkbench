# RC99 · 固定视图掩膜诊断与 RC94 原生程序兼容复核

[本轮回执与测试名称](rc99-cumulative-2026-12-28.json) · [RC95 输入映射](rc95-camera-validity-mask-preflight-2026-12-28.zh-CN.md) · [RC97 预测清单与算例](rc97-masked-evidence-scoring-2026-12-28.zh-CN.md) · [RC96 构建记录](rc96-rc94-build-and-cli-2026-12-28.zh-CN.md) · [原生缓存说明](../PLY_CACHE_REFRESH.md)

**用途**　用明确给出的参考、预测和有效像素掩膜核对图像差异。两条命令在源码根目录运行，输出 UTF-8 JSON。没有新增桌面按钮或更改安装清单。普通导入和训练仍不会使用相邻掩膜。即使全部可以测量，独立评测和训练准入仍为 `hold`。

## 从原件到逐视图结果

使用已有 Python、Pillow 和 NumPy。按 RC95 格式准备固定针孔 COLMAP 文本或二进制原件、每个视图的原始路径、分组、SHA-256 及单通道 0/255 PNG 映射。保留首次回执。把后续命令中的 `SAVED_VERSION` 换成其中的 `version`，每次调用后单独检查退出码。

```sh
python -B -m scripts.check_colmap_validity_masks --root INPUT --mapping INPUT/mapping.json
python -B -m scripts.check_masked_image_evidence --root INPUT --mapping INPUT/mapping.json --expected-version SAVED_VERSION --split test --method A --method B
python -B -m scripts.check_masked_image_evidence --root INPUT --mapping INPUT/mapping.json --expected-version SAVED_VERSION --split test --method A --method B --predictions PRED/predictions.json
```

第二步固定整个 `test` 或 `val` 组和方法标识。第三步按[示例中的 synthetic_predictions](rc97-masked-evidence-scoring-2026-12-28.json)结构，逐项核对第二步的 `plan_sha256`、视图 ID、分组与参考、掩膜摘要，填入明确的相对预测路径和原文件摘要。请用自己的原件生成摘要，另存每一步输出，保留原件与清单。

- 退出 3 表示保留诊断和暂缓结论。退出 2 表示整次拒绝。其余异常或不完整输出均未核验。缺预测时逐行查看 `reason` 与 `common.views[].missing`。两方法各缺不同一张时，即使各有 1/2 可测，共同仍为 0/2，不会自动缩小计划。
- `whole` 与 `masked` 各自记录像素、通道和完整 11×11 SSIM 窗口数。无完整有效窗时，原评价器不返回该行掩膜指标，整图可单独保留。零有效像素在 RC95 拒绝。黑色不决定有效性。独立性、镜头和裁剪的实际来源未认证，不计算 LPIPS 或排名。
- 这些命令不修改批次、不补签历史，也不会阻止其他入口启动训练。来源、分组或计划不符时应核对保留的原件，无法确认时保持暂缓。

## 本轮 Linux CPU 复核

以 [RC94](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/cef743e28c0ca408654946ca0a9c42d3ec1fafd6) 为第一父，保留 [RC97](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/d71493cffa1e06b4f869973acad56d858dbc7832) 和 [RC96](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/cd12c6999077617c285fa74663460c3959662b8b) 两条来源。RC97 直接继承 RC95，RC96 直接继承 RC94。三语日志保留两路记录。两条命令、两份测试与七份说明、验证脚本和回执均原样引入。

- RC94、RC96 和本候选的 `native` 子树都是 `9ed17db1a4f10236122407cbef4b2d24047bb999`。按 Git 对象核对本轮使用的 1,072 份文件，其中完整原生子树 1,047 份。训练相关子树、默认测量和已有脚本逐字节保留。
- Linux CPU，Python 3.12.16、Pillow 13.0.0、NumPy 2.3.5。下列模块分别 **10/10、13/13、28/28**，失败、错误和跳过均为 0。覆盖显式掩膜、正反例、分组冲突、托管副本与搬移，未启动训练。

```sh
python -B -m unittest -v scripts.test_check_colmap_validity_masks
python -B -m unittest -v scripts.test_check_masked_image_evidence
python -B -m unittest -v native.worker.test_image_quality_measurement
```

两方法、两张测试图共四对，整图与有效区共同可评价均为 2/2。第一张整图 MSE 都为 1/192，有效区分别为 0 和 1/180，完整窗口数由 12 变为 10。重跑输出 SHA-256 与 RC97 相同，为 `2b21aca765a90177ca03fe75f576e1dc25f962997815fc3bb2fb0c2d8f31ecdc`。普通无掩膜报告包含绝对路径。在原 RC97 输入路径逐字节复现已有 2,118 字节。在本轮新路径，RC95 既有函数与当前普通 CLI 同路径对照均为 2,114 字节。未公开本地路径。

另对照[历史批次](rc94-cumulative-2026-12-28.zh-CN.md)。18 份旧合成计划及 18 份新迁移副本经严格加载，每份 27 个文件和 18 项来源指纹保持，每份 4 项任务均待执行，迁移后逐份 `inspect` 为 `ready`。旧指纹冲突、控制点冲突和照片不符三组仍拒绝。另重开两份 RC95 文本及二进制搬移计划，各 29 个文件不变，原回执一致。未改变锁定检查点。

## 复用原生二进制的结果

**本轮没有重编或重链。** RC96 用 RC94 源码正式链接 Linux 主程序，原记录为 190 项 CTest 中选测 20 项、20 项通过，另 170 项未选。原 QtTest 行级记录中 7 行跳过。该批测试不计入本轮，不能覆盖新命令。本轮复核了主程序 SHA-256 `4d5c99de81698455f9a263b1f224f1e8153e63a982d07451216556e6ab194284`，使用独立临时目录和原有驱动执行以下检查。

| 本轮入口 | 合成结果 |
|---|---|
| 主程序 `--rebuild-point-cache` | ASCII 和小端二进制均依次退出 0、3、1、0。改色与强度码后新载荷正确，取消、短读失败后原索引及旧载荷保持。首个包装调用把已存在的临时缓存目录作新目录，脚本在启动程序前退出 1。保留原目录，改用全新路径后两组与 RC96 记录一致。 |
| 主程序 `--crop-point-cloud` | 6 行保留 4 行，两块各 2 行。退出 0、2、0，已有目标拒绝覆盖，换名重试文件摘要与 RC96 一致。 |
| RC96 的 `gsw_native_tests mixedE57StationRoundTrip` | 1 项通过，初始化和清理单列。 |
| [混合工程驱动](rc91-cumulative-2026-12-28.py)与 RC94 无窗口探针 | 两个文本图层、三个合成 E57 站。缺件、错站、取消均未发布，复位后成功。错版本拒绝 2/2。原包、新包、移动副本各导出 8 行，CSV 字节和各站摘要与 RC94 一致。 |

程序和探针运行前后摘要保持。没有合并 RC98 图形界面工作。普通同路径、等长、同修改时间替换仍可能命中旧缓存。旧工程须保留原件，工作 PLY 的同站同布局等点数检查不证明全部字节。RC88/89 摘要试验、PTX 性能试验、控制点重准备和 Full Mip 新尺度重绑仍独立。未验证 Windows 快捷方式、GUI、硬件 GPU、真实扫描、训练或实际精度，未安装或发布。
