# 旋转中心导航诊断 · 2026-12-26

基于 [RC27](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/dae3f3ac744b7d22940b91f5935792f8e60d736d)。[既有坐标审计](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/c427a2720616d62d1c722392a19a8ea21f42e01b/docs/validation/coordinate-writeback-2026-12-26.md) 的 100 米合成样本仍有 **48.817698 毫米** 轴向差。本次只改操作提示和可选诊断，保留原有像素排序、裁剪、投影、反投影、中心赋值、单位和测量算法。

## 桌面操作

1. 在「文件 → 导入模型」打开点云或网格。用 V 切到观察模式，按 Ctrl+Shift+L 确认编辑工具已锁定。将鼠标悬停在工具栏的「观察轨迹球」上，查看旋转中心和测量用途的说明。
2. 双击可见表面设置旋转中心。远处或多层交叠时，先靠近目标，再换视角复查。若靠近时表面消失，先后退到它重新可见的位置再双击。未命中时中心保持不变。裁剪、遮挡和空白区域均可能导致未命中。
3. 双击得到的是导航支点。像素射线与被绘制的点中心可能不同。测量应回到源坐标，核查单位、尺度、坐标系和独立已知基准，记录残差。不要把旋转中心当作实测控制点。

RC27 旧提示说明了键鼠操作与未命中结果。已有渲染诊断可记录相机和矩阵，缺少本次命中的深度敏感性说明。新提示沿用原来的轨迹球和未命中提示位置，没有新增操作、常驻覆盖层或对话框。

## 可选读数

默认关闭。仅为当前应用进程启用，并只提取标记行。以下是 Linux Qt 的示例。

```bash
GSW_NAVIGATION_PICK_DIAGNOSTICS=1 "build/Gaussian Scene Workbench" 2>&1 | grep --line-buffered '^GSW_NAVIGATION_PICK '
```

每次进入锁定观察的表面拾取路径，沿用已经选出的样本。没有额外绘制或深度回读。新增行不含路径、模型内容、图层 ID 或空间坐标。其他应用日志可能包含路径，请勿直接共享完整输出。

| 字段 | 解释 |
| --- | --- |
| scope、hit、projection | 仅用于导航，是否命中，透视或正交。未命中时只输出这三项，不猜测原因 |
| pixelDistanceSquared | 命中采样像素与中心像素的距离平方。0 表示正中采样像素，不能证明对应精确顶点 |
| depthReadback | 胜出样本的一次 GL_FLOAT 深度读数 |
| axialDistanceOverNear | 固定本次透视矩阵，按深度倒算的轴向距离与有效近裁剪距离之比 |
| floatNeighborRelativeAxialStep | 同一矩阵下，深度读数换成相邻 binary32 值时的轴向距离相对变化量。toward 朝向相机，away 远离相机 |

后两项仅对受支持的有限正向透视投影输出。正交、无效系数或无法确认有限远界时省略。深度 0 省略朝向项，下一读数到达背景值 1 时省略远离项。设 P 的系数为 p = P[2,2]，窗口深度为 d，A(d) = 1 − p − 2d。距离比为 (1 − p) / A(d)，相邻读数 e 的相对步距为 2|e − d| / A(e)。

这些无量纲数只描述**固定投影下的读数敏感性**。数值较大时，可以重新取景后对照。它们没有测量实际深度缓冲格式、裁剪前的几何或 Qt 矩阵运算的总误差，不能作为物理精度、误差上界或通过阈值。接近表面时，应用还可能改变裁剪范围。

## 合成对照

复用 [跨层取景方法](surface-picking-2026-12-26.md)。Qt/OpenGL 视口 1022×640，DPR 1，+Y 透视，46°。真实 Qt 双击事件先命中 (630,279) 下的绿色后墙，再检查空白未命中。重设同一取景后，在 (635,279) 单独确认前景红色细线可拾取。4 倍抗锯齿下，细线所在像素呈红绿各半的混合色，驱动同时核对覆盖颜色和实际命中层的深度。

