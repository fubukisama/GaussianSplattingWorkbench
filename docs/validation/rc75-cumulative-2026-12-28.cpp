// No GUI. Use only with fresh synthetic projects produced by the matching Python driver.
#include "ModelExport.h"
#include "PlyPointCloudLoader.h"
#include "WorkspaceDocument.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QJsonDocument>
#include <cstdio>

using namespace gsw;

static QByteArray digest(const QString &path) {
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly)) return {};
  return QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256).toHex();
}

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  if (argc != 4) return 2;
  const auto mode = app.arguments()[1], src = app.arguments()[2], dest = app.arguments()[3];
  if (!QFile::exists(src) || QFile::exists(dest)) return 2;
  auto fail = [](const QString &error) {
    std::fprintf(stderr, "%s\n", qPrintable(error));
    return 3;
  };
  WorkspaceDocument doc;
  QJsonObject report;
  QString model = src, error;
  if (mode == "save-as" || mode == "reopen") {
    if (!doc.load(src, &error) || doc.sceneObjects().size() != 1) return fail(error);
    const auto item = doc.sceneObjects().first();
    model = item.path;
    report = {{"id",item.id},{"metadata",item.textCloud},{"available",item.hasPointIntensity()},
              {"view",item.intensityView},{"points",item.vertexCount}};
  } else if (mode != "millimetres-to-metres") {
    return 2;
  }
  const auto hash = digest(model);
  if (hash.isEmpty()) return 3;
  report["model_sha256"] = QString::fromLatin1(hash);
  if (mode == "save-as") {
    if (!doc.save(dest, &error)) return fail(error);
  } else {
    ModelExportOptions options;
    options.sourcePath = model;
    options.destinationPath = dest;
    options.format = ModelExportFormat::Ply;
    if (mode == "millimetres-to-metres") {
      const auto data = PlyPointCloudLoader::load(model);
      if (!data.isValid() || sceneMetresPerCoordinate(data.coordinates).value_or(0) != .001) return 4;
      options.coordinates = data.coordinates;
      options.applyTransform = true;
      options.sceneUnitScale = .001;
      options.sceneUnit = SceneLengthUnit::Metres;
      options.sceneUnitDeclared = true;
    }
    const auto result = PlyPointCloudLoader::exportSourcePly(options);
    if (!result.success || result.cancelled) return fail(result.error);
    const auto check = PlyPointCloudLoader::load(dest);
    const double unit = mode == "reopen" ? .001 : 1.;
    if (!check.isValid() || sceneMetresPerCoordinate(check.coordinates).value_or(0) != unit ||
        digest(model) != hash) return 5;
  }
  std::puts(QJsonDocument(report).toJson(QJsonDocument::Compact).constData());
  return 0;
}
