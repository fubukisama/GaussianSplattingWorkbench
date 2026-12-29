// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QThread>

namespace gsw::fixture {
// Only the isolated application's observation marker, never a release
// pointer. Do not rerun a launch or report success from an earlier phase.
template<class Pause>
bool marker(const QString &path, const QJsonObject &record, QJsonObject *diagnostic, Pause pause) {
  const auto bytes = QJsonDocument(record).toJson(QJsonDocument::Compact);
  for (unsigned attempt = 0;; ++attempt) {
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    const bool opened = file.open(QIODevice::WriteOnly);
    const qint64 written = opened ? file.write(bytes) : -1;
    const bool committed = written == bytes.size() && file.commit();
    if (diagnostic) {
      diagnostic->insert(QStringLiteral("opened"), opened);
      diagnostic->insert(QStringLiteral("writtenBytes"), double(written));
      diagnostic->insert(QStringLiteral("committed"), committed);
      diagnostic->insert(QStringLiteral("fileError"), int(file.error()));
      diagnostic->insert(QStringLiteral("renameRetries"), int(attempt));
    }
    if (committed || written != bytes.size() || file.error() != QFileDevice::RenameError ||
        attempt >= 6) return committed;
    pause(16U << attempt);
  }
}

inline bool marker(const QString &path, const QJsonObject &record, QJsonObject *diagnostic = nullptr) {
  return marker(path, record, diagnostic, [](unsigned ms) { QThread::msleep(ms); });
}
} // namespace gsw::fixture
