# RC184 · 高斯 PLY 遍历与变换导出

[RC182](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/ae0538d819fe570cab34dd23b8184908bd4bda2d) 与 [RC183](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/967f38182901ff34dd3961b4e7cd61572c1c3e6f) 的 **3/3 组原生对照符合预期**。原坐标、变换导出各 3 对文件逐字节一致。RC183 的新增定位信息也到达了高斯遍历和变换导出。未发现回归，保留 RC183 全部产品源码。

|合成文件，每份 4 条|正常读取和导出|第 3 条记录损坏时的实测提示|
|---|---|---|
|2DGS，ASCII double|保持两轴，无新增厚度|缺值，定位到 `vertex` 的 `f_rest_71`|
|3DGS，ASCII double|三轴和四阶球谐保留|无效数值，定位到 `vertex` 的 `f_rest_17`|
|3DGS，小端二进制，XYZ double、属性 float|输入和变换输出均复现 RC154 的 SHA-256|仅作正常对照|

- 复用 [RC154 生成器和独立计算](rc154-gaussian-transform-export-2026-12-29.py)。两份 ASCII 从原 binary64 固定值转写，含制表符及空行。对照 `visitSourceGaussians` 与独立读出的逐条数值、字段顺序及维度。原坐标副本与原件相同。
- `exportModelFile` 采用包围盒中心为枢轴，等比放大 1.75 倍，按归一化四元数 (1,2,2,0) 旋转，平移 (0.75, −5.25, 3.5) cm。验证中心、轴向、对数半径、协方差、DC 与透明度。12 条结果每条取 38 个方向、三通道和 1 至 4 阶，共 5,472 项球谐对照。ASCII 最大方向函数差约 3.19×10⁻¹⁶，二进制约 6.90×10⁻⁹，均为合成计算差。
- 两个坏样本均在遍历完前两条后拒绝，导出给出相同原因。合法但方向球谐非零的样本按 (1.5, 0.75, 2.25) 非等比缩放仍被拒绝。每版共 8 次导出拒绝，分别检查新目标无残留、已有目标和原件不变。换回合法输入和等比变换，两次同名重试成功。

## 复跑

Linux CPU，Qt 6.8.2。按两版 `gsw_native_tests` 编译和链接规则以[探针](rc184-gaussian-reader-regression-2026-12-29.cpp)替代 `WorkspaceDocumentTests.cpp` 入口。本次只新编译一次探针，复用与 RC182 原生树相同的 RC180 洁净对象，分别链接原读取器和 RC183 重编的读取器。[文件哈希与拒绝原文](rc184-gaussian-reader-regression-2026-12-29.json)

```sh
python3 -I -B docs/validation/rc184-gaussian-reader-regression-2026-12-29.py "$RC182_PROBE" "$RC183_PROBE"
```

未重编整套应用。只测无相机定尺度旁文件的小型合成模型，未测工程重开、真实训练、渲染、显卡、可见界面、Windows 或物理精度。
