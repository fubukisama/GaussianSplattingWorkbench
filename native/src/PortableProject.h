#pragma once

#include <QJsonObject>
#include <QFile>
#include <QString>
#include <functional>

namespace gsw::portable {
using Progress = std::function<bool(qint64, qint64)>; // false cancels before publication
bool isFile(const QString &path);
[[nodiscard]] bool supportsFormat(const QString &value);
[[nodiscard]] QString manifestFormat(const QJsonObject &state);
// Older API consumers sometimes explicitly named a JSON manifest "*.gsw".
// Its extension alone is not sufficient to treat it as a portable archive.
inline bool legacyJson(const QString &path) {
  QFile f(path);if(!f.open(QIODevice::ReadOnly))return false;
  auto prefix=f.peek(4096);if(prefix.startsWith("\xEF\xBB\xBF"))prefix.remove(0,3);
  return prefix.trimmed().startsWith('{');
}
QString workingManifest(const QString &root);
// freshRoot, when present, is a newly allocated recovery workspace, never a
// path taken from an archive. The same rebased manifest serves disk and workers.
bool save(const QString &target, const QString &sourceRoot, const QString &oldManifest,
          QJsonObject state, const QString &expectedRevision, const QString &freshRoot,
          QJsonObject *published, QString *error, const Progress &progress = {});
bool open(const QString &file, const QString &freshRoot, QJsonObject *state,
          QString *error, const Progress &progress = {});
bool writeWorking(const QString &root, const QJsonObject &state, QString *error);
} // namespace gsw::portable
