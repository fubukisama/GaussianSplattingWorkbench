# CloudCompare source used by full-resolution survey cropping

`ClosedBox.h` adapts the actual inclusive point/box predicate from
[CCCoreLib BoundingBox.h](https://github.com/CloudCompare/CCCoreLib/blob/38bd1542efa51db7e1afd93c61102a86210e2f1c/include/BoundingBox.h)
at commit `38bd1542efa51db7e1afd93c61102a86210e2f1c`, not the desktop clipping widget. Original copyright:
EDF R&D / TELECOM ParisTech (ENST-TSI), LGPL-2.0-or-later. See LICENSE.txt.
The local changes use doubles with std::array instead of Vector3Tpl<T>. GSW
owns the source readers, bounded disk partitioning, half-open **internal**
grid faces, transactional output, and Qt workbench integration.

CloudCompare's [repeated slice implementation](https://github.com/CloudCompare/CloudCompare/blob/8836ceff4e7359da19a81a72f006affdeb25304e/qCC/ccClippingBoxTool.cpp)
collects indices in per-slice ReferenceCloud instances. GSW does not copy that
in-memory partitioning; it streams retained record bytes to bounded disk buckets.
