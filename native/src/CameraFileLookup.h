#pragma once

#include <QByteArrayView>
#include <QDir>
#include <QFileInfo>
#include <QString>

namespace gsw {

// These are the three frames written by camera_scale_export. A marker means
// the binding is required. It never establishes a unit or verifies a camera.
inline bool isRecordedCameraFrameComment(QByteArrayView line) {
  line = line.trimmed();
  return line == "comment gsw_coordinate_frame source" ||
         line == "comment gsw_coordinate_frame canonical" ||
         line == "comment gsw_coordinate_frame training";
}

// Unbound training outputs may share cameras.json with an ancestor. Use
// exactly the same search for display and packaging. A recovery or package
// root can supply its own cameras, but its parent belongs to the host PC.
inline QString legacyCameraFileForScene(const QString &scenePath) {
  if (scenePath.trimmed().isEmpty()) return {};
  const QFileInfo scene(scenePath);
  QDir directory = scene.isDir() ? QDir(scene.absoluteFilePath()) : scene.absoluteDir();
  constexpr int maximumAncestorDepth = 8;
  for (int depth = 0; depth <= maximumAncestorDepth; ++depth) {
    const QString candidate = directory.filePath(QStringLiteral("cameras.json"));
    if (QFileInfo::exists(candidate))
      return QDir::cleanPath(QFileInfo(candidate).absoluteFilePath());
    if (directory.exists(QStringLiteral(".gsw-working.gsw.json")) ||
        directory.exists(QStringLiteral(".gsw/recovery-state.json"))) break;
    if (!directory.cdUp()) break;
  }
  return {};
}

} // namespace gsw
