// Standalone Cyclone PTX receipts. Pinning and no-replace publication follow
// the opt-in E57 utility. The existing desktop reader runs unchanged.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "PtxImport.h"
#include "crop.hpp"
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
#include <limits>
#include <charconv>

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
  QString ptx, ply, receipt;
  QByteArray sourceHash, plyHash;
  int station;
};
Options parse(const QStringList &args) {
  require(args.size() == 14 && (args[1] == "export" || args[1] == "verify"), "usage");
  const QStringList names{"--ptx", "--ply", "--receipt", "--source-sha256", "--ply-sha256", "--station"};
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
  require(station > 0 && station <= 4096 && QString::number(station) == values["--station"], "invalid_station");
  const QString dest = values["--receipt"];
  require(dest.endsWith(".jsonl", Qt::CaseInsensitive), "use_jsonl");
  return {args[1] == "verify", values["--ptx"], values["--ply"], dest,
          pin("--source-sha256"), pin("--ply-sha256"), station};
}

// The PLY identity includes the header and every attribute. Do not accept
// equivalent-looking coordinates or a reordered/cropped set of observations.
void equalFiles(const QString &a, const QString &b, const char *code) {
  QFile x(a), y(b);
  input(x);
  input(y);
  require(x.size() == y.size(), code);
  while (!x.atEnd()) {
    poll();
    const auto block = x.read(1024 * 1024);
    require(!block.isEmpty() && y.read(block.size()) == block, code);
  }
  require(y.atEnd() && x.error() == QFileDevice::NoError && y.error() == QFileDevice::NoError, code);
}

QByteArray record(QFile &source) {
  const auto bytes = source.readLine(4098);
  require(!bytes.isEmpty() && bytes.size() <= 4096 && source.error() == QFileDevice::NoError,
          "source_record");
  return bytes;
}

// Decode the pinned record stream independently of the PLY and of the
// importer's cursor. The native two-pass validation also covers later scans.
std::array<double, 7> values(QFile &source, int count) {
  const auto fields = record(source).simplified().split(' ');
  require(fields.size() == count, "source_fields");
  std::array<double, 7> numbers{};
  for (int i = 0; i < count; ++i) {
    const auto &s = fields.at(i);
    const char *end = s.constData() + s.size();
    const auto r = std::from_chars(s.constData() + int(s.startsWith('+')), end, numbers[i]);
    require(r.ec == std::errc{} && r.ptr == end && std::isfinite(numbers[i]), "source_number");
  }
  return numbers;
}

using Matrix = std::array<std::array<double, 7>, 4>;
using Point = std::array<double, 7>;

void checkVertex(const char *p, const Point &xyz, const Matrix &matrix, bool rgb, quint32 cell) {
  auto real = [p](int off) { return std::bit_cast<double>(qFromLittleEndian<quint64>(p + off)); };
  const int intensity = rgb ? 52 : 24;
  const int local = intensity + 10;
  require(qFromLittleEndian<quint32>(p + local + 24) == cell, "cell_order");
  // Independently apply the four matrix rows, never the scanner pose.
  // Allow roundoff proportional to the input terms in this numerical check.
  // The separate complete PLY comparison above always requires exact bytes.
  for (int j = 0; j < 3; ++j) {
    require(real(local + 8*j) == xyz[j], "local_position");
    long double expected = matrix[3][j], scale = std::abs(expected);
    for (int k = 0; k < 3; ++k) {
      const auto term = static_cast<long double>(xyz[k]) * matrix[k][j];
      scale += std::abs(term);
      expected += term;
    }
    const auto tol = 8 * (std::numeric_limits<double>::epsilon() * scale +
                          std::numeric_limits<double>::denorm_min());
    require(std::abs(real(8*j) - expected) <= tol, "world_position");
  }
  require(real(intensity) == xyz[3] && p[intensity + 8] == 1, "intensity");
  if (rgb) {
    const bool colored = xyz[4] || xyz[5] || xyz[6];
    require(p[51] == int(colored), "color_flag");
    for (int j = 0; j < 3; ++j)
      require(real(27 + 8*j) == xyz[4+j] &&
              quint8(p[24+j]) == (colored ? int(xyz[4+j]) : 160), "color");
  }
}

