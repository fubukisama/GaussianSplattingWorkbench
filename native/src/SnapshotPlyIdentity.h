#pragma once

#include <QJsonObject>
#include <QString>

namespace gsw::snapshotPly {

// Optional history metadata. Never part of a live project manifest.
inline constexpr auto key = "snapshotPlyIdentity";
bool verify(const QJsonObject &state, const QString &root, QString *error);
QString notice(const QJsonObject &state, bool *unpackagedModel = nullptr);

} // namespace gsw::snapshotPly

namespace gsw::portable {
// Selection only. The root must come from the live package session.
QString snapshotSelectionNotice(const QJsonObject &state, const QString &root);
} // namespace gsw::portable
