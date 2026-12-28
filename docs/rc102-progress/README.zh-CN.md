# RC102 · 2026-12-28 源码与验收进度

[首选源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/127964c774da5c9cc32c5868cc17e24d1e3450bd) · [本轮回归](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/127964c774da5c9cc32c5868cc17e24d1e3450bd/docs/validation/rc102-cumulative-2026-12-28.zh-CN.md) · [逐项记录与摘要](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/127964c774da5c9cc32c5868cc17e24d1e3450bd/docs/validation/rc102-cumulative-2026-12-28.json) · [上一页 RC99](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/a984f8b12c9a23f369f2c607a9c319b5364684a2/docs/rc99-progress/README.zh-CN.md)

- 提交 `127964c774da5c9cc32c5868cc17e24d1e3450bd`
- 树 `6347f3afafbbe7b7b4d1e371f3fd5db50d9d50e4`
- 当前仅有源码候选。没有发布、安装或更新快捷方式。

## 掩膜较窄时如何读结果

沿用[预检和固定视图操作](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/127964c774da5c9cc32c5868cc17e24d1e3450bd/docs/validation/rc99-cumulative-2026-12-28.zh-CN.md)，保留版本、分组、方法顺序和逐图预测清单。需要逐项读数时，在源码根目录使用[可选诊断命令](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/127964c774da5c9cc32c5868cc17e24d1e3450bd/docs/validation/rc100-masked-metric-availability-2026-12-28.zh-CN.md)，把占位参数换成预先保存的值。

```sh
python -B -m scripts.check_masked_metric_availability --root INPUT --mapping INPUT/mapping.json --expected-version SAVED_VERSION --split test --method A --method B --predictions PRED/predictions.json
```

查看 `common.masked` 中每一项的计划数和可测数。单点或窄条仍可给出 MSE、PSNR，缺完整 11×11 有效窗时 SSIM 未知。缺图保留计划分母。退出 3 为 `hold`，退出 2 为拒绝。原命令与回执保持原样。普通训练不会使用这些掩膜，诊断不认证独立性或精度。

## 实际证据

| 轮次 | 已完成 | 保留的限制 |
|---|---|---|
| RC102 Linux CPU | 合成 59/59，含新增 8、原测量 28、预检 10、固定视图 13。两份旧 COLMAP 计划及另外 18 份原计划与迁移副本均已核对。三组错配仍拒绝 | 无训练。旧锁定计划不可重绑 |
| [RC96 构建 RC94](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/127964c774da5c9cc32c5868cc17e24d1e3450bd/docs/validation/rc96-rc94-build-and-cli-2026-12-28.zh-CN.md) | 实际链接 Linux 主程序，CTest 选测 20/20。本轮核对原生子树和二进制摘要 | 170 项未选，QtTest 另有 7 行跳过。此次未重链或重跑 |
| [RC98 离屏记录](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/127964c774da5c9cc32c5868cc17e24d1e3450bd/docs/validation/rc98-rc94-ui-smoke-2026-12-28.zh-CN.md) | 三语启动 3/3，独立导出对话框 6/6，复制限于进程内 | **主程序多模型 0/1**，等待模型就绪失败，未触发导出。OpenGL 上下文和 Xvfb 不可用 |

## 两台 Windows 电脑各自待验

1. 分别备份程序、配置、工程及原件，确认能回滚。核对上述提交和树，隔离构建，记录工具链、配置和 EXE 摘要。未获授权时不安装或覆盖。
2. 用可丢弃副本确认三维视口与多模型加载完成，实际按 Ctrl+E，核对保存版本、图层标识、跨应用粘贴与导出结果。再测取消和重试，核对原件不变。三语启动或独立控件通过不能替代这一步。
3. 仅获准部署后，从日常快捷方式启动，核对目标、实际进程路径与 EXE SHA-256。GUI、硬件 GPU、真实训练和实际数据验收分开记录。未做的项保留未验证。

RC101 LAS、RC88/89 摘要实验、PTX 性能实验、控制点重准备和 Full Mip 质量重绑均未纳入。保留旧原件及版本，禁止将旧锁定结果改绑至新来源。
