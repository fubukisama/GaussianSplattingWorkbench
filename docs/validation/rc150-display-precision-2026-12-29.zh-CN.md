# RC150 · 从现有坐标报告检查局部显示间距

[使用说明（日中英）](../SCENE_COORDINATES.md#float32-display-spacing) · [只读命令](../../scripts/check_display_precision.py) · [合成对照结果](rc150-display-precision-2026-12-29.json)

基于 [RC148 固定源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/164c5f9cc635403a7a0413f99a2847b1c1a4c080)，未修改原生代码或 v1 报告。选择当前文件，使用「场景 → 导出坐标与尺寸报告」保存 JSON。运行 `python -I -B scripts/check_display_precision.py "survey-coordinates.json"`。只需 Python 3.10+ 标准库。

## 一个容易误读的例子

[RC148 六条记录](rc148-las-survey-coordinate-2026-12-29.zh-CN.md) 中有五点仅 X 不同，相邻差为 0.001。诊断只读报告，不接触点文件。下表最后一列来自测试探针逐点核对真实 CPU 缓冲，用户命令不计算或预测重合数。

| 首点 X | 报告的自动平移 | 命令估算 X 间距，源单位 | 实际缓冲不同 XYZ / 记录数 |
|---:|:---:|---:|---:|
| 99,999.999 | 否 | 0.0078125 | 2 / 6 |
| 100,000 | 是 | 4.656612873077393 × 10⁻¹⁰ | 6 / 6 |
| 100,000.001 | 是 | 4.656612873077393 × 10⁻¹⁰ | 6 / 6 |

这里工作 PLY 的坐标元数据未明示长度单位，命令输出 `u`，不会根据地名、CRS 文字或坐标量级补成米。若要区分的 X 差接近或小于 X 显示间距，应从原件核对整数 × 轴比例 + 偏移或读取双精度工作坐标。不要为此重排点序、修改原点或覆盖原件。

## 算法与兼容性

- 只接受显式指定的 UTF-8 [v1 坐标 JSON](../../native/src/SceneCoordinates.cpp#L1310)，上限 1 MiB。检查公式、有效标志、三轴范围、显示平移、正比例、单位与尺度声明。遇不兼容版本、缺失关键字段、非有限值、单位冲突或无法表示的间距就退出 2，拒绝结果不含间距。项目文件和 CSV 均不支持。命令从不打开报告中的路径，也不核实报告与当前模型是否仍匹配。
- 对每轴两个端点使用[原生公式](../../native/src/SceneCoordinates.cpp#L772) `(global + displayShift) * displayScale`。正比例保证极值在端点。按 float32 最近偶数舍入最大绝对值后，读取指数域 E。向远离零的相邻数间距是 `2^(max(1,E)−150)`，包含零和次正规值。在最大有限数取同一指数区间内向零的间距。用该值除以显示比例，必要时将二进制双精度商向上取到可表示值。单位用当前源的 m、cm、mm 或 u，不叠加场景变换或单位换算。读取成本只随有上限的报告大小变化，计算固定为三轴六个端点。
- 该数只描述浮点表示。范围为零时即使返回极小的正间距，也没有据此判断细节的依据。原始量化、双精度加减误差、后续场景矩阵、相机、屏幕、GPU 和拾取均在诊断范围外。结果不能认证测量精度、真实丢点或实际图层身份。

## 实际复核

1. [标准库测试](../../scripts/test_check_display_precision.py) **10/10**。含幂边界上下及中点舍入、正负范围、比例 3、次正规与零范围、最大有限 float32、原始单位、未知和矛盾声明、空报告、非有限值、超范围及读取上限。非 1 显示比例为合成报告控制。
2. [对照脚本](rc150-display-precision-2026-12-29.py) 复用已核验的 RC148 测试入口，重新生成 6 组 LAS / LAZ 共 **12** 份输入。源文件及工作 PLY 摘要分别对齐旧记录。新增米、厘米、毫米、零点、单位冲突 **5** 份直接 PLY。通过原生加载器和 `writeSceneCoordinateReport` 生成 **17** 份新报告，再逐份启动命令。[C++ 对照](rc150-display-precision-2026-12-29.cpp) 逐点读取实际缓冲并取 `std::nextafter(float, float)`。**16/16** 份可估算，**48/48** 个轴间距完全一致，冲突 **1/1** 正确拒绝。诊断前后报告与同目录文件 SHA-256 和修改时间保持一致。两轮输出 JSON 完全一致。
3. Linux x86-64，Qt 6.8.2、GCC 14.2.0、Python 3.12.16、LASzip 3.5.0。复用 RC148 同源六个原生对象和 LAS 探针，本轮只链接独立报告探针。未运行 GUI、Windows、GPU、真实测量或训练，未安装或发布。原生树仍为 `557fc1fc7e0853ac6d0792a35f87f3ec2597efa9`，原训练和可选工具源码未改。

从源码根目录复跑。后两行仅用于 Linux 原生回归，要求已有同版 Qt 开发目录和 [RC148 构建脚本](rc148-las-survey-coordinate-2026-12-29.sh) 产生的可信构建目录。命令使用其中的探针和对象文件，不需重新构建桌面端。

```sh
python3 -I -B scripts/test_check_display_precision.py -v
bash docs/validation/rc150-display-precision-2026-12-29.sh \
  "$PWD" "$QT_USR" "$RC148_BUILD"
```

| 本轮实测物件 | SHA-256 |
|---|---|
| RC148 探针 | `840779c0732556f94ca0c5c51ae1ccdabc60aa931fd2c30ee30bb5ab2fdd037a` |
| RC150 报告探针 | `ce66d5e72afb146e4fc843ba781a1632e726b62a620cd6fec097c7b654001e45` |
| RC150 命令源码 | `1b38d3688308193c49302d5a57aac0474fb7a76e88fa85013c0ef801544def24` |
| [结果 JSON](rc150-display-precision-2026-12-29.json) | `0e61e178b9e6905ecddceea488edc28a5ae07ac0344359bb2d540c354fbc776d` |
