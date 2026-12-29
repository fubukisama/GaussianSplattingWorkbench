// Independent, opt-in E57 structural evidence. No desktop registration.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "E57Import.h"
#include "crop.hpp"
#include "../third_party/cloudcompare-e57/ScanFields.h"
#include <E57SimpleReader.h>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMap>
#include <QtEndian>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <filesystem>
#include <vector>

namespace evidence {
volatile std::sig_atomic_t interrupted = 0;
void stop(int) { interrupted = 1; }
void require(bool ok, const char *code) {
  if (!ok) throw Failure{code};
}
void poll() { require(!interrupted, "cancelled"); }

QByteArray line(const QJsonObject &o) {
  return QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n';
}
void writeAll(QFile &f, const QByteArray &b) {
  require(f.write(b) == b.size(), "write_failed");
}
void finish(QFile &f) {
  require(f.flush(), "write_failed");
  f.close();
  require(f.error() == QFileDevice::NoError, "write_failed");
}
void input(QFile &f) {
  QFileInfo fi(f);
  require(fi.isFile() && !fi.isSymLink() && f.open(QIODevice::ReadOnly), "unreadable_input");
}

// The selected E57 is frozen before decoding, with the original basename
// because the native station header includes it. No lookup via PLY metadata.
QByteArray digest(const QString &path, QFile *copy) {
  QFile f(path);
  input(f);
  QCryptographicHash hash(QCryptographicHash::Sha256);
  QByteArray data(1024 * 1024, Qt::Uninitialized);
  while (true) {
    poll();
    const auto n = f.read(data.data(), data.size());
    require(n >= 0, "read_failed");
    if (!n) break;
    hash.addData(QByteArrayView(data.constData(), n));
    if (copy) require(copy->write(data.constData(), n) == n, "write_failed");
  }
  return hash.result().toHex();
}

struct Options {
  bool verify;
  QString e57, ply, receipt;
  QByteArray sourceHash, plyHash;
  int station;
};
Options parse(const QStringList &args) {
  require(args.size() == 14 && (args[1] == "export" || args[1] == "verify"), "usage");
  const QStringList names{"--e57", "--ply", "--receipt", "--source-sha256", "--ply-sha256", "--station"};
  QMap<QString, QString> values;
  for (int i = 2; i < args.size(); i += 2) {
    require(names.contains(args[i]) && !values.contains(args[i]) && !args[i+1].isEmpty(), "usage");
    values.insert(args[i], args[i+1]);
  }
  const auto pin = [&](const QString &key) {
    const auto h = values[key].toLatin1().toLower();
    require(h.size() == 64 && QByteArray::fromHex(h).toHex() == h, "invalid_digest");
    return h;
  };
  int station = values["--station"].toInt();
  require(station > 0 && station <= 4096, "invalid_station");
  const QString dest = values["--receipt"];
  require(dest.endsWith(".jsonl", Qt::CaseInsensitive), "use_jsonl");
  return {args[1] == "verify", values["--e57"], values["--ply"], dest,
          pin("--source-sha256"), pin("--ply-sha256"), station};
}

struct Counts {
  qint64 records = 0, vertices = 0, invalid = 0, nonfinite = 0;
  QJsonObject summary() const {
    return {{"records", records}, {"vertices", vertices}, {"invalid", invalid}, {"nonfinite", nonfinite}};
  }
};

// Keep the reader's Cartesian-first choice, invalid-state predicate and
// double pose math. Check the actual packed coordinates at every kept row.
Counts extract(const Options &o, const QString &source, const gsw::E57Layer &layer, QFile &dest) {
  const auto &meta = layer.station;
  e57::Reader reader(source.toUtf8().toStdString(), e57::ReaderOptions{});
  const int station = o.station - 1;
  e57::Data3D header;
  e57::E57Root root;
  require(reader.GetE57Root(root) && reader.ReadData3D(station, header) &&
          !root.guid.empty() && !header.guid.empty() &&
          QString::fromStdString(root.guid) == meta["fileGuid"].toString() &&
          QString::fromStdString(header.guid) == meta["guid"].toString() &&
          meta["index"].toInt() == o.station, "station_identity");
  const auto &f = header.pointFields;
  const bool polar = !(f.cartesianXField && f.cartesianYField && f.cartesianZField);
  const e57::StructureNode node(reader.GetRawData3D().get(station));
  gsw::cc_e57::Pose pose;
  require(gsw::cc_e57::readPose(node, pose), "pose");
  e57::CompressedVectorNode points(node.get("points"));
  const e57::StructureNode proto(points.prototype());
  const auto file = reader.GetRawIMF();
  constexpr size_t block = 8192;
  const auto coord = polar ? std::array{"sphericalRange","sphericalAzimuth","sphericalElevation"}
                           : std::array{"cartesianX","cartesianY","cartesianZ"};
  const auto state = polar ? "sphericalInvalidState" : "cartesianInvalidState";
  const std::array fields{"rowIndex", "columnIndex", "returnIndex", "returnCount", state};
  std::array<std::vector<double>, 3> xyz;
  std::array<std::vector<int64_t>, 5> integer;
  std::vector<e57::SourceDestBuffer> buffers;
  for (int i = 0; i < 3; ++i) {
    xyz[i].resize(block);
    buffers.emplace_back(file, coord[i], xyz[i].data(), block, true,
                         proto.get(coord[i]).type() == e57::TypeScaledInteger);
  }
  QJsonArray columns{"sourceRecord0", "plyVertex0"}, present;
  for (int i = 0; i < 5; ++i) {
    columns.append(fields[i]);
    if (!proto.isDefined(fields[i])) continue;
    require(proto.get(fields[i]).type() == e57::TypeInteger, "noninteger_structure");
    integer[i].resize(block);
    buffers.emplace_back(file, fields[i], integer[i].data(), block, true, false);
    present.append(fields[i]);
  }
  columns.append("status");
  writeAll(dest, line({{"schema","gsw.e57_structure/1"}, {"sourceSha256",QString::fromLatin1(o.sourceHash)},
                       {"plySha256",QString::fromLatin1(o.plyHash)}, {"station1",o.station},
                       {"fileGuid",meta.value("fileGuid")}, {"stationGuid",meta.value("guid")},
                       {"columns",columns}, {"present",present}}));

  // Read only the privately reimported PLY. Byte identity of the entire
  // user-specified PLY, including attributes and header, is checked separately.
  QFile ply(layer.path);
  input(ply);
  for (int n = 0; ; ++n) {
    require(n < 32 && !ply.atEnd(), "station_header");
    if (ply.readLine(65536) == "end_header\n") break;
  }
  const int stride = 24 + (meta["hasRgb"].toBool() ? 28 : 0) + (meta["hasIntensity"].toBool() ? 10 : 0);
  Counts totals;
  QCryptographicHash rowHash(QCryptographicHash::Sha256);
  auto stream = points.reader(buffers);
  QByteArray rows;
  rows.reserve(block * 64);
  while (const auto got = stream.read()) {
    poll();
    rows.clear();
    for (unsigned i = 0; i < got; ++i) {
      if (i % 512 == 0) poll();
      rows += '[';
      rows += QByteArray::number(totals.records++);
      rows += ',';
      const char *status = "kept";
      if (!integer[4].empty() && integer[4][i] != 0) {
        ++totals.invalid;
        status = "invalid";
        rows += "null";
      } else {
        const auto world = pose.world(gsw::cc_e57::cartesian(polar, xyz[0][i], xyz[1][i], xyz[2][i]));
        if (!std::all_of(world.begin(), world.end(), [](double v) { return std::isfinite(v); })) {
          ++totals.nonfinite;
          status = "nonfinite";
          rows += "null";
        } else {
          char packed[62];
          require(ply.read(packed, stride) == stride, "vertex_count");
          for (int a = 0; a < 3; ++a)
            require(qFromLittleEndian<quint64>(packed + 8*a) == std::bit_cast<quint64>(world[a]),
                    "vertex_order");
          rows += QByteArray::number(totals.vertices++);
        }
      }
      for (const auto &values : integer) {
        rows += ',';
        if (values.empty()) rows += "null";
        else rows += QByteArray::number(qint64(values[i]));
      }
      rows += ",\"";
      rows += status;
      rows += "\"]\n";
    }
    rowHash.addData(rows);
    writeAll(dest, rows);
  }
  stream.close();
  require(totals.records == points.childCount() && totals.records == meta["sourcePointCount"].toInteger() &&
          totals.vertices == meta["pointCount"].toInteger() && ply.atEnd(), "vertex_count");
  reader.Close();
  auto trailer = totals.summary();
  trailer.insert("rowsSha256", QString::fromLatin1(rowHash.result().toHex()));
  writeAll(dest, line(trailer));
  return totals;
}

QJsonObject run(const Options &o) {
  const QFileInfo output(o.receipt);
  if (!o.verify) {
    require(!output.exists() && !output.isSymLink(), "output_exists");
    require(output.dir().exists(), "output_parent");
  }
  // Prepare an immutable source snapshot, station replay and receipt in
  // a unique private area. Verification needs no writable output parent.
  const auto parent = o.verify ? QDir::temp() : output.dir();
  QTemporaryDir tmp(parent.filePath(".gsw-e57-XXXXXX"));
  require(tmp.isValid() && QDir(tmp.path()).mkdir("source"), "scratch_failed");
  QFile snapshot(tmp.filePath("source/" + QFileInfo(o.e57).fileName()));
  require(snapshot.open(QIODevice::WriteOnly | QIODevice::NewOnly), "scratch_failed");
  require(digest(o.e57, &snapshot) == o.sourceHash, "source_digest");
  finish(snapshot);
  require(digest(o.ply) == o.plyHash, "ply_digest");
  const auto imported = gsw::readE57Stations(snapshot.fileName(), tmp.path(),
                                             [](int) { return !interrupted; });
  poll();
  require(imported.stage && imported.error.isEmpty() && !imported.cancelled, "import_failed");
  require(o.station <= imported.layers.size(), "invalid_station");
  const auto &layer = imported.layers[o.station - 1];
  require(digest(layer.path) == o.plyHash, "station_ply_mismatch");

  QFile out(tmp.filePath("receipt.jsonl"));
  require(out.open(QIODevice::WriteOnly | QIODevice::NewOnly), "write_failed");
  auto result = extract(o, snapshot.fileName(), layer, out).summary();
  finish(out);
  const auto hash = digest(out.fileName());
  if (o.verify) require(digest(o.receipt) == hash, "receipt_mismatch");
  require(digest(o.e57) == o.sourceHash && digest(o.ply) == o.plyHash, "inputs_changed");
  result.insert("receiptSha256", QString::fromLatin1(hash));
  result.insert("status", o.verify ? "verified" : "exported");
  poll();
  if (!o.verify) {
    // A single no-replace operation. Never fall back to a replacing rename.
    std::error_code ec;
    std::filesystem::create_hard_link(QFileInfo(out).filesystemFilePath(),
                                      output.filesystemFilePath(), ec);
    require(!ec, ec == std::errc::file_exists ? "output_exists" : "publish_failed");
  }
  return result;
}
#ifdef GSW_STRUCTURE_CROP
void verifyStation(const QStringList &args) {
  const auto o = parse(args);
  require(o.verify, "usage");
  run(o);
}
#endif
} // namespace evidence

