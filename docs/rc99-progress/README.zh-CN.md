# RC99 · 2026 年 12 月 28 日

[固定源码候选](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/fb49803ccaa398c8973b14f4b6255e36bac439d2) · [累计复核与命令](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/fb49803ccaa398c8973b14f4b6255e36bac439d2/docs/validation/rc99-cumulative-2026-12-28.zh-CN.md) · [本轮实测回执](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/fb49803ccaa398c8973b14f4b6255e36bac439d2/docs/validation/rc99-cumulative-2026-12-28.json) · [上一页 RC94](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/63a7fe2f124cafd864ff998b6cb07cf9c9c59ef5/docs/rc94-progress/README.zh-CN.md)

**当前可用的是源码和两条独立只读命令。** 原生程序延续 RC94。未发布或安装 Windows 版本，现有下载与快捷方式不能证明已经更新。源码分支 `cloud/gsw-rc99-20261228`，提交 `fb49803ccaa398c8973b14f4b6255e36bac439d2`，树 `85b6fe8735cfa64cbcd00b0ab40c82f2b5c157b6`。

## 核对照片与预测图

在源码根目录使用已有 Python、Pillow 和 NumPy。先阅读 [RC95 原件映射](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/fb49803ccaa398c8973b14f4b6255e36bac439d2/docs/validation/rc95-camera-validity-mask-preflight-2026-12-28.zh-CN.md) 和 [RC97 对照步骤](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/fb49803ccaa398c8973b14f4b6255e36bac439d2/docs/validation/rc97-masked-evidence-scoring-2026-12-28.zh-CN.md)。逐条运行，每步保留单独回执。

1. 用 `python -B -m scripts.check_colmap_validity_masks --root INPUT --mapping INPUT/mapping.json` 核对固定相机、参考图及逐视图的 0/255 掩膜。保留首次回执中的 `version`。
2. 用 `python -B -m scripts.check_masked_image_evidence --root INPUT --mapping INPUT/mapping.json --expected-version SAVED_VERSION --split test --method A --method B` 固定整个测试组。把 `SAVED_VERSION` 换成第一步原值。用所得的 `plan_sha256` 填写[预测清单](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/fb49803ccaa398c8973b14f4b6255e36bac439d2/docs/validation/rc97-masked-evidence-scoring-2026-12-28.json)，在这条命令末尾加 `--predictions PRED/predictions.json` 再运行。

退出 3 是 `hold`，退出 2 是拒绝。测量时分别读 `whole` 和 `masked`，检查 `common` 的共同可测数、计划数和缺测原因。黑色可以有效。缺少完整有效的 11×11 窗口时掩膜指标保持未知。普通训练不会使用这些掩膜，不能据此认定独立盲测、真实精度或方法排名。

## 已验与未验

- 本轮 Linux CPU 合成实跑 10/10 掩膜预检、13/13 固定视图、28/28 原图像测量。两份 COLMAP 旧计划和其余 18 份旧计划及 18 份新搬移副本核对通过，3 组不匹配继续拒绝。没有启动训练。
- [RC96 正式 Linux 构建](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/fb49803ccaa398c8973b14f4b6255e36bac439d2/docs/validation/rc96-rc94-build-and-cli-2026-12-28.zh-CN.md)基于 RC94。主程序链接成功，当时选测 CTest 20/20，未选 170，QtTest 另有 7 行跳过。本轮核对同一原生子树 `9ed17db1a4f10236122407cbef4b2d24047bb999` 和原二进制摘要后，实际复跑缓存重建、裁剪、混合 E57 站点及两文本图层加三站的工程搬移。未重链或重跑整批 CTest。未纳入 RC98 界面工作。
- [普通 PLY 重建](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/fb49803ccaa398c8973b14f4b6255e36bac439d2/docs/PLY_CACHE_REFRESH.md)不能证明历史来源。等长、同路径、同修改时间替换仍可能看到旧点。旧工程须保留旧原件，另给新版命名。RC88/89 工作 PLY 全文件摘要实验仍独立，保留原实验包，避免回存丢字段。PTX 性能实验、控制点重准备和 Full Mip 新尺度重绑均未合入。

## 两台 Windows 电脑分别待验收

1. 逐台备份旧程序、配置、工程和原件，确认能回滚。核对上述提交与树，在隔离位置构建，记录工具链、配置、构建结果及 EXE SHA-256。未获授权时不要覆盖安装或修改快捷方式。
2. 先用可丢弃的合成副本。确认缓存取消、重试和裁剪拒绝覆盖，混合 E57 工程保存、搬移、重开后逐站核对。另在源码目录运行两条 Python 命令，核对中日文与空格路径、缺图和 `hold`。
3. 只有获准部署后，才从日常快捷方式启动，逐台核对快捷方式目标、活动版本、实际进程 EXE 路径和摘要。启动器与应用分开记录。任何未执行的 GUI、GPU、安装、真实资料或训练检查保持未验证。
