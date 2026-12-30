#pragma once

#include <QDir>
#include <QFileInfo>
#include <QStringList>

namespace gsw::meshTexture {
inline const QStringList &faceUvNames() {
  static const QStringList names{QStringLiteral("texcoord"), QStringLiteral("texcoords"),
      QStringLiteral("texture_uv"), QStringLiteral("texture_coordinates"), QStringLiteral("uv")};
  return names;
}

// Only for UV meshes without an explicit TextureFile. Packaging and preview
// must choose the same sibling, in the same order, including multi-dot stems.
inline QString implicitPath(const QFileInfo &model) {
  const QDir dir = model.absoluteDir();
  const QString stem = model.completeBaseName();
  for (const char *ext : {".jpg", ".jpeg", ".png", ".tif", ".tiff", ".bmp", ".webp", ".ppm"}) {
    const QFileInfo image(dir.filePath(stem + QString::fromLatin1(ext)));
    if (image.isFile()) return QDir::cleanPath(image.absoluteFilePath());
  }
  return {};
}
} // namespace gsw::meshTexture
