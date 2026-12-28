# RC72 在几何评价报告发布前响应取消

[RC71 基线](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/c5b646996dca2cf432433b9c96fb272c569b7dcf) · [桌面调用](../../native/src/GeometryEvaluationDialog.h) · [任务入口](../../native/worker/geometry_evaluation.py) · [后端](../../native/backend/geometry_evaluation.py) · [回归测试](../../native/backend/tests/test_geometry_evaluation.py) · [进程对照脚本](rc72-geometry-cancel-2026-12-28.py) · [逐次记录](rc72-geometry-cancel-2026-12-28.json)

**在暂存报告写入期间发送取消，RC71 的 6 次任务仍发布了结果。RC72 的 6 次任务均按取消退出，原目标均可重试。** 本次只改变独立几何评价写报告时检查取消的时机。

## 操作与结果

静态核对桌面窗口的调用方式。窗口在用户取消时向标准输入写入 `cancel\n`，根据进程退出码与唯一 JSON 回执判断任务结果。实际测试直接运行同一个 Python worker。分别使用新请求和带原报告 SHA-256 的复算，复算时显式重选原网格。

合成网格含 2,048 个三角面，与有界解析平面相距 0.125 m。BVH 搜索每方向采样 64 点，种子 72，阈值 0.1 m。按每 0.25° 一个方向计算 720 个轴向宽度。对照报告有 634,788 字节。观察进程只查看独立临时目录，写入取消行并刷新后，再次核对暂存报告仍只有 8,199–24,596 字节。没有让任务额外等待，也没有终止进程。初版观察脚本在暂存目录刚出现、报告尚未创建时就停止观察，该次没有形成有效测量。修正观察条件后，在修改产品代码前先复现 6/6，再进行下表的版本对照。

| 入口 | RC71 收到取消行后的结果 | RC72 收到取消行后的结果 | RC72 在同一目标重试 |
| --- | --- | --- | --- |
| 新评价 | 3/3 退出 0，仍发布 | 3/3 退出 130，未发布 | 3/3 成功 |
| 按报告复算 | 3/3 退出 0，仍发布 | 3/3 退出 130，未发布 | 3/3 成功 |

- 新版取消回执均为 `success=false` 和 `geometry_evaluation_cancelled`，六次都没有留下结果目录或暂存物。重试后的 `report.json` 和 `distances.npz` 与原版正常输出逐字节一致。请求、原 PLY、旧报告及其距离归档的 SHA-256 保持一致。
- 本环境发出取消行至退出耗时为 RC71 的 37.245–63.480 ms、RC72 的 24.559–38.163 ms。两版退出状态不同，样本很少，不能据此承诺固定响应时间或日常加速。
- 另测默认 NumPy 搜索。将最后一个宽度标识设为与第一项重复，两版均退出 2，返回相同的 `geometry_dimension_id_required_or_duplicate`，输出父目录保持空白。合法请求重试后两版文件逐字节相同。直接调用后端时，新版在 634,781 字节报告写到 32,793 字节时响应取消。取消与正常路径的进度回调都只收到已有的模型加载完成事件（10%），未增加推算百分比或提前宣称完成。
- 新回归的短报告和多尺寸报告两种情况在旧实现都未抛出取消异常，修复后均通过。最终几何评价 39/39，来源记录与报告比较 17/17。

## 发布边界

原实现最后一次检查取消在写 JSON 之前。现在沿用相同的 JSON 编码参数，每写 4,096 个编码片段检查一次，关闭报告后、提交目录重命名前再检查一次。收到取消时沿用暂存目录的归属检查与清理机制。已发布的结果保持原状。最后一次检查与重命名之间仍有很短的竞争窗口，单个片段或系统 I/O 也可能耗时。此次没有改变读取、检索、采样、阈值、进度协议、GUI 或训练流程。

评价器源码散列已改变。保留历史结果和旧声明，需要同源比较时在同一份确认过的源码与环境中复算双方。

## 复核

在 RC72 根目录运行，`../rc71` 指向已准备的 RC71 源码。脚本若未观察到部分写入，会直接报告本次无法判定，不能算通过。临时路径不同可能使报告字节数不同。

```sh
python3 -B docs/validation/rc72-geometry-cancel-2026-12-28.py --baseline ../rc71 --candidate .
python3 -B -m unittest native.backend.tests.test_geometry_evaluation
python3 -B -m unittest scripts.test_run_geometry_with_record scripts.test_compare_geometry_reports
```

实测为 Linux x86_64 CPU、Python 3.12.16、NumPy 2.3.5、plyfile 1.0.3，单线程数值库。未运行真实桌面窗口、Windows 管道、GPU、实景模型、训练、完整构建或安装，未发布。
