// SPDX-License-Identifier: MIT
#pragma once

#include "PlyPointCloudLoader.h"
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <cstdio>
#include <optional>

namespace gsw {

// Handle this explicit, standalone source operation before any window opens.
// Never load a workspace, a saved mask or a training observation here.
inline std::optional<int> tryPointCacheRefreshCommand(int &argc, char **argv) {
  if (argc < 2 || QByteArrayView(argv[1]) != "--rebuild-point-cache")
    return std::nullopt;
  QCoreApplication app(argc, argv);
  const auto args = app.arguments();
  const auto reply = [](int code, const QJsonObject &object) {
    QFile output;
    if (output.open(stdout, QIODevice::WriteOnly))
      output.write(QJsonDocument(object).toJson(QJsonDocument::Compact) + '\n');
    return code;
  };
  if ((args.size() != 3 && args.size() != 5) ||
      (args.size() == 5 && (args[3] != "--cancel-file" || args[4].isEmpty())))
    return reply(2, {{"status", "invalid_arguments"}});
  const QFileInfo input(args[2]);
  if (!input.isFile() || input.suffix().compare(QStringLiteral("ply"), Qt::CaseInsensitive))
    return reply(2, {{"status", "expected_ply_file"}});

  LoaderResourcePolicy policy;
  policy.pointCacheRefresh.emplace();
  if (args.size() == 5) {
    policy.pointCacheRefresh->cancelled = [path = args[4]] { return QFileInfo::exists(path); };
    if (policy.pointCacheRefresh->cancelled()) return reply(3, {{"status", "cancelled"}});
  }
  using Loader = PlyPointCloudLoader;
  const auto cloud = Loader::load(input.absoluteFilePath(),
      Loader::DefaultMaximumPreviewPoints, Loader::DefaultMaximumEditablePoints,
      Loader::DefaultMaximumResidentMeshVertices, Loader::DefaultMaximumResidentMeshFaces,
      Loader::DefaultMaximumResidentMeshBytes, policy);
  if (cloud.error == QStringLiteral("point_cache_refresh_cancelled"))
    return reply(3, {{"status", "cancelled"}});
  if (!cloud.isValid() || !cloud.previewOnly || !cloud.pointCache.isValid())
    return reply(1, {{"status", "failed"}, {"error", cloud.error}});
  return reply(0, {{"status", "rebuilt"}, {"source", cloud.pointCache.sourcePath},
                   {"points", cloud.pointCache.fullPointCount},
                   {"coordinates", sceneCoordinateInfoToJson(cloud.coordinates)}});
}

} // namespace gsw
