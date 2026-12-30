// RC183 synthetic readback. Link as the entry unit of the gsw_native_tests source set.
#include "PlyPointCloudLoader.h"
#include "WorkspaceDocument.h"
#include "ModelExport.h"
#include <QFileInfo>
#include <QTranslator>
#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <cstdio>

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  if (argc != 4) return 4;
  QTranslator translator;
  if (!translator.load(app.arguments().at(2)) || !app.installTranslator(&translator)) return 5;
  const auto path = app.arguments().at(1);
  QString headerError, importError, visitorError;
  const auto header = gsw::WorkspaceDocument::inspectPly(path, &headerError);
  const auto check = gsw::WorkspaceDocument::inspectPlyForImport(path, &importError);
  const auto cloud = gsw::PlyPointCloudLoader::load(path);
  gsw::PlyGeometryVisitor visitor;
  qint64 accepted = 0;
  visitor.vertex = [&](qint64, const gsw::PlySourceVertex &) { ++accepted; return true; };
  const bool visited = gsw::PlyPointCloudLoader::visitSourceGeometry(path, visitor, visitorError);
  gsw::ModelExportOptions options;
  options.sourcePath = path;
  options.format = gsw::ModelExportFormat::Csv;
  options.destinationPath = app.arguments().at(3);
  if (QFileInfo::exists(options.destinationPath)) return 6;
  const auto csv = gsw::exportModelFile(options);
  const QJsonObject result{{"header", header.valid}, {"format", header.format}, {"count", header.vertexCount},
                           {"headerError", headerError}, {"importCheck", check.valid}, {"importError", importError},
                           {"loaded", cloud.isValid()}, {"preview", cloud.vertices.size()}, {"loadError", cloud.error},
                           {"csv", csv.success}, {"csvError", csv.error},
                           {"visited", visited}, {"accepted", accepted}, {"visitorError", visitorError}};
  std::puts(QJsonDocument(result).toJson(QJsonDocument::Compact).constData());
}
