# RC26 资源记录离线核查

本工具从已经保存的记录中区分训练全步、增长预算、测试时长和进程抽样。仅依赖 Python 3.8+ 标准库和仓库中已有的三个纯 Python 字段校验模块。不会启动训练、监控、桌面程序或硬件探测，不会跟随报告内的文件路径。

在仓库根目录运行，只列出需要审阅的现有文件。单步输出和压力测试输出可以分别使用。

```sh
python3 -IB scripts/preflight_resource_records.py training-performance.json report.json
python3 -IB scripts/preflight_resource_records.py --memory memory-observations.jsonl
python3 -IB scripts/test_preflight_resource_records.py -v
```

最后一条只在临时目录生成合成对照。审阅命令向标准输出写 JSON，保留参数顺序和已解析文件的 SHA-256，不回显输入路径、日志、照片名或 PID。退出码 0 表示输入具有受支持的观测，1 表示存在未知或部分记录，2 表示格式错误、读入失败或已检出的矛盾。缺少的值用 null 或 unknown 表示。即使退出码为 0，性能排名仍为 unknown。

## 先认清记录来源

| 输入 | 可以读出什么 | 不能据此确定什么 |
| --- | --- | --- |
| [training-performance.json v2](../native/backend/compute.py#L5625) | 3DGS 或 2DGS 的最近全步与最近增长判断，内层事件版本 1，各有独立迭代号 | 总耗时、完整时间序列、两类事件同时发生 |
| [压力测试 report.json v2](../scripts/training_stress.py#L256) | 事件计数与末次记录、测试脚本时长秒数、退出状态、照片目录项数和计划设置 | 纯优化耗时、设备型号、数据及质量等价。外层 training_started 才描述该次执行，内层计划可仍是 false |
| [memory-observations.jsonl](../scripts/training_memory_monitor.ps1#L1) | 单进程 Windows 工作集、私有字节、专用及共享计数器独立采样最大值及首次达到该值的 Unix 毫秒时点 | 连续峰值、显存溢出或与某次训练的自动配对。原格式无版本，计数器全零可能没有匹配项 |
| [重建质量导出](../native/src/ReconstructionReviewDialog.cpp#L680)、网格快照、基准准备清单或跳过任务 | 缺乏本工具所需的运行证据，标为 unknown | 不把准备通过、照片注册数、复制字节或未执行当作训练速度和内存 |

[资源预算面板](RESOURCE_BUDGETS.md)的网格上限、DXGI 进程余量、NVX 近似余量及探测失败后的回退值，均不作为训练实测。原有 [压力测试](../scripts/training_stress.py)会运行负载，本审阅工具仅解析已有记录。

## 指标解释及研究边界

- [全步计时](../native/worker/training_step_profile.py#L60)以毫秒计。主机 perf_counter 区间含提交与等待，CUDA 事件记录流区间，两者可能重叠，不可相加。脚本不将一次全步样本外推成总时长。
- Torch 峰值为性能采样器重置以来截至读取时的最大已分配字节。last_step.iteration 只标识读取时点，真正发生峰值的迭代未知。设备空闲量、Torch 保留量和进程采样量分别解释。不可相加或跨时点相减。
- [增长准入](../native/worker/training_resource_policy.py#L334)按字节核对 available = max(0, free + cache_credit − spare)。额外峰值是预计增量。保护关闭、探测失败或无法估计时，不用占位零冒充测量。planned_guard 为压力测试计划，reported_guard 为训练记录中的生效设置，minimum_spare_mib 的 1 MiB 等于 1,048,576 字节。
- 实际空闲下限独立于增长预算。3DGS 和 2DGS 的 `training-performance.json` 如果记录了完整生效且开启的保护配置、有效增长观测和 `admitted`，则该次 `free_bytes` 必须至少为 `minimum_spare_mib` 指定的字节数，恰好相等可通过此项。低于下限的准入记录报 `admission_below_minimum_spare`（退出 2）。缓存抵扣不能补足这一下限；不使用回收前的读数、另一次全步采样、请求值或压力测试计划替代。该错误只说明记录相互矛盾，不推断训练实际被拒绝或暂停。
- 三方法研究可一次明确提供三份文件逐项审阅。每次另行登记方法、设备及驱动、数据身份与规模、质量参数、冷暖启动、训练阶段、重复次数和计时范围。不同格式、未配对、暂停或未执行的记录不直接比较。未支持的方法保留 unknown。本工具不做性能提升或质量等价判定。
- RC26 基线 `a31f9bbcc05b48abb639d8768d6861ca0ab2be2f`。Linux 上只做合成记录校验。Windows 采样解析使用模拟字段，未执行真实训练或设备测试。
