// SPDX-License-Identifier: GPL-2.0-or-later
// Explicit new PTX bundles only. Reuse the RC138 native crop and edit bindings.
// Ordinary PTX crops preserve ptx_cell but do not commit the edit mask.
#include "crop.hpp"
#include "ScenePointEdits.h"
#include "SourceCropPartition.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QtEndian>
#include <bit>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <linux/fs.h>
#include <fcntl.h>
#include <QCryptographicHash>
#include <QMap>

namespace evidence {
namespace {
using namespace gsw;

struct Job {
  bool verify;
  QMap<QString,QString> options;
  crop::Region region;
  QString get(const QString &key) const { return options.value("--" + key); }
  QByteArray pin(const QString &key) const {
    const auto h = get(key + "-sha256").toLatin1().toLower();
    require(h.size() == 64 && QByteArray::fromHex(h).toHex() == h, "invalid_digest");
    return h;
  }
};
Job parseCrop(const QStringList &args) {
  Job job{args[1] == "crop-verify", {}, {}};
  const QStringList required{"--ptx","--source-sha256","--ply","--ply-sha256","--station",
                             "--receipt","--receipt-sha256","--bounds","--bundle"};
  const QStringList optional{"--grid","--outside","--edits","--edits-sha256","--no-edits","--lineage-sha256"};
  auto &o = job.options;
  for (int i = 2; i < args.size(); ++i) {
    const auto k = args[i];
    require((required.contains(k) || optional.contains(k)) && !o.contains(k), "usage");
    if (k == "--outside" || k == "--no-edits") o[k] = "yes";
    else {
      require(++i < args.size() && !args[i].isEmpty(), "usage");
      o[k] = args[i];
    }
  }
  for (const auto &k : required) require(o.contains(k), "usage");
  require(o.contains("--no-edits") != o.contains("--edits") &&
          o.contains("--edits") == o.contains("--edits-sha256"), "edit_policy_required");
  require(o.contains("--lineage-sha256") == job.verify, "lineage_pin_policy");
  require(job.get("ply").endsWith(".ply",Qt::CaseInsensitive) &&
          job.get("receipt").endsWith(".jsonl",Qt::CaseInsensitive), "usage");
  const auto bounds = job.get("bounds").split(',');
  const auto grid = o.value("--grid","1,1,1").split(',');
  require(bounds.size() == 6 && grid.size() == 3, "region");
  auto &r = job.region;
  r.outside = o.contains("--outside");
  for (int k = 0; k < 6; ++k) {
    bool ok = false;
    (k < 3 ? r.low : r.high)[k % 3] = bounds[k].toDouble(&ok);
    require(ok, "region");
  }
  for (int k = 0; k < 3; ++k) r.grid[k] = grid[k].toInt();
  require(crop::Partition::valid(r), "region");
  return job;
}
void snapshot(const QString &path, const QByteArray &hash, const QString &copy) {
  QFile out(copy);
  require(out.open(QIODevice::WriteOnly | QIODevice::NewOnly), "scratch_failed");
  require(digest(path, &out) == hash, "input_digest");
  finish(out);
}
void save(const QString &path, const QByteArray &bytes) {
  QFile f(path);
  require(f.open(QIODevice::WriteOnly | QIODevice::NewOnly), "write_failed");
  writeAll(f, bytes);
  finish(f);
}
void checkCompanions(const QString &ply) {
  const QFileInfo f(ply);
  const auto p = f.dir().filePath(f.completeBaseName());
  for (const auto *suffix : {".camera-scale.json", ".quality.json", ".prj"}) {
    const QFileInfo side(p + suffix);
    require(!side.exists() && !side.isSymLink(), "unsupported_companion");
  }
}
qint64 loadEdits(const Job &job, const QDir &dir, qint64 count, crop::Request &r) {
  if (job.options.contains("--no-edits")) return 0;
  const auto key = QString::fromLatin1(job.pin("edits"));
  require(dir.mkpath(".gsw/point-edits"), "scratch_failed");
  snapshot(job.get("edits"),job.pin("edits"),dir.filePath(pointEdits::relativeFile(key)));
  QBitArray bits;
  QString error;
  require(pointEdits::read(dir.absolutePath(),key,r.source,count,&bits,&error), "edits_mismatch");
  r.editSourceSha256 = pointEdits::boundSourceSha256(dir.absolutePath(),key,count);
  require(r.editSourceSha256.toLatin1() == job.pin("ply"), "edits_mismatch");
  r.maskBits = bits.size();
  save(dir.filePath("mask.bits"), QByteArray(bits.bits(),(bits.size()+7)/8));
  return bits.count(true);
}


// RC140 re-import has already established the complete binary layout.
// A native PTX crop may change only the vertex count in this header.
struct Header {
  QJsonObject station;
  qint64 count = -1;
  QByteArray invariant;
};
Header stationHeader(QFile &f) {
  Header h;
  const QByteArray prefix = "comment gsw_ptx_source ";
  int cellFields = 0;
  for (int i = 0; i < 32; ++i) {
    const auto b = f.readLine(65536);
    require(b.endsWith('\n'), "station_header");
    if (b.startsWith(prefix)) {
      require(h.station.isEmpty(), "station_header");
      h.station = QJsonDocument::fromJson(QByteArray::fromBase64(b.mid(prefix.size()).trimmed())).object();
    }
    if (b.startsWith("element vertex ")) {
      require(h.count < 0, "station_header");
      h.count = b.mid(15).trimmed().toLongLong();
      h.invariant += "element vertex\n";
    } else h.invariant += b;
    if (b == "property uint ptx_cell\n") ++cellFields;
    if (b == "end_header\n") {
      require(h.station["schema"] == "gsw.ptx_source/1" && h.count > 0 && cellFields == 1 &&
              h.invariant.endsWith("property uint ptx_cell\nend_header\n"), "station_header");
      return h;
    }
  }
  throw Failure{"station_header"};
}

// Route only after checking the original slot, including holes. Both the
// full row bytes and its exact receipt line follow the same deletion bit and
// closed-box partition. Never match by coordinates, color or row number alone.
void route(QFile &ply, QFile &receipt, crop::Partition &proof, const Header &full, int stride) {
  proof.begin(full.count);
  const auto records = full.station["sourceCellCount"].toInteger();
  qint64 next = 0;
  for (qint64 slot = 0; slot < records; ++slot) {
    if (!(slot % 2048)) poll();
    const auto raw = receipt.readLine(1024);
    const auto row = QJsonDocument::fromJson(raw).array();
    require(row.size() == 7 && row[0].toInteger(-1) == slot && row[2].isNull() &&
            row[3].isNull() && raw.endsWith('\n'), "station_order");
    if (row[1].isNull()) {
      require(row[4] == "no_return", "station_order");
      continue;
    }
    require(next < full.count && row[1].toInteger(-1) == next && row[4] == "kept", "station_order");
    auto payload = ply.read(stride);
    require(payload.size() == stride &&
            qFromLittleEndian<quint32>(payload.constData() + stride - 4) == slot, "ptx_cell");
    crop::Point world{};
    for (int axis = 0; axis < 3; ++axis)
      world[axis] = std::bit_cast<double>(qFromLittleEndian<quint64>(payload.constData() + axis*8));
    payload += raw;
    proof.append(next++, world, payload);
  }
  const auto totals = QJsonDocument::fromJson(receipt.readLine(1024)).object();
  require(next == full.count && totals["vertices"].toInteger() == next &&
          totals["records"].toInteger() == records && totals["noReturn"].toInteger() == records - next &&
          receipt.atEnd() && ply.atEnd(), "station_order");
  proof.finish();
}

QJsonArray checkParts(const QDir &out, const QJsonObject &manifest, const crop::Partition &proof,
                      const Header &full, int stride) {
  const auto tiles = manifest["tiles"].toArray();
  require(tiles.size() == proof.buckets().size() &&
          manifest["keptPoints"].toInteger() == proof.writtenCount(), "partition_count");
  QJsonArray parts;
  int offset = 0;
  for (auto it=proof.buckets().cbegin(); it!=proof.buckets().cend(); ++it) {
    poll();
    const auto desc = tiles[offset++].toObject();
    const auto stem = proof.stem(it.key());
    const auto name = stem + ".ply";
    const auto side = stem + ".rows.jsonl";
    require(desc["cell"].toInteger(-1) == it.key() && desc["file"] == name &&
            desc["count"].toInteger() == it->count, "partition_identity");
    QFile data(out.filePath(name)), stream(proof.spool(it.key())), rows(out.filePath(side));
    input(data);
    input(stream);
    const auto tile = stationHeader(data);
    require(tile.count == it->count && tile.invariant == full.invariant, "tile_header");
    require(rows.open(QIODevice::WriteOnly | QIODevice::NewOnly), "write_failed");
    qint64 last = -1;
    for (qint64 k=0; k<it->count; ++k) {
      if (!(k % 8192)) poll();
      const auto payload = stream.read(stride);
      require(payload.size() == stride && data.read(stride) == payload, "partition_order");
      const auto row = stream.readLine(1024);
      const auto slot = qFromLittleEndian<quint32>(payload.constData() + stride - 4);
      const auto fields = QJsonDocument::fromJson(row).array();
      require(fields.size() == 7 && row.endsWith("]\n") && fields[0].toInteger(-1) == slot &&
              slot > last && fields[4] == "kept", "partition_order");
      last = slot;
      writeAll(rows,row);
    }
    require(stream.atEnd() && data.atEnd(), "partition_count");
    finish(rows);
    parts.append(QJsonObject{{"cell",it.key()},{"rows",side},{"file",name},{"count",it->count},
                             {"fileSha256",QString::fromLatin1(digest(data.fileName()))},
                             {"rowsSha256",QString::fromLatin1(digest(rows.fileName()))}});
  }
  return parts;
}

void compareBundle(const QDir &expected, const QDir &other) {
  // Every path comes from a fresh native replay. Never resolve user
  // manifest entries or read unlisted files in the supplied bundle.
  const auto files = QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System | QDir::Hidden;
  const auto names = expected.entryList(files,QDir::Name);
  require(names == other.entryList(files,QDir::Name), "bundle_inventory");
  for (const auto &name : names)
    equalFiles(expected.filePath(name),other.filePath(name),"bundle_mismatch");
}
} // namespace

QJsonObject cropProof(const QStringList &args) {
  const auto job = parseCrop(args);
  const QFileInfo dest(job.get("bundle"));
  const QDir selected(dest.absoluteFilePath());
  if (job.verify) {
    require(dest.isDir() && !dest.isSymLink() && !dest.isJunction() &&
            selected.exists("lineage.json"), "missing_lineage");
    require(digest(selected.filePath("lineage.json")) == job.pin("lineage"), "lineage_digest");
  } else {
    require(!dest.exists() && !dest.isSymLink() && !dest.isJunction() &&
            !dest.fileName().isEmpty() && dest.dir().exists(), "output_exists");
  }
  const auto parent = job.verify ? QDir::temp() : dest.dir();
  QTemporaryDir stage(parent.filePath(".gsw-structure-crop-XXXXXX"));
  require(stage.isValid(), "scratch_failed");
  QDir dir(stage.path());
  // runWorker requires both an absolute source and an absolute private spool.
  require(dir.isAbsolute() || dir.makeAbsolute(), "scratch_failed");
  require(dir.mkdir("original"), "scratch_failed");
  checkCompanions(job.get("ply"));
  const auto full = dir.filePath("original/" + QFileInfo(job.get("ply")).fileName());
  const auto ledger = dir.filePath("station.jsonl");
  snapshot(job.get("ply"),job.pin("ply"),full);
  snapshot(job.get("receipt"),job.pin("receipt"),ledger);
  verifyStation({args[0],"verify","--ptx",job.get("ptx"),"--source-sha256",job.get("source-sha256"),
                 "--station",job.get("station"),"--ply",full,"--ply-sha256",job.get("ply-sha256"),
                 "--receipt",ledger});
  QFile ply(full), receipt(ledger);
  input(ply);
  input(receipt);
  const auto header = stationHeader(ply);
  const auto &station = header.station;
  const auto head = QJsonDocument::fromJson(receipt.readLine(1024*1024)).object();
  require(head["schema"] == "gsw.ptx_structure/1" && head["station1"] == station["index"] &&
          head["sourceSha256"] == station["sourceSha256"] && head["gridColumns"] == station["columns"] &&
          head["gridRows"] == station["rows"] && head["cellOrder"] == "file" &&
          head["rowIndex"].isNull() && head["columnIndex"].isNull() &&
          header.count == station["sourcePointCount"].toInteger(), "station_identity");
  const auto count = header.count;
  const int stride = station["fields"].toInt() == 7 ? 90 : 62;
  gsw::crop::Request request;
  request.source = full;
  request.region = job.region;
  const auto deleted = loadEdits(job,dir,count,request);
  auto spool = gsw::crop::scratchFor(dir);
  require(spool->isValid(), "scratch_failed");
  request.ownedSpool = spool->path();
  const auto result = gsw::crop::runWorker(request,dir,[](int){return interrupted != 0;});
  poll();
  require(result.ok && result.manifest["sourceSha256"].toString().toLatin1() == job.pin("ply") &&
          result.manifest["sourcePoints"].toInteger() == count, "native_crop_failed");
  QDir out(dir.filePath("tiles"));
  const auto manifest = out.filePath("crop.json");
  require(digest(manifest) == QCryptographicHash::hash(QJsonDocument(result.manifest).toJson(),
          QCryptographicHash::Sha256).toHex(), "crop_manifest");
  QJsonArray parts;
  try {
    auto audit = gsw::crop::scratchFor(dir);
    require(audit->isValid(), "scratch_failed");
    gsw::crop::Partition proof(request,QDir(audit->path()),dir.filePath("mask.bits"));
    route(ply,receipt,proof,header,stride);
    parts = checkParts(out,result.manifest,proof,header,stride);
  } catch (const gsw::crop::Error &) {
    throw Failure{"partition_failed"};
  }
  const bool edited = request.maskBits != 0;
  QJsonObject selection{{"deletedVertices",deleted}};
  for (const auto *key : {"boundsMin","boundsMax","grid","outside","sourcePoints","keptPoints"})
    selection.insert(key, result.manifest.value(key));
  const QJsonObject lineage{{"schema","gsw.ptx_crop/1"},{"station",head},{"selection",selection},
                            {"stationReceiptSha256",QString::fromLatin1(job.pin("receipt"))},
                            {"edits",edited ? "GSWEDIT1" : "none"},
                            {"editRecordSha256",edited ? QJsonValue(QString::fromLatin1(job.pin("edits")))
                                                       : QJsonValue(QJsonValue::Null)},
                            {"cropManifestSha256",QString::fromLatin1(digest(manifest))},{"parts",parts}};
  const auto path = out.filePath("lineage.json");
  save(path,line(lineage));
  const auto hash = digest(path);
  if (job.verify) {
    require(hash == job.pin("lineage"), "lineage_replay");
    compareBundle(out,selected);
  }
  checkCompanions(job.get("ply"));
  require(digest(job.get("ptx")) == job.pin("source") && digest(job.get("ply")) == job.pin("ply") &&
          digest(job.get("receipt")) == job.pin("receipt") &&
          (!edited || digest(job.get("edits")) == job.pin("edits")), "inputs_changed");
  QJsonObject summary{{"status",job.verify?"verified":"created"},{"parts",parts.size()},
                      {"keptPoints",result.manifest["keptPoints"]},{"lineageSha256",QString::fromLatin1(hash)}};
  poll();
  if (!job.verify) {
    const auto src = QFile::encodeName(out.absolutePath());
    const auto dst = QFile::encodeName(dest.absoluteFilePath());
    if (::renameat2(AT_FDCWD,src.constData(),AT_FDCWD,dst.constData(),RENAME_NOREPLACE) != 0)
      throw Failure{errno == EEXIST ? "output_exists" : "publish_failed"};
  }
  return summary;
}
} // namespace evidence
