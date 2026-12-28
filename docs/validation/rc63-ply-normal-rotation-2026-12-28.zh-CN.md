# RC63 候选验证 · PLY 旋转后的顶点和面法线

2026-12-28 · 基于 [RC62 `682e8386`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/682e83863c9ed8a8ce1d01298c4417940a4faa44) · Linux CPU 合成数据

**旧导出可能已经旋转了几何，法线却还指向原来的方向。** 若旧模型包含 `NX/NY/NZ` 等字段，并且导出时使用过旋转，请保留现有结果，从原始模型按相同变换另存一份。仅用 `preserve` 再次保存旧结果无法恢复漏掉的旋转。模型定尺度版本可先核对 `source/original.ply` 与版本记录中的源摘要。

## 复现

[原生读取器](../../native/src/PlyPointCloudLoader.cpp)的 `visitSourceGeometry` 用 `findProperty` 忽略大小写查找顶点法线。[记录坐标导出](../../native/backend/camera_scale_export.py)和[模型定尺度](../../native/backend/model_scale_version.py)原来只按小写字段取法线。大写三元组被当作无关属性，部分小写的完整三元组则会报缺少字段。

取训练坐标 `(6,-4,3) (10,-4,3) (10,-4,7) (6,-4,7)`，面为 `[0,2,1]`、`[0,3,2]`。顶点和面法线都是 `(0,1,0)`。顶点标签为 301 至 304，材质索引为 513 和 514。

- [桌面导出调用的命令](../../native/src/ModelExport.cpp)使用 `python3 -B -m native.backend.camera_scale_export`，指定 `--coordinates metric --deleted-vertex-count 4`，通过 `--deleted-indices` 传入内容为 `[1]` 的 JSON 文件。配套记录给出的米制换算为 `((y+6)/2,(10-x)/2,(z-3)/2)`。剩余面应为 `[0,2,1]`，材质为 514，按面绕序叉乘得到单位法线 `(1,0,0)`。再以 `preserve` 输出到另一文件。
- 对同字节的源 PLY 单独调用[定尺度命令](../../native/worker/scale_constraints.py)的 `inspect` 和 `create-version`，沿用测试中的四个合成控制点，变换为 `(10-2y,20+2x,30+2z)`。不裁剪，法线应为 `(-1,0,0)`。两条路径都独立核对坐标和相应法线。

| 对照 | RC62 | 本候选 |
| --- | --- | --- |
| 大写法线，ASCII 和小端二进制各含网格、自动识别网格和普通点云 | 两个命令各 6/6 写出成功，法线各 0/6 正确。记录坐标再次保存仍为 0/6 | 两个命令各 6/6 正确，记录坐标再次保存 6/6 正确 |
| 小端网格 `nx/NY/Nz` | 两个命令均误报字段不全 | 两个命令和记录坐标再次保存均正确 |
| 顶点或面同时有 `nx` 和 `NX`，其他轴齐全 | 两个命令各 2/2 继续写出 | 两个命令各 2/2 拒绝歧义旋转，未留下目标 |
| 全小写网格 | 两个命令及再次保存均正确 | 同样正确，裁剪 PLY、两份配套 JSON 和定尺度 PLY 的 SHA-256 均与 RC62 相同 |

检查了保留顶点的标签、面索引及列表类型、保留面的 UV 和材质索引、输出模型摘要、定尺度归档原件。每组输入 PLY 和原坐标记录的 SHA-256 在调用前后相同。新代码按轴名匹配，保留字段拼写，沿用两条路径各自的数值类型规则。旋转时若同一轴有多个候选，沿用方向字段错误码。无需旋转时仍可按原规则保存。开发中发现直接扩大字段匹配会阻止原来可原样复制的大写整数属性，最终版保留该复制行为。记录坐标导出不把整数属性强行转为可旋转的浮点法线。

## 复跑

```sh
python3 -B -m unittest -v native.backend.tests.test_recorded_ply_export native.backend.tests.test_model_scale_version
```

Python 3.12.16、NumPy 2.3.5、plyfile 1.0.3。新增六项在 RC62 上通过 1 项、断言失败 4 项、抛出字段错误 1 项。本候选的[记录坐标测试](../../native/backend/tests/test_recorded_ply_export.py) 25/25、[模型定尺度测试](../../native/backend/tests/test_model_scale_version.py) 29/29 通过，已包含新增六项。上表的命令对照单独统计。重名失败后分别用原目标名重试保留坐标和仅缩放，均保留重名字段。

本次只验证这两个后端入口。未实测 Windows、GUI、GPU、完整构建、实景模型、渲染效果或物理精度。未更改控制点求解、批次准备、检查点校验或旧文件。未发布或安装。
