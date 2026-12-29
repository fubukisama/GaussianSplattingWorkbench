// Synthetic LAS/LAZ guard probe. Link in place of WorkspaceDocumentTests.cpp
// with the gsw_native_tests target's CMake definitions and objects.
#include "LasPointIO.h"
#include "ModelExport.h"
#include "WorkspaceDocument.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

namespace {
QByteArray readFile(const QString &path) {
  QFile f(path);
  return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
QByteArray digest(const QByteArray &data) {
  return QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex();
}
bool writeNew(const QString &path, const QByteArray &data) {
  QFile f(path);
  return f.open(QIODevice::WriteOnly | QIODevice::NewOnly) &&
         f.write(data) == data.size() && f.flush();
}
#define REQUIRE(expr) do { if (!(expr)) { qCritical() << __LINE__ << #expr; return false; } } while (false)

bool run(gsw::ModelExportFormat format) {
  QTemporaryDir dir;
  REQUIRE(dir.isValid());
  const QString ext = format == gsw::ModelExportFormat::Las ? "las" : "laz";
  const QByteArray prefix =
      "ply\nformat ascii 1.0\nelement vertex 3\nproperty double x\nproperty double y\n"
      "property double z\nproperty ushort intensity\nproperty uchar intensity_valid\n"
      "end_header\n1 2 3 0 1\n-1 4 5 65535 1\n3 1 -2 31 ";
  const QByteArray good = prefix + "1\n", missing = prefix + "0\n";
  const auto src = dir.filePath("valid.ply"), bad = dir.filePath("missing.ply");
  REQUIRE(writeNew(src, good) && writeNew(bad, missing));
  gsw::ModelExportOptions o;
  o.format = format;
  o.sourcePath = src;
  o.destinationPath = dir.filePath("cloud." + ext);
  const auto first = gsw::exportModelFile(o);
  REQUIRE(first.success && !first.cancelled && first.error.isEmpty());
  const auto original = readFile(o.destinationPath);
  REQUIRE(original.startsWith("LASF"));

  o.sourcePath = bad;
  const auto refused = gsw::exportModelFile(o);
  REQUIRE(!refused.success && !refused.cancelled &&
          refused.error.contains(QStringLiteral("LAS 无法无损表示")));
  REQUIRE(readFile(o.destinationPath) == original);
  o.sourcePath = src;
  o.progress = [](int percent) { return percent >= 25; };
  const auto cancelled = gsw::exportModelFile(o);
  REQUIRE(!cancelled.success && cancelled.cancelled && readFile(o.destinationPath) == original);
  o.progress = {};
  REQUIRE(gsw::exportModelFile(o).success && readFile(o.destinationPath) == original);

  gsw::WorkspaceDocument doc;
  QString error;
  REQUIRE(QDir(dir.path()).mkdir("project"));
  REQUIRE(doc.createUntitled(dir.filePath("project"), "Probe", &error));
  REQUIRE(doc.setScenePath(src, &error));
  const auto imported = gsw::lidar::importCloud(o.destinationPath, doc.rootPath());
  REQUIRE(imported.ok && imported.stage && imported.metadata["pointCount"].toInteger() == 3);
  const auto work = readFile(imported.path);
  REQUIRE(!work.isEmpty());
  const auto previous = doc.sceneCollectionJson();
  const auto id = doc.activeSceneId();
  int changes = 0;
  QObject::connect(&doc, &gsw::WorkspaceDocument::changed, [&] { ++changes; });
  auto mismatch = imported.metadata;
  mismatch["pointCount"] = 4;
  QString empty, existing = "prior diagnostic";
  for (QString *out : {static_cast<QString *>(nullptr), &empty, &existing}) {
    REQUIRE(!doc.adoptLasPointCloud(imported.path, mismatch, false, true, out));
    REQUIRE(changes == 0 && doc.activeSceneId() == id && doc.sceneCollectionJson() == previous);
  }
  REQUIRE(empty.contains(QStringLiteral("无法校验 LAS/LAZ")) && existing == "prior diagnostic");
  REQUIRE(doc.adoptLasPointCloud(imported.path, imported.metadata, false, true, &error));
  REQUIRE(changes == 1 && doc.activeSceneId() != id && doc.sceneObjects().size() == 1);
  REQUIRE(doc.sceneObjects().first().lasCloud == imported.metadata);
  REQUIRE(readFile(src) == good && readFile(bad) == missing && readFile(imported.path) == work);
  REQUIRE(readFile(o.destinationPath) == original &&
          readFile(gsw::lidar::companion(imported.path)) == original);
  qInfo().noquote() << ext << "OK" << digest(original) << digest(work);
  return true;
}
} // namespace

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  return run(gsw::ModelExportFormat::Las) && run(gsw::ModelExportFormat::Laz) ? 0 : 1;
}
