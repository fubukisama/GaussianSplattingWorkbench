#pragma once

#include <QJsonObject>
#include <QString>

namespace gsw::snapshotPly {

// Optional history metadata. Never part of a live project manifest.
inline constexpr auto key = "snapshotPlyIdentity";
bool verify(const QJsonObject &state, const QString &root, QString *error);
QString notice(const QJsonObject &state);

} // namespace gsw::snapshotPly
