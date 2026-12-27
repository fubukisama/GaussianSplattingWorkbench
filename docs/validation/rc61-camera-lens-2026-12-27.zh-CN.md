# 固定相机导入时核对米制相机 JSON 的镜头声明

基线为 [RC61](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/01c99a646861bb0da2f11acefc7a77347c847558)。按 [P0 的投影准入限制](../CAMERA_SCALE_P0.md)，固定相机应使用配套的无畸变针孔照片与标定。

## 复现

用 12 × 8 合成 PNG、米制位姿、像素边界坐标及焦距 (20, 21)、主点 (6, 4) 的 `conventions + cameras[]` 文件，调用 `gsw_worker.py --task import`。分别自动选择文件和显式选择 `research_json` 目录。原适配器读取 K 和位姿时丢掉了下列逐相机声明，导致冲突输入也被记录为 `PINHOLE`、`distortion=[]`、`undistorted=true`。原文件字节仍在归档中。

| 单独给出的声明 | RC61 两入口 | 修复后两入口 |
| --- | --- | --- |
| `undistorted=false` | 成功 | 退出 1，拒绝畸变输入 |
| `distortion=[0.125,0,0,0,0]` | 成功 | 退出 1，拒绝畸变输入 |
| `projection_model="OPENCV"` | 成功 | 退出 1，拒绝不支持的投影 |
| 明确 PINHOLE、已去畸变、全零系数 | 成功 | 成功 |
| 旧式 K 和位姿，无上述三个可选字段 | 成功 | 成功 |

[固定相机导入服务](../../native/worker/camera_import.py)在发布前检查已核对字节的标定副本。逐相机显式投影限 `PINHOLE` 或 `SIMPLE_PINHOLE`，显式去畸变状态须为真，显式系数须为空数组或全零数值数组。缺少上述字段时保留旧行为。此检查不能从像素认定照片已去畸变。请核实照片与针孔标定确实配套，重新取得一致的导出文件后重试，保留原件。已有数据集不会自动修正。

## 实测范围

在仓库根目录用 Python 3.12.16、Pillow 13.0.0 运行 [新增测试](../../native/worker/test_camera_import.py)。

```sh
python3 -B -m unittest -v native.worker.test_camera_import.CameraImportTests.test_metric_camera_lens_declarations_before_publication
```

1 个方法、10 个子例。仅加测试时 6 个失败，修复后 10/10 通过。检查原图、源 JSON、冲突时旧目标保留及合法输出重读。另用自动选择的 `metric.json` 在改动前后对照，两个合法样本各自的规范清单 SHA-256 和数据身份相同。双视图补测中，第二个视图明确未去畸变时退出 1、无新目标，改选配套文件后同一目标成功导入，保留 train/val 及第二视图的 K。

仅验证 Linux CPU 导入入口。检查位于导入事务内，直接调用底层 `load_camera_dataset` 不含新增检查。未改该模块、训练指纹、锁定检查点或旧数据。未执行完整构建、Windows、GUI、GPU、真实拍摄、训练或精度验证，未安装或发布。
