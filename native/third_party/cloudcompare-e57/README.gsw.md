# CloudCompare E57 scan subset

Upstream: CloudCompare 2.13.2, commit
`49dbbb662f296c7780aae717897c85b3cb3764ed`,
[qE57IO/src/E57Filter.cpp](https://github.com/CloudCompare/CloudCompare/blob/49dbbb662f296c7780aae717897c85b3cb3764ed/plugins/core/IO/qE57IO/src/E57Filter.cpp)
(Git blob `ca4bdb04135683246c068a5cb53b2d6a5819a36a`). Copyright EDF R&D /
TELECOM ParisTech (ENST-TSI); GPL-2.0-or-later. Distributed as part of the
GPL-3.0-or-later desktop program; see the accompanying COPYING.

`ScanFields.h` adapts GetPoseInformation and the LoadScan spherical-coordinate and
per-field validity branches. The adapter replaces ccGLMatrix/ccPointCloud with
double-precision file-frame coordinates, retains the original pose separately,
and rejects invalid declared rotations rather than silently dropping them.
libE57Format handles the on-disk XML, checked pages and compressed vectors.
No CloudCompare installation, plugin discovery or training Python is used.
