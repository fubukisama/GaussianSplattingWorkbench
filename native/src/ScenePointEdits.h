#pragma once

#include <QBitArray>
#include <QString>

namespace gsw {

// Ephemeral view of a loaded source. Never transfer task preview indices to a
// persistent scene or apply them to a different revision of the source file.
struct ScenePointEditSnapshot {
  QString id;
  QString source;
  QBitArray deleted;
  qint64 sourceSize = -1;
  qint64 sourceModified = -1;
};

namespace pointEdits {
[[nodiscard]] bool isKey(const QString &key);
// Source identity from a verified immutable mask record; compare while streaming.
QString boundSourceSha256(const QString &root,const QString &key,qint64 vertexCount);
// A key is the SHA-256 of the immutable record, not a user-supplied path.
[[nodiscard]] QString relativeFile(const QString &key);
bool write(const QString &root, const ScenePointEditSnapshot &snapshot,
           QString *key, QString *error);
bool read(const QString &root, const QString &key, const QString &source,
          qint64 vertexCount, QBitArray *deleted, QString *error);
} // namespace pointEdits
} // namespace gsw
