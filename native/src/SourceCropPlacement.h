#pragma once

#include "ModelExport.h"
#include "SceneObject.h"
#include <QJsonArray>
#include <cmath>
#include <limits>
#include <optional>

namespace gsw::crop {

// The source crop preserves file coordinates. A derived layer is rotated and
// scaled about its own loaded bounds, so copying the parent's translation does
// not generally preserve the placement of even a single retained point.
inline std::optional<QList<QVector3D>> tileTranslations(
    const SceneObject &parent, const SceneCoordinate3D &parentPivot, const QJsonArray &tiles) {
  ModelExportOptions linear;
  linear.applyTransform = true;
  linear.transform = {{}, parent.rotation, parent.scale};
  if (!linear.transform.isValid() || !parentPivot.isFinite() || tiles.isEmpty()) return std::nullopt;
  QList<QVector3D> result;
  for (const auto &tile : tiles) {
    // Match PointCloudData::center(): rebase at the first accepted row, then
    // average local float extrema. Neither a grid cell nor a centroid is a pivot.
    const auto bounds = tile.toObject().value("placementBounds").toArray();
    if (bounds.size() != 3) return std::nullopt;
    SceneCoordinateTracker tracker;
    QVector3D local[3];
    for (int i = 0; i < 3; ++i) {
      const auto row = bounds[i].toArray();
      if (row.size() != 3 || !row[0].isDouble() || !row[1].isDouble() || !row[2].isDouble() ||
          !tracker.observeAndMap(row[0].toDouble(), row[1].toDouble(), row[2].toDouble(), local[i]))
        return std::nullopt;
    }
    for (int axis = 0; axis < 3; ++axis)
      if (local[1][axis] > local[0][axis] || local[0][axis] > local[2][axis]) return std::nullopt;
    const auto pivot = tracker.info().globalFromLocal((local[1] + local[2]) * 0.5F);
    // In source units, t_child = t_parent + (R S - I) (childPivot - parentPivot).
    // Subtract the pivots in double before rotating. Never apply the scene unit
    // conversion, scanner pose, or display shift to a translation a second time.
    const SceneCoordinate3D d{pivot.x - parentPivot.x, pivot.y - parentPivot.y, pivot.z - parentPivot.z};
    const auto v = exportPosition(d, linear);
    const double t[]{parent.translation.x() + (v.x - d.x), parent.translation.y() + (v.y - d.y),
                     parent.translation.z() + (v.z - d.z)};
    for (double value : t)
      if (!std::isfinite(value) || std::abs(value) > std::numeric_limits<float>::max()) return std::nullopt;
    result.append(QVector3D(float(t[0]), float(t[1]), float(t[2])));
  }
  return result;
}

} // namespace gsw::crop