int main(int argc, char **argv) {
  using namespace evidence;
  QCoreApplication app(argc, argv);
  std::signal(SIGINT, stop);
  std::signal(SIGTERM, stop);
  if (app.arguments().size() == 2 && app.arguments()[1] == "--help") {
    std::puts("gsw-e57-structure export|verify --e57 FILE --source-sha256 HEX --station N "
              "--ply FILE --ply-sha256 HEX --receipt FILE.jsonl\n"
              "Whole original station only. Use trusted hashes. Export requires a new file.\n"
              "仅限原始整站。请使用可信摘要，导出须用新文件名。\n"
              "元のスキャン全体のみ。信頼できるハッシュ値を使い、新しい名前で出力してください。");
#ifdef GSW_STRUCTURE_CROP
    std::puts("crop-create|crop-verify ... --receipt-sha256 HEX --bounds x0,y0,z0,x1,y1,z1 "
              "[--grid nx,ny,nz] [--outside] (--no-edits | --edits FILE --edits-sha256 HEX) "
              "--bundle DIR [--lineage-sha256 HEX]\n"
              "New crops only. Keep the lineage digest separately for verification.\n"
              "仅新建裁剪。请另外保管追溯清单摘要以便复核。\n"
              "新規の切り抜きのみ。照合用のハッシュは別途保管してください。");
#endif
    return 0;
  }
  const char *error = "decode_failed";
  try {
    const auto args = app.arguments();
#ifdef GSW_STRUCTURE_CROP
    if (args.value(1) == "crop-create" || args.value(1) == "crop-verify") {
      const auto answer = line(cropProof(args));
      std::fputs(answer.constData(), stdout);
      return 0;
    }
#endif
    const auto answer = line(run(parse(args)));
    std::fputs(answer.constData(), stdout);
    return 0;
  } catch (const Failure &e) {
    error = e.code;
  } catch (...) {}
  if (interrupted) error = "cancelled";
  std::fprintf(stderr, "{\"status\":\"error\",\"code\":\"%s\"}\n", error);
  return interrupted ? 130 : 2;
}
