# RC48 生成网格 OBJ 的相对索引与分组

2026-12-27 · [RC48 `bec24667a92107fa0fdb691f66d7b4a5e6656959`](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/bec24667a92107fa0fdb691f66d7b4a5e6656959) · [复跑脚本](rc48-obj-encoding-2026-12-27.py) · [逐例结果及 SHA-256](rc48-obj-encoding-2026-12-27.json)

**两面墙、四个三角形。** 8 份带漫反射贴图和 UV 的 OBJ 经实际网格工作进程处理，几何 PLY、材质预览 PLY、PNG 图集三项分别逐字节相同。另一份合法的 `v//vn` 文件没有 UV，工作进程明确拒绝材质预览，保留已验证几何及纹理包。9 例均符合[现有支持范围](../MESH_GENERATION.md)，未修改产品或既有数据。

## 为什么在面之间继续声明顶点

[RC42 计数保护及角点测试](rc42-material-mapping-2026-12-27.zh-CN.md)覆盖了漏读记录、负索引、同名贴图和 UV 接缝。这里检查相对索引在三个表长度不同、并且后续还有新记录时的含义。按面出现的顺序，已声明的顶点、UV、法线数量依次为 `(3,4,1)`、`(4,6,2)`、`(6,9,2)`、`(6,10,2)`。第一面的第一个角 `1/3/1` 可写成 `-3/-2/-1`。第二面继续使用第一条法线时已需写为 `-2`。物体、分组和平滑组切换不会重置这些编号。

| 合成文件 | 数量 | 结果 |
| --- | ---: | --- |
| 全部表先写、正索引、无分组 | 1 | 成功，作为输出对照 |
| 穿插声明，按墙面切换 `o`、`g`、`s` 和材质 | 6 | 全正、只将 v 或 vt 或 vn 改为相对索引、全负、分量混用正负均成功 |
| `v/vt`，全负索引，省略法线 | 1 | 成功，逐角贴图与对照相同 |
| `v//vn`，全负索引，省略 UV | 1 | `texture_preview` 失败，提示 `Every OBJ face corner must have a vertex and UV index`，无预览和完成事件 |

- 9/9 文件的源 OBJ 摘要互不相同。源目录和合成模型输入的文件哈希在每次处理前后保持一致。9 份收集后的 OBJ 仅重写材质库引用行，其他记录逐行相同。逐文件比较 ZIP 内容和收集目录。
- 9 份几何输出共核对 54 个顶点及 36 个三角面的索引顺序。数值选用可精确存储的小整数。OBJ 不提供本次测试可用的长度单位，未推断单位或应用比例。
- 8 份预览共检查 96/96 个面角。按预先手算的两张 4 × 4 图片像素位置，逐角检查图集像素中心和颜色。图集哈希一致也无法单独证明映射正确，因此同时核对预览 PLY 的每一个顶点和有序面。
- 含法线的 8 份收集后 OBJ 共 96/96 个法线引用与预期一致，包括无 UV 的一例。保留法线、物体、组和平滑组记录请使用原 OBJ 或收集后的 OBJ。几何 PLY 只有 XYZ 和面索引，材质预览 PLY 另含逐角 UV。未把法线或分组写入 PLY，也未判断视觉光照。

## 路径与复跑

复用 [RC42 的合成生成后端](rc42-material-mapping-2026-12-27.py)，调用 [mesh_generation.run](../../native/worker/mesh_generation.py)。实际执行输入检查、[纹理包收集与几何转换](../../native/backend/compute.py)、[计数保护和材质预览](../../native/worker/mesh_material_preview.py)及结果写入。计数保护保持启用。另选既有 5 项测试，5/5 通过，包括漏面时阻止几何发布。

在仓库根目录运行。Linux CPU，Python 3.12.16、NumPy 2.3.5、Pillow 13.0.0、plyfile 1.0.3。脚本比较同一环境内的输出，未固定跨库版本 PNG 编码。

```sh
python3 -B docs/validation/rc48-obj-encoding-2026-12-27.py
python3 -B -m unittest \
  native.worker.test_mesh_generation.MeshJobTests.test_sugar_rejects_lost_obj_triangle_before_publishing_geometry \
  native.worker.test_mesh_material_preview.MaterialPreviewTests.test_negative_obj_indices \
  native.worker.test_mesh_material_preview.MaterialPreviewTests.test_forward_positive_vertex_and_uv_indices \
  native.worker.test_mesh_material_preview.MaterialPreviewTests.test_per_corner_uv_seam_not_welded \
  native.backend.tests.test_texture_collection.TextureCollectionTests.test_sugar_preserves_multi_material_maps_source_and_geometry
```

仅限工作进程中已生成的普通不透明漫反射三角 OBJ。未验证任意 OBJ 直接导入、OBJ 直接评价或定尺度。环境缺少 trimesh，未验证可选 GLB。未执行外部 SuGaR、OpenMVS、真实模型、训练、桌面、Windows、GPU、安装或发布，沿用 [RC47 限制](rc47-2026-12-27.zh-CN.md)。
