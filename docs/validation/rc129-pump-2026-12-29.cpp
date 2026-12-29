// RC129. Pump test data © 2008 Carnahan-Proctor and Cross, Inc.
// https://e57-3d-imgfmt.sourceforge.net/data.html sections 7 and 17. No scan included.
// Linux QA helper for the matching Python driver. No GUI or rendering.
#include "E57Import.h"
#include "PtxImport.h"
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
  check(digest(path) == "5b582e9247979a29ac7cccb6afa942e632d84f91867130f094fa488629e3c124", "E57 identity");
}

// Use the codec's low-level raw integer buffers, without the product reader,
// scaling, filtering or pose. A private pipe is the only output in this mode.
void records(const QString &path) {
  static_assert(std::endian::native == std::endian::little);
  struct stat st {};
  check(fstat(STDOUT_FILENO, &st) == 0 && S_ISFIFO(st.st_mode), "pipe required");
  checkE57(path);
  e57::ImageFile file(path.toStdString(), "r");
  e57::VectorNode scans(file.root().get("data3D"));
  check(scans.childCount() == 5, "station count");
  constexpr std::array names{"cartesianX","cartesianY","cartesianZ","intensity",
                             "colorRed","colorGreen","colorBlue","rowIndex",
                             "columnIndex","cartesianInvalidState"};
  using Row = std::array<int64_t, names.size()>;
  static_assert(sizeof(Row) == 80);
  std::vector<Row> data(16384);
  for (int i = 0; i < 5; ++i) {
    e57::StructureNode scan(scans.get(i));
    e57::CompressedVectorNode points(scan.get("points"));
    std::vector<e57::SourceDestBuffer> buffers;
    for (size_t j = 0; j < names.size(); ++j)
      buffers.emplace_back(file, names[j], &data[0][j], data.size(), true, false, sizeof(Row));
    auto stream = points.reader(buffers);
    int64_t total = 0;
    while (const auto n = stream.read()) {
      check(std::fwrite(data.data(), sizeof(Row), n, stdout) == n, "pipe write");
      total += n;
    }
    stream.close();
    check(total == points.childCount(), "record count");
  }
  file.close();
}

void importStations(const QString &ptx, const QString &e57, QDir d) {
  check(digest(ptx) == "02fbb5f6d8978d068b6397a1a33bb18dda487f4ded7ee4ab06c7d595f6a538d4", "PTX identity");
  checkE57(e57);
  check(QDir().mkdir(d.absolutePath()), "fresh destination");
  auto p = gsw::ptx::readCyclone(ptx, d.absolutePath());
  check(!p.cancelled && p.error.isEmpty() && p.layers.size() == 5, "Cyclone reader");
  auto e = gsw::readE57Stations(e57, d.absolutePath());
  check(!e.cancelled && e.error.isEmpty() && e.layers.size() == 5, "E57 reader");
  for (int i = 0; i < 5; ++i) {
    check(p.layers[i].metadata["ptxSource"].toObject()["index"].toInt() == i+1 &&
          e.layers[i].station["index"].toInt() == i+1, "output indices");
    check(QFile::rename(p.layers[i].path, d.filePath(QString("p%1.ply").arg(i+1))) &&
          QFile::rename(e.layers[i].path, d.filePath(QString("e%1.ply").arg(i+1))), "retain stages");
  }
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
  try {
    if (a.size() == 5 && a[1] == "import") importStations(a[2], a[3], QDir(a[4]));
    else if (a.size() == 3 && a[1] == "records") records(a[2]);
    else if (a.size() == 4 && a[1] == "reopen") reopen(a[2], QDir(a[3]));
    else return 2;
  } catch (const std::runtime_error &e) {
    std::fprintf(stderr, "Pump QA failed at %s\n", e.what());
    return 1;
  } catch (...) {
    std::fputs("Pump QA codec failure\n", stderr);
    return 1;
  }
  return 0;
}
