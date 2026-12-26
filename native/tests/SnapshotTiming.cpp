// Standalone opt-in probe. Uses a disposable workspace, never opens a user project.
#include "WorkspaceDocument.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDataStream>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStorageInfo>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>

using namespace gsw;

namespace {
bool writeCloud(const QString &name, int mib, QString &digest) {
  QFile file(name);
  if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return false;
  const QByteArray header = "ply\nformat binary_little_endian 1.0\nelement vertex " +
      QByteArray::number(65536 * mib) +
      "\nproperty float x\nproperty float y\nproperty float z\n"
      "property uchar red\nproperty uchar green\nproperty uchar blue\nproperty uchar alpha\nend_header\n";
  QCryptographicHash reference(QCryptographicHash::Sha256);
  auto put = [&](const QByteArray &data) {
    reference.addData(data);
    return file.write(data) == data.size();
  };
  if (!put(header)) return false;
  for (int z = 0; z < mib; ++z) {
    QByteArray plane;
    plane.reserve(1024 * 1024);
    QDataStream stream(&plane, QIODevice::WriteOnly);
    stream.setByteOrder(QDataStream::LittleEndian);
    stream.setFloatingPointPrecision(QDataStream::SinglePrecision);
    for (int i = 0; i < 65536; ++i)
      stream << float(i % 256) << float(i / 256) << float(z) << quint32(0xffeeccee);
    if (plane.size() != 1024 * 1024 || !put(plane)) return false;
  }
  digest = QString::fromLatin1(reference.result().toHex());
  return file.flush();
}

// Measure synchronous calls and the time until a callback posted immediately
// before each call actually runs. No event processing inside the operation.
template<class F>
bool measure(QJsonObject &row, const QString &operation, F action) {
  QObject context;
  QElapsedTimer timer;
  qint64 delivery = -1;
  timer.start();
  QTimer::singleShot(0, &context, [&] { delivery = timer.nsecsElapsed(); });
  const qint64 start = timer.nsecsElapsed();
  if (!action()) return false;
  const qint64 end = timer.nsecsElapsed();
  QCoreApplication::processEvents();
  if (delivery < 0) return false;
  row.insert(operation, QJsonObject{{"callNs", end - start}, {"queuedNs", delivery}});
  return true;
}

bool run(const QStringList &args, QString &error) {
  const int mib = args.value(1).toInt(), rounds = args.value(2).toInt();
  if ((mib != 1 && mib != 8 && mib != 32) || rounds < 1 || rounds > 9 || args.size() > 4)
    return false;
  QTemporaryDir temp;
  if (!temp.isValid()) return false;
  QDir dir(temp.path());
  const auto root = dir.filePath("cache");
  if (!dir.mkpath("cache") || !dir.mkpath("work")) return false;
  qputenv("GSW_UNTITLED_ROOT", root.toUtf8());
  const auto cloud = dir.filePath("grid.ply");
  const auto note = dir.filePath("note.ply");
  const auto package = dir.filePath("timing.gsw");
  QString digest;
  if (!writeCloud(cloud, mib, digest)) return false;
  QFile sample(note);
  const QByteArray point = "ply\nformat ascii 1.0\nelement vertex 1\nproperty float x\n"
                           "property float y\nproperty float z\nend_header\n1 2 3\n";
  if (!sample.open(QIODevice::WriteOnly | QIODevice::NewOnly) || sample.write(point) != point.size())
    return false;
  sample.close();
  WorkspaceDocument doc;
  RecoveryStore store(root);
  if (!doc.createUntitled(dir.filePath("work"), "Timing", &error) ||
      !doc.addScenePath(cloud, &error) ||
      !doc.setSceneObjectVisibility({doc.activeSceneId()}, false) ||
      !doc.addScenePath(note, &error) || !doc.save(package, &error)) return false;

  for (int iteration = 0; iteration <= rounds; ++iteration) {
    if (!doc.setSceneTranslation({float(iteration + 1), 0, 0}, &error)) return false;
    QJsonObject row{{"iteration", iteration}, {"gridMiB", mib},
                    {"plyBytes", QFileInfo(cloud).size() + point.size()}, {"gridSHA256", digest}};
    const auto live = doc.recoveryManifestJson();
    std::optional<ProjectSnapshot> item;
    if (!measure(row, "capture", [&] {
          item = store.createProjectSnapshot(live, package, doc.rootPath(), 20, &error);
          return item.has_value();
        })) return false;
    if (!measure(row, "duplicate", [&] {
          const auto duplicate = store.createProjectSnapshot(live, package, doc.rootPath(), 20, &error);
          return duplicate && duplicate->snapshotId == item->snapshotId;
        })) return false;
    const auto state = store.projectSnapshotJson(*item, &error);
    const auto assets = QJsonDocument::fromJson(state).object().value("snapshotPlyIdentity")
                            .toObject().value("assets").toArray();
    if (assets.size() != 2 || assets.first().toObject().value("sha256") != digest ||
        assets.last().toObject().value("sha256").toString().toLatin1() !=
          QCryptographicHash::hash(point, QCryptographicHash::Sha256).toHex()) return false;
    row.insert("snapshotId", item->snapshotId);
    if (!doc.setSceneTranslation({-1, 0, 0}, &error)) return false;
    if (!measure(row, "restore", [&] { return doc.restorePackageSnapshot(state, &error); }))
      return false;
    if (doc.sceneTranslation().x() != float(iteration + 1)) return false;
    if (!measure(row, "packageSave", [&] { return doc.save({}, &error); })) return false;
    row.insert("packageBytes", QFileInfo(package).size());
    row.insert("availableBytes", QStorageInfo(temp.path()).bytesAvailable());
    QTextStream(stdout) << QJsonDocument(row).toJson(QJsonDocument::Compact) << Qt::endl;
  }
  // Optional copy for a separate desktop run. QFile::copy refuses existing output.
  return args.size() < 4 || QFile::copy(package, args.at(3));
}
} // namespace

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  QString error;
  if (run(app.arguments(), error)) return 0;
  QTextStream(stderr) << "gsw_snapshot_timing {1|8|32} rounds(1-9) [new.gsw]\n" << error << Qt::endl;
  return 1;
}