| 标称距离 | 文件单位 | 后墙深度读数 | 轴距 / 近界 | 远离相邻读数的相对步距 | 合成平面局部 Y 换算为毫米 |
| --- | --- | ---: | ---: | ---: | ---: |
| 100 m | m | 0.9999189377 | 9998.5304 | 0.000596303 | 48.817698 |
| 100 m | cm | 0.9999188781 | 9998.5298 | 0.000596303 | 0 |
| 0.125 m | m | 0.9920099378 | 125.0001 | 0.000007451 | 0 |
| 0.125 m | cm | 0.9999125004 | 9998.4660 | 0.000596303 | 0 |

100 米两例的相机距离、深度和写入中心三分量均与原审计记录一致。用该审计的投影系数和有理数运算独立复算，两侧步距与诊断一致。近距厘米例的相对步距与远距相近，实际这个样本的 Y 为零，进一步说明不能由步距推断偏移量。

每例分别运行原始 RC27 对象、候选默认状态、候选显式启用状态，共 12 次。逐例比较中心、前景 Y、观察距离和双击前后帧哈希，三种运行结果一致。原版和默认候选都没有新增诊断行。独立探针使用相同测试入口替换 main.cpp 并链接原构建对象。另行检查了可选 CMake 入口的配置和链接清单，没有全量重编。

正常启动桌面程序后，经文件菜单导入合成立方体，用 X11 键鼠锁定工具、悬停轨迹球、双击模型与空白，再用 Ctrl+E 打开导出窗口。检查了英文提示，其中未命中提示在第二次按下时截图。输入字节不变。原有观察导航测试通过，覆盖切换三语、快捷键和工具提示行数。多场景测试开关诊断各通过一次；正交命中未报告透视步距。三语目录测试 17/17 通过。

云端 Debian 13.6，Qt 6.8.2，Xvfb / XCB，Mesa llvmpipe。主程序增量构建约 27 秒，原代码行仍有初始化和未用函数警告。未在本轮人为控制近裁剪面使同一个目标由可见变为不可见。未验真实测量数据、硬件 GPU、不同驱动、其他显示比例、Windows、透明高斯边缘或训练预览。未发布或安装。

## 复验入口

沿用项目原生构建依赖，探针额外使用 Qt Test。在仓库根目录运行。使用单独构建目录，避免覆盖普通程序。以下对照检查同一案例开启与关闭日志的结果。另有相同测试入口链接的 RC27 对照时，将其输出按 `original-距离-单位/output.log` 命名，并给检查脚本加 `--original`。

```bash
set -eu
cmake -S native -B build-nav -G Ninja -DBUILD_TESTING=ON \
  -DCMAKE_PROJECT_GaussianSceneWorkbenchNative_INCLUDE="$PWD/native/tests/navigation/PickProbe.cmake" \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS_RELEASE="-O0 -DNDEBUG"
cmake --build build-nav --parallel 2 --target GaussianSceneWorkbench
out=$(mktemp -d)
for distance in 100 0.125; do
  for unit in m cm; do
    for mode in quiet on; do
      enabled=0
      if [ "$mode" = on ]; then enabled=1; fi
      case_dir="$out/$mode-$distance-$unit"
      mkdir "$case_dir"
      HOME="$case_dir" QT_QPA_PLATFORM=xcb QT_SCALE_FACTOR=1 LIBGL_ALWAYS_SOFTWARE=1 \
        GSW_NAVIGATION_PICK_DIAGNOSTICS=$enabled \
        xvfb-run -a -s '-screen 0 1920x1080x24 -nolisten tcp' \
        build-nav/gsw_navigation_pick_probe "$unit" "$distance" >"$case_dir/output.log" 2>&1
    done
  done
done
python3 -B native/tests/navigation/check.py "$out"
```
