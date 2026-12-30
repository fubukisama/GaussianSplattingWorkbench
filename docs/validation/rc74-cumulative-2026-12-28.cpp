// Synthetic Linux CPU validation. Use only with the companion script and fresh directories.
#include "PtxImport.h"
#include "TextPointImport.h"
#include "WorkspaceDocument.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <cstdio>

using namespace gsw;

static QString digest(const QString &path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) return {};
  return QString::fromLatin1(QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256).toHex());
}

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  if (argc != 4) return 2;
  const QString mode = app.arguments()[1], path = app.arguments()[2], target = app.arguments()[3];
  if (mode == "inspect") {
    const auto p = textpoints::inspect(path);
    if (!p.error.isEmpty() || p.lineNumbers.isEmpty()) return 3;
    const auto r = textpoints::convert(p, p.suggested, target);
    const QJsonObject result{{"header",p.headerLine},{"first",p.lineNumbers.first()},
      {"mapping_ok",textpoints::mappingError(p,p.suggested).isEmpty()},
      {"line_one",r.error.contains("1")},{"cancelled",r.cancelled},
      {"published",bool(r.stage) || !r.path.isEmpty()},{"count",r.metadata["pointCount"].toInteger()}};
    std::puts(QJsonDocument(result).toJson(QJsonDocument::Compact).constData());
    return 0;
  }
  QString error;
  auto fail = [&](const char *stage) {
    std::fprintf(stderr,"%s: %s\n",stage,qPrintable(error));
    return 4;
  };
  WorkspaceDocument doc;
  if (mode == "write") {
    const QDir source(path);
    const auto root = target + ".working";
    if (QFile::exists(target) || !QDir().mkdir(root) || !doc.create(root,&error)) return fail("create");
    for (const QString &name : QStringList{"cloud.csv","station.ptx","points.xyz","axes.csv"}) {
      const auto input = source.filePath(name);
      if (name == "station.ptx") {
        auto result = ptx::readCyclone(input,root);
        if (!result.stage || !doc.adoptPtxStations(result.layers,true,true,&error)) return fail("ptx");
        result.stage->setAutoRemove(false);
        continue;
      }
      textpoints::Options options;
      if (name == "axes.csv") options.header = textpoints::Header::First;
      const auto p = textpoints::inspect(input,options);
      if (!p.error.isEmpty() || (name == "points.xyz" && (!p.standard || p.headerLine)) ||
          (name == "axes.csv" && p.headerLine != 1)) return fail("header");
      const auto r = textpoints::convert(p,p.suggested,root);
      if (!r.stage || !doc.adoptTextPointCloud(r.path,r.metadata,true,true,&error)) return fail("text");
      r.stage->setAutoRemove(false);
    }
  } else if (mode != "read" || !doc.load(target,&error) || doc.isModified()) {
    return fail("load");
  }
  const auto layers = doc.sceneObjects();
  if (layers.size() != 4) return fail("count");
  QJsonArray rows;
  for (const auto &obj : layers) {
    const auto hash = digest(obj.path);
    if (hash.isEmpty()) return fail("layer");
    rows.append(QJsonObject{{"sha256",hash},{"id",obj.id},{"text",obj.textCloud},
      {"intensityView",obj.intensityView},{"points",obj.vertexCount}});
  }
  if (mode == "write" && !doc.save(target,&error)) return fail("save");
  std::puts(QJsonDocument(rows).toJson(QJsonDocument::Compact).constData());
  return 0;
}
