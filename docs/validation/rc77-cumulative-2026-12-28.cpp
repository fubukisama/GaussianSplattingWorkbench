// Four explicit mappings of one synthetic nine-column sample, each in a fresh project.
// This test takes its inputs from rc77-cumulative-2026-12-28.py only.
#include "TextPointImport.h"
#include "WorkspaceDocument.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <cstdio>

using namespace gsw;

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  if (argc != 3) return 2;
  const QString mode = app.arguments()[1];
  if (mode != "off" && mode != "color" && mode != "intensity" && mode != "both") return 2;
  const QDir dir(app.arguments()[2]);
  const auto source = dir.filePath("source.csv");
  const auto manifest = dir.filePath("attributes.gsw");
  const auto root = WorkspaceDocument::projectDataRootForFile(manifest);
  WorkspaceDocument doc;
  QString error;
  if (!QFile::exists(source) || QFile::exists(manifest) || !dir.mkdir(root) ||
      !doc.create(root, &error)) return 3;

  const auto preview = textpoints::inspect(source);
  auto map = preview.suggested;
  if (!preview.error.isEmpty() || preview.width != 9 || map.colorValidityColumn != -1 ||
      map.intensityValidityColumn != -1 || map.col[6] != -1) return 4;
  map.col[6] = 6;
  if (mode == "intensity" || mode == "both") map.intensityValidityColumn = 7;
  if (mode == "color" || mode == "both") map.colorValidityColumn = 8;
  if (!textpoints::mappingError(preview, map).isEmpty()) return 5;

  auto conflict = map;
  conflict.intensityValidityColumn = conflict.colorValidityColumn = 8;
  const auto refused = textpoints::convert(preview, conflict, root);
  if (refused.stage || !refused.path.isEmpty() || refused.error.isEmpty() || refused.cancelled) return 6;
  const auto cancelled = textpoints::convert(preview, map, root, [](int pc) {return pc < 100;});
  if (cancelled.stage || !cancelled.path.isEmpty() || !cancelled.cancelled ||
      !doc.sceneObjects().isEmpty() || !QDir(root).entryList(
          QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden).isEmpty()) return 7;
  const auto result = textpoints::convert(preview, map, root);
  if (!result.stage || !doc.adoptTextPointCloud(result.path, result.metadata, false, true, &error) ||
      !doc.setPointIntensityView(doc.activeSceneId(), true) || !doc.saveManifest(manifest, &error)) {
    std::fprintf(stderr, "%s\n", qPrintable(result.error + error));
    return 8;
  }
  result.stage->setAutoRemove(false);
  if (doc.sceneObjects().size() != 1) return 9;
  const auto layer = doc.sceneObjects().first();
  const QJsonObject row{{"id",layer.id},{"path",layer.path},{"metadata",layer.textCloud},
                        {"view",layer.intensityView},{"available",layer.hasPointIntensity()}};
  std::puts(QJsonDocument(row).toJson(QJsonDocument::Compact).constData());
  return 0;
}
