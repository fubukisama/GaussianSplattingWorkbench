#pragma once

#include <QBitArray>
#include <QQuaternion>
#include <QJsonObject>
#include <QString>
#include <QVector3D>

namespace gsw {

// Persisted, independent source objects. Translation uses source units, not a
// loader's temporary display shift; importing never rewrites the source file.
struct SceneObject final {
  QString id;
  QString path;
  QVector3D translation;
  QQuaternion rotation;
  QVector3D scale{1, 1, 1};
  qint64 vertexCount = 0;
  // Display-only project state. Hiding never removes or rewrites source data.
  bool visible = true;
  // Original scanner pose is independent of the editable object TRS; the PLY
  // already contains file-frame coordinates. Never apply the E57 pose twice.
  QJsonObject e57Station;
  bool intensityView = false;
  QJsonObject textCloud;
  QJsonObject lasCloud;
  // Optional project-saved crop, bound to this file's exact vertex order.
  QString pointEditKey;
  QBitArray savedDeletion;
  // Optional identity of this layer's working copy. Never derive it on reopen.
  QString e57PlySha256;
  [[nodiscard]] bool hasPointIntensity() const {
    return e57Station.value("hasIntensity").toBool() || textCloud.value("hasIntensity").toBool() || lasCloud.value("hasIntensity").toBool();
  }
};

} // namespace gsw
