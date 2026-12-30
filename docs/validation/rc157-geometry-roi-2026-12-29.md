# RC157 · 闭合 ROI 的查询范围与最近点搜索

**先读 `status` 和双向查询数，再读覆盖。** 狭长区域中，候选查询数为 0，参考点仍可能得到 2/2 覆盖。两次命中都来自区域外，无法据此证明区域内有完整的重建。工作进程可成功生成诊断报告，比较工具仍会拒绝这组数据。

[RC155 固定源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/4707c4b4d3323bc633b8d5ef13acbe9a9270893c) · [可复跑脚本](rc157-geometry-roi-2026-12-29.py) · [逐点结果与 SHA-256](rc157-geometry-roi-2026-12-29.json) · [报告复核](../GEOMETRY_REPORT_QA.zh-CN.md)

## 如何取样和判读

1. [评价器](../../native/backend/geometry_evaluation.py#L809-L846)把双方按声明变换到评价坐标系，各自在完整几何上取样，再用闭合轴对齐包围盒筛选查询点。各轴上下界都包含在内。请求数约束筛选前的样本量，筛选后不补点。
2. 两个方向都在对方的完整几何上搜索。点云目标取最近原始点的欧氏距离（C2C），网格目标取到有限三角面及其边、角的无符号距离（C2M）。区域外的点和面仍能命中。交换角色会改变覆盖方向，网格采样的随机序列也会变。
3. 覆盖分母是保留下来的全部参考查询数。分子只计参考到候选距离有限且 ≤ 阈值的查询。若参考查询为 0，覆盖比例为 `null`。若要验证最近点也在区域内，需另行定义并验证相应协议，现有报告无法给出这个结论。

## 合成对照

输入是 4 个 ASCII PLY，坐标声明为 double。A 和三角面以 mm 存储，乘 0.001，绕 Z 轴旋转 +90°，再平移 (2, −3, 0.5) m。B 和探测点 Q 以 cm 存储，乘 0.01，旋转为单位矩阵，再平移 (−1, 2, −0.25) m。各变换只应用一次。无自动配准。

固定评价系为 site，单位 m，常规区域为 [0, 1] × [0, 1] × [−1, 2]。每侧请求 32 点，种子 17，覆盖阈值 3/16 m。小点云取全部行。以下查询数和覆盖计数预先指定，表内顺序均为候选、参考。

| 候选 / 参考 | 保留查询数 | 参考覆盖 | 状态 |
|---|---:|---:|---|
| A / B | 3 / 5 | 5/5 | `measured` |
| B / A | 5 / 3 | 2/3 | `measured` |
| 三角面 / Q | 8 / 5 | 4/5 | `measured` |
| Q / 三角面 | 5 / 15 | 1/15 | `measured` |
| A / B，窄区域 | 0 / 2 | 2/2 | `no_reconstruction_samples_in_roi` |
| B / A，窄区域 | 2 / 0 | 比例缺失 | `no_reference_samples_in_roi` |
| A / B，双方为空 | 0 / 0 | 比例缺失 | `no_reference_samples_in_roi` |

- **点到点。** B 的前五行到完整 A 的距离依次为 1/128、1/128、2/128、0、3/16 m。前三个最近点都在盒外，最后一个恰好命中阈值。窄区域 [0.99, 1] × [0, 0.5] × [−0.125, 0.125] 只保留 B 的第 2、3 行，两者都命中 x = 129/128 的 A 点。远区 [4, 5]³ 不含任一查询。
- **点到面。** 三个顶点 (−0.5, −0.5, −0.5)、(2, −0.5, 2)、(−0.5, 1.5, −0.5) 全在盒外，斜面 x = z 穿过盒内。Q 中的 (1, 0, 1.25) 命中盒外面点 (1.125, 0, 1.125)，距离为 0.25/√2 m。若限制最近面点也在盒内，解析距离将是 0.25 m。另一点 (1, 1, 1) 虽在无限平面上，却越过三角面边界，最近边距离为 3.5/√33 m。
- **顺序与独立计算。** 脚本按单面 MT19937 抽样顺序独立计算 x = z = −0.5 + 2.5√u(1−v)，y = −0.5 + 2√u v。参考种子为 `17 ^ 0x6A09E667`。JSON 的 `queryOrdinals` 是本测试从 0 开始推导的点云行号或筛选前面样本序号。归档中的有序坐标用于核对，未声明产品提供持久点 ID。点目标以逐点欧氏距离求最小值，面目标用上面的有限面解析解。

## 运行与证据

从仓库根目录用已有 Python 环境执行一次。脚本只在新临时目录生成输入和结果，向标准输出写 JSON。

```sh
python3 -B docs/validation/rc157-geometry-roi-2026-12-29.py
```

Linux CPU，Python 3.12.16、NumPy 2.3.5、SciPy 1.17.0、plyfile 1.0.3。脚本通过[正式工作进程](../../native/worker/geometry_evaluation.py)的 `--config` 和 `--output-directory` 执行。最终一轮 12 个请求符合预期，另有 3 组比较拒绝。初次验证与加强拒绝原因和计数定义断言后的结果一致，未累加次数。

- 6 份可测报告包含表中前四行及两种网格角色的 `--mesh-search bvh` 对照。两种角色下，默认搜索和 BVH 的 `distances.npz` 归档 SHA-256 均一致（2/2 对）。另有 3 份空样本状态报告。9 份报告均退出 0，核对请求、变换、输入和归档摘要、两侧排除数、有序坐标、逐点距离、RMSE、线性 P95、参考覆盖标记和分母。点云查询坐标精确相等，面样本坐标和浮点距离统计的测试绝对容差为 2×10⁻¹⁵ m，未改变评价阈值。
- [比较工具](../../scripts/compare_geometry_reports.py)将三份空样本报告分别与正常 A / B 报告成组复核，均以 `unknown` 和 `not_measured` 退出 3，全组无数值评分。合法空区域保留诊断，退化为单点的盒与倒置盒都以 `geometry_degenerate_roi` 退出 2。另一次错误摘要以 `geometry_input_hash_mismatch` 退出 2。三次输入拒绝均未发布结果，所有测试的 PLY 和请求原件摘要保持不变。

未发现与现有约定冲突，保留评价器、采样、来源指纹和历史结果。仅覆盖合成数据与 Python CLI，未测实际建筑、测绘精度、桌面界面、Windows 或 GPU。

## 日本語 · 建物の一部を比較するとき

まず `status` と両方向の照会点数を確認します。両側とも全体から標本を取り、境界を含む ROI で照会点だけを選びます。最近点は相手の点群全体、または有限な三角形全体から探すため、領域外の点や面も使われます。被覆率の分母は領域内の参照標本数です。狭い領域では候補の照会点が 0 でも、外側の点によって 2/2 になりました。この場合は比較を保留してください。参照標本が 0 のとき比率は未定義です。領域内だけの再構成の完全性や実測精度は判定できません。

## English · Comparing a fixed region

Read `status` and both query counts first. Each side samples its full geometry before the closed ROI selects queries. Search still uses the complete opposite point cloud or finite triangle surface, including support outside the box. Coverage divides hits by the retained reference count. In the narrow box, two reference queries matched an exterior candidate point despite zero candidate queries. Withhold comparison even at 2/2. With no reference queries the fraction is undefined. This check cannot establish reconstruction completeness confined to the box or field accuracy.
