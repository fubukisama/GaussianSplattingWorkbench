// SPDX-License-Identifier: GPL-2.0-or-later
// New, explicit E57 crop bundles only. Never infer lineage from an old tile.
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
  const QStringList required{"--e57","--source-sha256","--ply","--ply-sha256","--station",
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
void loadEdits(const Job &job, const QDir &dir, qint64 count, crop::Request &r) {
  if (job.options.contains("--no-edits")) return;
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
}

QJsonObject stationHeader(QFile &f) {
  QJsonObject meta;
  const QByteArray prefix = "comment gsw_e57_station ";
  for (int i=0; i<32; ++i) {
    const auto b = f.readLine(65536);
    if (b.startsWith(prefix))
      meta = QJsonDocument::fromJson(QByteArray::fromBase64(b.mid(prefix.size()).trimmed())).object();
    if (b == "end_header\n") {
      require(meta["schema"] == "gsw.e57_station/1" && meta["pointCount"].toInteger() > 0, "station_header");
      return meta;
    }
  }
  throw Failure{"station_header"};
}

// Replay with the exact Partition implementation. Instead of inferring
// identities from a tile, send (original bytes, original RC136 line) through
// the same mask and grid while the full source ordinal is still available.
void route(QFile &ply, QFile &receipt, crop::Partition &proof, const QJsonObject &station, int stride) {
  const auto count = station["pointCount"].toInteger();
  proof.begin(count);
  const auto records = station["sourcePointCount"].toInteger();
  qint64 next = 0;
  for (qint64 i=0; i<records; ++i) {
    if (!(i % 8192)) poll();
    const auto raw = receipt.readLine(1024);
    const auto row = QJsonDocument::fromJson(raw).array();
    require(row.size() == 8 && row[0].toInteger(-1) == i && raw.endsWith('\n'), "station_order");
    if (row[1].isNull()) {
      require(row[7] == "invalid" || row[7] == "nonfinite", "station_order");
      continue;
    }
    require(next < count && row[1].toInteger(-1) == next && row[7] == "kept", "station_order");
    auto payload = ply.read(stride);
    require(payload.size() == stride, "station_order");
    crop::Point xyz{};
    for (int a=0; a<3; ++a)
      xyz[a] = std::bit_cast<double>(qFromLittleEndian<quint64>(payload.constData()+a*8));
    payload += raw;
    proof.append(next++, xyz, payload);
  }
  const auto totals = QJsonDocument::fromJson(receipt.readLine(1024)).object();
  require(next == count && totals["vertices"].toInteger() == count && totals["records"].toInteger() == records &&
          receipt.atEnd() && ply.atEnd(), "station_order");
  proof.finish();
}

QJsonArray checkParts(const QDir &out, const QJsonObject &manifest, const crop::Partition &proof, int stride) {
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
    require(tile["pointCount"].toInteger() == it->count && tile["cropTile"] == name, "tile_header");
    require(rows.open(QIODevice::WriteOnly | QIODevice::NewOnly), "write_failed");
    for (qint64 k=0; k<it->count; ++k) {
      if (!(k % 8192)) poll();
      const auto payload = stream.read(stride);
      require(payload.size() == stride && data.read(stride) == payload, "partition_order");
      const auto row = stream.readLine(1024);
      require(row.startsWith('[') && row.endsWith("]\n"), "partition_order");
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
    require(digest(expected.filePath(name)) == digest(other.filePath(name)), "bundle_mismatch");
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
  verifyStation({args[0],"verify","--e57",job.get("e57"),"--source-sha256",job.get("source-sha256"),
                 "--station",job.get("station"),"--ply",full,"--ply-sha256",job.get("ply-sha256"),
                 "--receipt",ledger});
  QFile ply(full), receipt(ledger);
  input(ply);
  input(receipt);
  const auto station = stationHeader(ply);
  const auto head = QJsonDocument::fromJson(receipt.readLine(1024*1024)).object();
  require(head["schema"] == "gsw.e57_structure/1" && head["stationGuid"] == station["guid"] &&
          head["fileGuid"] == station["fileGuid"], "station_identity");
  const auto count = station["pointCount"].toInteger();
  const int stride = 24 + (station["hasRgb"].toBool() ? 28 : 0) + (station["hasIntensity"].toBool() ? 10 : 0);
  gsw::crop::Request request;
  request.source = full;
  request.region = job.region;
  loadEdits(job,dir,count,request);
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
    route(ply,receipt,proof,station,stride);
    parts = checkParts(out,result.manifest,proof,stride);
  } catch (const gsw::crop::Error &) {
    throw Failure{"partition_failed"};
  }
  const bool edited = request.maskBits != 0;
  const QJsonObject lineage{{"schema","gsw.e57_crop/1"},{"station",head},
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
  require(digest(job.get("e57")) == job.pin("source") && digest(job.get("ply")) == job.pin("ply") &&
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
