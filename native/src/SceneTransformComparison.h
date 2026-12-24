#pragma once

#include <QQuaternion>
#include <QVector3D>
#include <algorithm>
#include <cmath>

namespace gsw {

// Compare normalized edit values consistently at preview, undo and document
// boundaries. A large offset or stretch on X must not hide an edit on Y.
[[nodiscard]] inline bool sameSceneTransform(
    const QVector3D &positionA, const QQuaternion &rotationA, const QVector3D &scaleA,
    const QVector3D &positionB, const QQuaternion &rotationB, const QVector3D &scaleB) {
  constexpr float epsilon = 1.0e-6F;
  if ((positionA - positionB).lengthSquared() > epsilon * epsilon)
    return false;

  // The dot product rounds to one for fine rotations. Compare quaternion
  // components directly, allowing either sign for the same orientation.
  if (std::min((rotationA - rotationB).lengthSquared(),
               (rotationA + rotationB).lengthSquared()) > epsilon * epsilon)
    return false;

  for (int i = 0; i < 3; ++i) {
    const float magnitude = std::max({1.0F, std::abs(scaleA[i]), std::abs(scaleB[i])});
    if (std::abs(scaleA[i] - scaleB[i]) > epsilon * magnitude)
      return false;
  }
  return true;
}

} // namespace gsw
