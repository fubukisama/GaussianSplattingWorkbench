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

## 补验工程快照、坐标报告与可移植工程

在前一轮五项之外，补跑同一组合目录未执行过的三项 CTest。证据基线 `86351e50` 仅比 `6a15ab7a` 多本文，二者 native 目录树均为 `5d4f098cfabc57a6f1829176b49a7aee2c7b5fb5`。既有注册指向三个尚未构建的测试程序。在原配置中仅构建这三个目标及必要依赖，未重编桌面应用。PortableProject.cpp 第 806 行产生一条 Qt 日期接口弃用警告。

| 注册名 | CTest | QtTest 通过数 | 合成数据核验 |
| --- | --- | ---: | --- |
| #158 scale_constraint_coordinate_report | PASS 0.02 s | 5 | 坐标 CSV 保留约束与独立检查记录，保护源模型和不同测量坐标 |
| #161 recovery_store | PASS 0.05 s | 8 | 工程快照保留上限、重复记录和恢复到新文件，拒绝不安全删除 |
| #190 native_portable_project | PASS 1.04 s | 27 | 另存、移动重开、未打包或缺失及替换 PLY 拒绝并保留编辑、放回原件恢复、取消与 CRC |

CTest 用时 1.11 秒，退出 0。JUnit 三项均执行，失败、跳过和未执行均为 0。QtTest 共 40 条通过记录，含各套初始化和清理。独立检查的合成输入有意设为 fail、最大残差 0.032 m，约束拟合残差为 0，模型几何精度为 not_measured。测试验证报告能保留这些区别，无法据此推断真实测量精度。

沿用上文组合构建目录和独立临时目录。三项均使用无图形窗口的原生 QtTest，在 Debian 13、Qt 6.8.2 执行。本轮未重新运行桌面历史窗口、Windows、硬件 GPU 或其余 189 项。未改变测试阈值。上文两份程序与注册文件的 SHA-256 在构建前、构建后及测试后均一致。

```bash
cmake --build "$OUT/build" --parallel 2 --target gsw_project_package_tests gsw_recovery_store_tests gsw_scale_constraint_report_tests
ctest --test-dir "$OUT/build" -j1 --no-tests=error -V \
  -R '^(recovery_store|scale_constraint_coordinate_report|native_portable_project)$' \
  --output-junit "$OUT/supplement.xml"
```
