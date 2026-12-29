// RC131. Pump A test data © 2008 Carnahan-Proctor and Cross, Inc.
// https://e57-3d-imgfmt.sourceforge.net/data.html sections 2-4 and 17. No scan included.
// Linux QA helper for the matching Python driver. No GUI or rendering.
#include "E57Import.h"
#include "SourceCloudCrop.h"
#include "WorkspaceDocument.h"
#include <E57Format.h>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <array>
#include <bit>
#include <cstdio>
#include <stdexcept>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace {
void check(bool ok, const char *what) {
  if (!ok) throw std::runtime_error(what);
}
QByteArray digest(const QString &path) {
  QFile f(path);
  QCryptographicHash h(QCryptographicHash::Sha256);
  check(f.open(QFile::ReadOnly) && h.addData(&f), "hash read");
  return h.result().toHex();
}
void checkE57(const QString &path) {
  const auto h = digest(path);
  check(h == "cb062c6630033a654745c52ef32a1981405be6e41b15c28b5482dc85a2bb1af6" ||
        h == "268b42e69bbbad85703933f24626b97736ec703b0a7c34550dcb6ed0830317e3" ||
        h == "6779a214e1a642a14aa449aaeb3348cc747d32bf7a1f43be96c161bf355e5334" ||
        h == "a3cb24cfbfa62bea2f6d27831f3ea4e5b3fcb065ae2b364595a4eb6e6c7f1783", "Pump A identity");
}

// Private pipe only. Retrieve stored integers, with neither codec scaling
// nor application filtering. Missing row/column indices stay at -1.
void records(const QString &path) {
  static_assert(std::endian::native == std::endian::little);
  struct stat st {};
  check(fstat(STDOUT_FILENO, &st) == 0 && S_ISFIFO(st.st_mode), "pipe required");
  checkE57(path);
  e57::ImageFile file(path.toStdString(), "r");
  e57::VectorNode scans(file.root().get("data3D"));
  check(scans.childCount() == 1, "station count");
  e57::StructureNode scan(scans.get(0));
  e57::CompressedVectorNode points(scan.get("points"));
  const e57::StructureNode proto(points.prototype());
  const bool polar = proto.isDefined("sphericalRange");
  const std::array names{polar ? "sphericalRange" : "cartesianX",
                         polar ? "sphericalAzimuth" : "cartesianY",
                         polar ? "sphericalElevation" : "cartesianZ",
                         "intensity", "colorRed", "colorGreen", "colorBlue",
                         "rowIndex", "columnIndex",
                         polar ? "sphericalInvalidState" : "cartesianInvalidState"};
  using Row = std::array<int64_t, 10>;
  static_assert(sizeof(Row) == 80);
  Row blank;
  blank.fill(-1);
  std::vector<Row> data(16384, blank);
  std::vector<e57::SourceDestBuffer> buffers;
  for (size_t j = 0; j < names.size(); ++j) {
    if ((j == 7 || j == 8) && !proto.isDefined(names[j])) continue;
    buffers.emplace_back(file, names[j], &data[0][j], data.size(), true, false, sizeof(Row));
  }
  auto stream = points.reader(buffers);
  int64_t total = 0;
  while (const auto n = stream.read()) {
    check(std::fwrite(data.data(), sizeof(Row), n, stdout) == n, "pipe write");
    total += n;
  }
  stream.close();
  check(total == points.childCount(), "record count");
  file.close();
}

void importStation(const QString &file, QDir d) {
  checkE57(file);
  check(QDir().mkdir(d.absolutePath()), "fresh destination");
  const auto result = gsw::readE57Stations(file, d.absolutePath());
  check(!result.cancelled && result.error.isEmpty() && result.layers.size() == 1, "native E57 reader");
  const auto &layer = result.layers.first();
  check(layer.station["index"].toInt() == 1 && QFile::rename(layer.path, d.filePath("station.ply")),
        "station staging");
}

void reopen(const QString &ply, QDir d) {
  check(QDir().mkdir(d.absolutePath()) && d.mkdir("cache") && d.mkdir("work"), "fresh project");
  qputenv("GSW_UNTITLED_ROOT", d.filePath("cache").toUtf8());
  const auto before = digest(ply);
  QFile f(ply);
  check(f.open(QFile::ReadOnly), "open tile");
  QJsonObject metadata;
  const QByteArray prefix = "comment gsw_e57_station ";
  for (int i = 0; i < 128 && !f.atEnd(); ++i) {
    const auto line = f.readLine(65536).trimmed();
    if (line == "end_header") break;
    if (line.startsWith(prefix))
      metadata = QJsonDocument::fromJson(QByteArray::fromBase64(line.mid(prefix.size()))).object();
  }
  f.close();
  check(metadata["index"].toInt() == 1 && !metadata["guid"].toString().isEmpty() &&
        !metadata["fileGuid"].toString().isEmpty(), "tile identity");
  const auto project = d.filePath("cropped.gsw");
  gsw::WorkspaceDocument doc;
  QString err;
  check(doc.createUntitled(d.filePath("work"), "Pump", &err) && doc.setScenePath(ply, &err), "open layer");
  check(doc.sceneObjects().size() == 1 && doc.sceneObjects().first().e57Station == metadata, "layer metadata");
  const auto id = doc.activeSceneId();
  check(!id.isEmpty() && doc.save(project, &err), "save package");
  const auto saved = digest(project);
  gsw::WorkspaceDocument again;
  check(again.load(project, &err), "reopen package");
  check(again.sceneObjects().size() == 1 && again.sceneObjects().first().e57Station == metadata &&
        again.activeSceneId() == id && again.scenePath() != ply && digest(again.scenePath()) == before &&
        digest(ply) == before && digest(project) == saved, "package identity");
}
} // namespace

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  const auto a = app.arguments();
  // The two headless entries use the same argument vector and production
  // child-process dispatcher as the RC124 native application.
  if (a.value(1) == "--crop-point-cloud") return gsw::crop::commandLine(a);
  if (a.value(1) == "--internal-cloud-crop") return argc == 3 ? gsw::crop::workerMain(a[2]) : 4;
  try {
    if (argc == 4 && a[1] == "import") importStation(a[2], QDir(a[3]));
    else if (argc == 3 && a[1] == "records") records(a[2]);
    else if (argc == 4 && a[1] == "reopen") reopen(a[2], QDir(a[3]));
    else return 2;
  } catch (const std::runtime_error &e) {
    std::fprintf(stderr, "Pump A QA failed at %s\n", e.what());
    return 1;
  } catch (...) {
    std::fputs("Pump A QA codec failure\n", stderr);
    return 1;
  }
  return 0;
}
