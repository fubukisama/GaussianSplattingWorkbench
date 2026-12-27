# RC62 从新评价到 CSV 的集成验收

[源码 682e83863c9ed8a8ce1d01298c4417940a4faa44](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/682e83863c9ed8a8ce1d01298c4417940a4faa44) · 树 `02cae5486e002bd246ff34acd2ecff1217a0d982`。Linux CPU 实跑，报告分支只新增本文。

## 本轮结果

本次从合成请求重新生成 A、B、C 和阈值对照 B_alt 的四份报告、距离归档与运行记录。通过 [run_geometry_with_record.py](../../scripts/run_geometry_with_record.py) 调用当前评价器，随后调用 [compare_geometry_reports.py](../../scripts/compare_geometry_reports.py) 的 `--evaluator-records`、`--json` 和 `--csv`。逐项核对本次报告、声明清单、距离归档的摘要及 CSV 与 JSON 的值。比较前后报告和归档字节不变。

固定参考为 1 m × 1 m 的合成平面，参考网格 2 × 2，候选每组抽 4 点，种子 3，覆盖阈值 0.125 m。三份声明对应当前报告和同一评价器，状态为 `same`，`verified=false`。CSV 严格回读 3 行 × 30 列，退出 0。

| 合成候选 | 候选到参考 RMSE (m) | 参考到候选 RMSE (m) | 覆盖 | 有限且超阈 | 缺测 |
|---|---:|---:|---:|---:|---:|
| A | 0.125 | 0.125 | 4/4 | 0 | 0 |
| B | 0.25 | 0.25 | 0/4 | 4 | 0 |
| C，半宽 | 0 | 0.1767766952966369 | 2/4 | 2 | 0 |

两个方向均为 4 个有限距离，ROI 外和缺测均为 0。C 有 2 点超阈，分母仍为 4。该示例未产生非零缺测距离，缺测字段另有比较器单元测试覆盖。

- 仅缺 C 的运行记录，状态 `unknown`，退出 3。
- B_alt 的阈值改为 0.25 m，其他两份仍为 0.125 m，状态 `not_comparable`，退出 4。

两组 JSON 均不含测量值，UTF-8 CSV 均只有同一行 30 列表头。两个拒绝结果的 CSV SHA-256 均为 `e29aca9e29f520de29576e3fd2376216e3c2bcd4035745391310dd2bbb84b42b`。

## 复跑与本次摘要

在 RC62 独立副本中，另将[既有 CSV 示例](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/022ca35a14120e832205fbeca024f71c3b23de7a/docs/examples/geometry_comparison_csv.py)原样放在 `docs/examples/geometry_comparison_csv.py`。只借用该驱动，未复用旧报告。其余 10 个源码、测试及示例文件在运行前后均与冻结树的 Git blob 一致。实际记录为 `Python=3.12.16 numpy=2.3.5 scipy=not-loaded plyfile=not-loaded`。

```sh
python3 -B docs/examples/geometry_comparison_csv.py
python3 -B -m unittest -v scripts.test_compare_geometry_reports scripts.test_run_geometry_with_record
```

本轮另跑比较器 **14/14**、记录脚本 **3/3**，共 17 个方法通过，失败、错误、跳过均为 0。三组集成场景单列。此前的后端、相机、原生存储验收未重跑或相加。

下列 SHA-256 用于核对本轮输出。不同目录重新生成的报告可有不同摘要，应绑定当次文件。

```text
scripts/compare_geometry_reports.py e8ce0d9f1d522b0d617e560eb18cdc6e5f07e3fbd6de7767a4c300fd36bcacd4
scripts/run_geometry_with_record.py 422655248f70447d6c6a381d69aab146f9884305240cb7d1c97cf9fd4befc703
docs/examples/geometry_comparison_csv.py 8da82368eaf4ea900be7656d94d2227373329d44315eab7f9e452963275630ac
native/backend/geometry_evaluation.py a65ce3fe179a4e1bc5887d579c4af265119b3b255aba546146dbaf971fe7db2c
native/worker/geometry_evaluation.py 82e5ba63392d3a083dd9889de838168d77e191f0c94806e67fcc0f1f88fbc40e
fixed.csv 3bceb3c4ee0020e27a1b8193abd1f11c942dce1fdc43448c779f569cb71d4846

候选  report.json  distances.npz
Label A  1d50b50b8fad3b61656503084f66a267735ad9585ae57cb49aace5e83e3beba1  01002e3b3f462001c89e3ab772307f4c3ff8b2f41d97d62caa030a027949cd87
Label B  ddde6c5967acb5f33266047d907aab700c5109bce8e92a2ae6284e8309219874  305b2cd4574e66983b265dc87ffae00c408f0d9b452b1730348ca40558824eb0
Label C  748ad0e932d0762cf66c525b590c5af0a446a59b49ca2b7dabc1dc88922bffca  ecfc3ac32fe83ec0345d45cd26e897b2f8ca5181e36b7431d533c8068fca4a9c
B_alt  2811d321c191806fa7224d8d6aba7eadf3d06094cb096feda0b2781bc8335786 7a11b54ebfc05a2169a1ebdb91c364a77a04a4147150fb0308f353a452ec5f28
```

本次验证当前版本的平面评价和报告传递。没有用平面示例检验退化三角面分支。声明匹配不认证程序真实性、独立性或实际精度。未改评价算法、训练来源、锁定指纹或控制点处理。未使用真实资料，未做 Windows、Excel、GUI、GPU、训练、完整构建、安装或发布。
