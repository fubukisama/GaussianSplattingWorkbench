# RC163 · 网格 ROI 复核 / メッシュ ROI 照合 / Mesh ROI audit

**分散三角面可选 `--certify-boxes`，重叠较多时优先使用默认逐面复核。** 四轮合成 CLI 对照里，分散案例的耗时中位数下降 53.1%，完全重叠案例上升 10.2%。这项变化只影响只读复核。原评价器、报告、阈值、闭合查询区域和完整目标搜索都保持原样。

[RC161 固定源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/46bc646ca6c0871c4e5d121850482d77427b94e3) · [原始凭据与字段解释](rc161-mesh-roi-support-2026-12-29.md) · [命令源码](../../scripts/audit_mesh_roi_support.py) · [实测与摘要](rc163-mesh-support-2026-12-29.json)

## 选用方式 / 使い方 / Opt in

```sh
python3 -B scripts/audit_mesh_roi_support.py --label survey --evaluator-records records.json --records-sha256 SAVED_RECORDS_SHA256 --report report.json --distances distances.npz --candidate reconstruction.ply --reference reference.ply --certify-boxes
```

- **中文** · 在原评价环境使用独立留存的单标签记录及其摘要。替换标签、摘要和显式路径。省略末尾开关即为 RC161 逐面复核，双向总上限 16,384 对。选用后最多检查 524,288 对，实际精确投影仍合计最多 16,384 次。超限拒绝，原始样本全部保留。退出 0 表示复核完成，2 表示拒绝或资料不足，130 表示取消。请继续查看原报告状态和未知、难分项。
- **日本語** · 元の評価環境で保存済みの記録、別に保管した SHA-256、ラベルと各ファイルのパスを指定してください。既定は双方向の合計 16,384 組までの全数照合です。末尾のオプションで最大 524,288 組、厳密な射影は最大 16,384 回です。完全に重なる面では遅くなりました。上限を超える場合は間引かず中止します。終了 0 は照合完了、2 は対象外または証拠不足、130 は中止です。元の評価値は変更しません。
- **English** · Supply the original label, saved single-label record, separately retained SHA-256 and explicit file paths in the original environment. Omit the last flag for exhaustive checking up to 16,384 pairs. The option inspects up to 524,288 pairs across both directions with at most 16,384 exact projections. Use the default for heavily overlapping faces. Exceeding either budget stops the audit without subsampling. Exit 0 means completed, 2 means refused or incomplete evidence, 130 means cancelled. Scores stay unchanged.

沿用 RC161 的直接 PLY、三角形索引、精度和各输入上限，包括每侧最多 4,096 个三角面。只在选用时向标准输出增加 `box_work`。其中 `full_pairs` 是所有指向网格的保留查询与目标三角面配对数，`exact_projections` 包含每行的起始投影，`excluded_projections` 是有证明可以略去的有理数投影数。两项相加等于总配对数。超出总对数报 `mesh_box_pair_limit`，超出精确投影次数报 `mesh_projection_limit`，均无部分判读。点云命令无此选项。

## 排除条件与不变量

1. 先按 [RC161 的核验规则](../../scripts/audit_geometry_roi_support.py)检查来源、输入、变换和采样，重放两方向结果并逐字节匹配归档。仍验证每个三角面的精度范围。对每个查询运行完整浮点三角面内核，包括原 BVH 可能跳过的面。浮点最小值索引只提供起始面，允许它与精确赢家不同。
2. 在变换后的 binary64 坐标上，用原有理数算法求起始面到查询点的精确距离平方 S。全体面中的最小平方 D 满足 D ≤ S。记 F(x) = sqrt(float(x))，b 为 RC161 原判读带。令 c 为按原浮点顺序计算的 F(S) + 2b。构造有理数半径 R = exact(c) + exact(b)。只有当 R − 2b ≥ 0、(R − 2b)² ≥ S 且 F(R²) > c 时才尝试排除。
3. 对每个轴，以有理数计算查询坐标 q 的区间 [q − R, q + R]，向外舍入到浮点，再以有理数复核包含关系。三角面包围盒由三顶点的实际坐标极值构成。只有在至少一轴上两个闭区间严格分离时才排除，相接一律保留。若上述半径或外包检查未通过，保留该行全部面，仍执行预算检查。
4. 被排除面上每一点到查询的距离均严格大于 R，因而也大于 √D + 2b。对非负有限平方，当前 CPython 的 float 转换和平方根单调，排除面按 RC161 舍入后的距离也至少为 F(R²)，严格大于 c，故超出全局赢家的浮点并列带。精确最小值、原面顺序、所有可能并列的面都保留。原浮点赢家、浮点并列、数值不一致、边界、未知及命中判据仍使用原逻辑。起始面仅计一次。所有面重叠时可能一个也排除不了。
5. 每次仅处理一行的包围盒和候选，双向共享投影预算。没有跨任务缓存。判读只适用于文件及变换后实际表示的坐标。

