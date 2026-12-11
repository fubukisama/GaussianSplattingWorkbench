// SPDX-License-Identifier: LGPL-2.0-or-later
// Copyright © EDF R&D / TELECOM ParisTech (ENST-TSI)
// Adapted from CloudCompare/CCCoreLib BoundingBoxTpl<T>::contains,
// 38bd1542efa51db7e1afd93c61102a86210e2f1c, include/BoundingBox.h.
// GSW adapts the vector storage to std::array<double, 3>; closed faces unchanged.
#pragma once
#include <array>
namespace gsw::cc_crop {
using Point = std::array<double, 3>;
inline bool contains(const Point &bbMin, const Point &bbMax, const Point &p) {
  return (p[0] >= bbMin[0] && p[0] <= bbMax[0] &&
          p[1] >= bbMin[1] && p[1] <= bbMax[1] &&
          p[2] >= bbMin[2] && p[2] <= bbMax[2]);
}
}
