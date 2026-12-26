# RC28 组合测试补充验收 · 2026-12-26

直接复用[测试组合](rc28-test-harness-2026-12-26.zh-CN.md) `6a15ab7aca11ae83ab4b9a59acf1ed1b2387ca79`。原构建的 CTest 记录仅含上次五项及两个探针，本轮另选五项，用同一原生程序的内置合成场景入口串行执行。未重编，未改源码、测试条件或注册超时。

| 原注册测试 | 结果 | 本次检查范围 |
| --- | --- | --- |
| #72 native_generation_history | PASS 7.27 s | 生成记录、各记录独立参数、切换语言、保存重开 |
| #93 native_multi_scene_import | PASS 5.69 s | 多图层选择、锁、导航、变换撤销重做、编辑历史与重开 |
| #94 native_multi_model_export_zh_CN | PASS 4.86 s | 选中或可见图层的批量导出、GLB 放置、纹理、坐标及源文件 |
| #107 native_project_tree_selection | PASS 1.72 s | 卸载后单选、空白处取消选择、Ctrl+A 仅选模型 |
| #108 native_scene_visibility_zh_CN_light | PASS 24.77 s | 点云、网格、3DGS、2DGS 可见性与拾取隔离，批量隐藏和恢复、三语标签、保存重开 |

CTest 实际用时 44.31 秒，退出 0。JUnit 记录五项均为 run，失败 0，跳过或未运行 0。其余 187 项不在本轮范围。生成和编辑历史与工程快照恢复是不同入口。本轮未验证快照恢复、独立几何报告、可移植工程套件、Windows、硬件 GPU 或真实用户数据。

## 环境与复验

采用上述组合记录中的 Debian、Qt 6.8.2、XCB 软件渲染配置及隔离目录。为避免重复上轮探针，本次仅对该次 CTest 命令用 `-FS` 排除自动添加的前置测试。同一 Xvfb 内先检查 GLX，确认 Mesa 25.0.7、llvmpipe、OpenGL 4.5 Core，再执行五项。此检查没有重新运行 Qt 上下文探针。

```bash
# 沿用组合记录的环境变量与已有构建目录，在同一 Xvfb 1920×1080×24 会话内执行
glxinfo -B
ctest --test-dir "$OUT/build" -V --no-tests=error -j1 \
  -R '^(native_generation_history|native_multi_scene_import|native_multi_model_export_zh_CN|native_project_tree_selection|native_scene_visibility_zh_CN_light)$' \
  -FS '^native_linux_qt_software_prerequisite$' --output-junit "$OUT/targeted.xml"
```

运行前后 SHA-256 一致。组合程序 `32021d75542d56d61466512d430a1a422c736cabce3d4867aff01b73078c8758`，单独保存的 RC28 原程序 `451986540e95c352c5cbe14cab99eb6c5dbb217a746e744e6d0543e21f4dac8a`，本次构建目录的 CTestTestfile.cmake `f89f48f991f0684480e1664fe8fa30b9412d2ed87a3900eb5a19793628d1b4f1`。仅执行组合程序。本记录没有合入后续历史提示候选。