QJsonObject extract(const Options &o, const QString &snapshot,
                    const gsw::ptx::Result &imported, QFile &out) {
  const auto &layer = imported.layers.at(o.station - 1);
  const auto meta = layer.metadata["ptxSource"].toObject();
  require(meta["schema"] == "gsw.ptx_source/1" && meta["index"].toInt() == o.station &&
          meta["sourceSha256"].toString().toLatin1() == o.sourceHash &&
          meta["cellOrder"] == "file" && meta["sourceUnit"] == "m", "station_identity");

  QFile source(snapshot), ply(layer.path);
  input(source);
  input(ply);
  qint64 firstLine = 1;
  for (int scan = 1; scan < o.station; ++scan) {
    const auto columns = qint64(values(source, 1)[0]);
    const auto rows = qint64(values(source, 1)[0]);
    const auto previous = imported.layers.at(scan - 1).metadata["ptxSource"].toObject();
    require(columns == previous["columns"].toInteger() && rows == previous["rows"].toInteger(),
            "grid_size");
    for (qint64 i = 0; i < columns*rows + 8; ++i) {
      if ((i & 1023) == 0) poll();
      record(source);
    }
    firstLine += 10 + columns*rows;
  }
  const auto columns = qint64(values(source, 1)[0]);
  const auto rows = qint64(values(source, 1)[0]);
  const int width = meta["fields"].toInt();
  require(columns == meta["columns"].toInteger() && rows == meta["rows"].toInteger() &&
          columns*rows == meta["sourceCellCount"].toInteger() && (width == 4 || width == 7),
          "grid_size");
  for (int i = 0; i < 4; ++i) values(source, 3); // Registered scanner pose only.
  Matrix matrix;
  for (auto &row : matrix) row = values(source, 4);
  for (int n = 0; ; ++n) {
    require(n < 32 && !ply.atEnd(), "station_header");
    if (ply.readLine(65536) == "end_header\n") break;
  }

  const QJsonValue absent(QJsonValue::Null);
  const QJsonArray fields{"sourceRecord0","plyVertex0","returnIndex","returnCount",
                          "status","intensityZero","rgbZero"};
  writeAll(out, line({{"schema","gsw.ptx_structure/1"}, {"station1",o.station},
                      {"sourceSha256",QString::fromLatin1(o.sourceHash)},
                      {"plySha256",QString::fromLatin1(o.plyHash)}, {"sourceUnit","m"},
                      {"gridColumns",columns}, {"gridRows",rows}, {"sourceFields",width},
                      {"firstRecordLine1",firstLine + 10}, {"cellOrder","file"},
                      {"rowIndex",absent}, {"columnIndex",absent}, {"columns",fields}}));
  const bool rgb = width == 7;
  const int stride = rgb ? 90 : 62;
  qint64 vertices = 0, zeroIntensity = 0, zeroRgb = 0;
  QCryptographicHash rowHash(QCryptographicHash::Sha256);
  for (qint64 cell = 0; cell < columns*rows; ++cell) {
    if ((cell & 511) == 0) poll();
    const auto point = values(source, width);
    const bool hole = point[0] == 0 && point[1] == 0 && point[2] == 0;
    QJsonArray row{cell,absent,absent,absent,"no_return",absent,absent};
    if (!hole) {
      char data[90];
      require(ply.read(data, stride) == stride, "station_length");
      checkVertex(data, point, matrix, rgb, quint32(cell));
      row[1] = vertices++;
      row[4] = "kept";
      row[5] = point[3] == 0;
      zeroIntensity += point[3] == 0;
      if (rgb) {
        const bool zero = !point[4] && !point[5] && !point[6];
        row[6] = zero;
        zeroRgb += zero;
      }
    }
    const auto bytes = QJsonDocument(row).toJson(QJsonDocument::Compact) + '\n';
    rowHash.addData(bytes);
    writeAll(out, bytes);
  }
  const auto holes = columns*rows - vertices;
  require(ply.atEnd() && ply.error() == QFileDevice::NoError &&
          vertices == meta["sourcePointCount"].toInteger() &&
          holes == meta["missingCells"].toInteger(), "station_length");
  QJsonObject totals{{"records",columns*rows}, {"vertices",vertices}, {"noReturn",holes},
                     {"zeroIntensity",zeroIntensity}, {"zeroRgb",rgb ? QJsonValue(zeroRgb) : absent},
                     {"rowsSha256",QString::fromLatin1(rowHash.result().toHex())}};
  writeAll(out, line(totals));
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
  QTemporaryDir tmp(parent.filePath(".gsw-ptx-XXXXXX"));
  require(tmp.isValid(), "scratch_failed");
  QFile snapshot(tmp.filePath("source.ptx"));
  require(snapshot.open(QIODevice::WriteOnly | QIODevice::NewOnly), "scratch_failed");
  require(digest(o.ptx, &snapshot) == o.sourceHash, "source_digest");
  finish(snapshot);
  require(digest(o.ply) == o.plyHash, "ply_digest");
  // The PLY comment pins the original canonical PTX path. Reimport at the
  // caller's explicit path only. Native passes check content and file stability.
  const auto imported = gsw::ptx::readCyclone(o.ptx, tmp.path(),
                                              [](int) { return !interrupted; });
  poll();
  require(imported.stage && imported.error.isEmpty() && !imported.cancelled, "import_failed");
  require(o.station <= imported.layers.size(), "invalid_station");
  const auto &layer = imported.layers[o.station - 1];
  require(layer.metadata["sourceSha256"].toString().toLatin1() == o.sourceHash, "inputs_changed");
  require(digest(layer.path) == o.plyHash, "station_ply_mismatch");
  equalFiles(layer.path, o.ply, "station_ply_mismatch");

  QFile out(tmp.filePath("receipt.jsonl"));
  require(out.open(QIODevice::WriteOnly | QIODevice::NewOnly), "write_failed");
  auto result = extract(o, snapshot.fileName(), imported, out);
  finish(out);
  const auto hash = digest(out.fileName());
  if (o.verify) equalFiles(out.fileName(), o.receipt, "receipt_mismatch");
  require(digest(o.ptx) == o.sourceHash && digest(o.ply) == o.plyHash, "inputs_changed");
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
#ifdef GSW_PTX_CROP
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
    std::puts("gsw-ptx-structure export|verify --ptx FILE --source-sha256 HEX --station N "
              "--ply FILE --ply-sha256 HEX --receipt FILE.jsonl\n"
              "Whole Cyclone station in metres at original PTX path. Use trusted hashes. Export requires a new file.\n"
              "仅限原路径的米制 Cyclone PTX 整站。请使用可信摘要，导出须用新文件名。\n"
              "元のパスにあるメートル単位の Cyclone PTX の 1 スキャン全体のみ。信頼できるハッシュ値を使い、新しい名前で出力してください。");
#ifdef GSW_PTX_CROP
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
#ifdef GSW_PTX_CROP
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