## 有限实测

Linux CPU，CPython 3.12.16、NumPy 2.3.5、SciPy 1.17.0、plyfile 1.0.3。OpenBLAS、OpenMP 和 MKL 各限 1 个线程。改动前对固定 RC161 运行 cProfile，64 个查询 × 64 个分散三角面，总计 1.188 s。4,096 次精确投影累计 0.469 s，完整三角面内核累计 0.053 s，两次正式距离计算累计 0.394 s。包含调用开销，阶段相互嵌套，不相加。

同一份合成归档分别运行默认和可选 CLI，每次新进程，包含导入、校验、重放、判读及输出。四轮交替先后顺序，保留全部样本。表中为各组中位数，变化按两组中位数之比计算。峰值 RSS 来自各子进程的 Linux wait4。

| 三角面 × 查询 | 精确投影数，默认 → 可选 | 经过时间 s | CPU s | 峰值 RSS KiB | 经过时间变化 |
|---|---|---|---|---|---|
| 分散 128 × 96 | 12,288 → 96 | 0.9113 → 0.4274 | 0.9035 → 0.4269 | 58,374 → 58,424 | −53.1% |
| 完全重叠 64 × 64 | 4,096 → 4,096 | 0.5018 → 0.5532 | 0.5013 → 0.5441 | 58,390 → 58,342 | +10.2% |

分散案例四轮都更快，重叠案例四轮都更慢。未观察到可据以推荐的内存收益。两组每轮去掉新增的工作量字段后，全部 JSON 字段与默认结果一致。

- 新增 [13 项测试](../../scripts/test_mesh_roi_box_certification.py) 首轮 13/13，原网格 20/20、点云 17/17，三组均退出 0。覆盖跨区域等距、近等距、面重排、边与顶点并列、边界、正负 2³² 原点、极薄和极端范围拒绝、错误归档、取消重试。另逐一起用不同起始面，核对精确和舍入并列集合。
- 另取 13 个斜面，按 i = 0…12 取顶点 (i/16, 0.125, 0)、(i/16, 0.75, 0.125)、((i+1)/16, 0.25, 0.875)。使用 39 个探测点 ((j mod 19)/19, (j mod 13)/13, 0.25)，j = 0…38。默认搜索、反转面序和角色的 BVH，以及对 11 个竖直面的双网格 BVH 三组分别与原 RC161 固定脚本比较。除新增工作量字段外，三组完整结果相同。实际精确投影分别为 101/507、101/507、307/936。
- 上限用例为 1,024 个平行面和 512 个查询，间距 1/1,024，每个查询距最近面 1/8,192。524,288 对全部浮点检查完成，512 次精确投影，512 个命中中 1 个边界难分、511 个明确在内。该规模只用解析解及原归档验证，原逐面模式按上限拒绝。524,800 对拒绝。双网格各方向 8,256 个无法排除的配对，合计 16,512，也拒绝。

### 复跑 / 再実行 / Reproduce

```sh
python3 -B scripts/test_mesh_roi_box_certification.py -v
python3 -B scripts/test_audit_mesh_roi_support.py -q
python3 -B scripts/test_audit_geometry_roi_support.py -q
python3 -B docs/validation/rc163-mesh-support-2026-12-29.py --profile
python3 -B docs/validation/rc163-mesh-support-2026-12-29.py
```

[计时脚本](rc163-mesh-support-2026-12-29.py)中 `--profile` 测当前检出版本的默认入口。复核改动前剖析时，将脚本放入固定 RC161 副本的同一相对位置。测试只生成临时合成文件。结果不外推到大型建筑、完整桌面应用、实地精度、Windows、GPU 或训练。
