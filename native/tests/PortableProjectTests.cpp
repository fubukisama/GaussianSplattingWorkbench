#include "WorkspaceDocument.h"
#include "SnapshotPlyIdentity.h"
#include "ExternalBackupStore.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTest>
#include <QDataStream>
#include <QSignalSpy>
#include <QCoreApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QSet>
using gsw::WorkspaceDocument;
namespace {
bool put(const QString &path,const QByteArray &bytes) {
  if(!QDir().mkpath(QFileInfo(path).absolutePath()))return false;
  QFile f(path); return f.open(QIODevice::WriteOnly) && f.write(bytes)==bytes.size();
}
QByteArray bytes(const QString &path) {QFile f(path);return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();}
QString hash(const QByteArray &b) {
  return QString::fromLatin1(QCryptographicHash::hash(b,QCryptographicHash::Sha256).toHex());
}
const QByteArray ply="ply\nformat ascii 1.0\ncomment TextureFile detail.png\nelement vertex 1\nproperty float x\nproperty float y\nproperty float z\nend_header\n1 2 3\n";
}
class PackageObservation : public QObject {
  Q_OBJECT
private slots:
  void historySelectionChecksOnlyLocalPlyPresence() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath("model/layer.ply");
    const QString root = dir.path();
    QJsonObject state{{"rootPath",root},{"scenePath","model/layer.ply"}};
    const auto notice = [&] { return gsw::portable::snapshotSelectionNotice(state, root); };
    const auto legacy = gsw::snapshotPly::notice(state);
    QVERIFY(!legacy.isEmpty());
    QVERIFY(notice() != legacy && notice().contains(legacy));
    QVERIFY(put(path, ply));
    QCOMPARE(notice(), legacy);
    QString error;
    const QJsonObject asset{{"bytes", ply.size()}, {"sha256", hash(ply)},
                            {"index", -1}, {"layerId", ""}};
    state[gsw::snapshotPly::key] = QJsonObject{{"version", 1}, {"assets", QJsonArray{asset}}};
    const auto pending = notice();
    QCOMPARE(pending, gsw::snapshotPly::notice(state));
    QVERIFY(QFile::rename(path, path + ".held"));
    QVERIFY(notice() != pending);
    QVERIFY(!gsw::snapshotPly::verify(state, root, &error));
    QVERIFY(put(path, QByteArray(ply).replace("1 2 3", "1 2 4")));
    QCOMPARE(notice(), pending);
    QVERIFY(!gsw::snapshotPly::verify(state, root, &error));
    QVERIFY(QFile::remove(path) && QFile::rename(path + ".held", path));
    QCOMPARE(notice(), pending);
    QVERIFY(gsw::snapshotPly::verify(state, root, &error));
    state.remove(gsw::snapshotPly::key);
    for (const auto &external : {dir.filePath("missing.ply"), QString("../missing.ply")}) {
      state["scenePath"] = external;
      QCOMPARE(notice(), legacy);
    }
    state["scenePath"] = "missing.ply";
    state["rootPath"] = "different";
    QCOMPARE(notice(), legacy);
    state["rootPath"] = root;
    state["sceneCollection"] = QJsonObject{{"objects", QJsonArray{
      QJsonObject{{"path","model/layer.ply"}}, QJsonObject{{"path","inactive.ply"}}}}};
    QVERIFY(notice() != legacy && notice().contains(legacy));
  }

  void unpackagedLayerTakesPriorityOverMissingWorkingPly() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto marker = QStringLiteral("unavailable-history/0123456789abcdef01234567");
    const QJsonArray layers{QJsonObject{{"path", "missing.ply"}}, QJsonObject{{"path", marker}}};
    const QJsonObject state{{"rootPath", dir.path()}, {"scenePath", "missing.ply"},
                            {"sceneCollection", QJsonObject{{"objects", layers}}}};
    const auto blocked = gsw::snapshotPly::notice(QJsonObject{{"scenePath", marker}});
    QVERIFY(!blocked.isEmpty());
    QCOMPARE(gsw::portable::snapshotSelectionNotice(state, dir.path()), blocked);
    QVERIFY(put(dir.filePath("missing.ply"), ply));
    QCOMPARE(gsw::portable::snapshotSelectionNotice(state, dir.path()), blocked);
    QString error;
    QVERIFY(!gsw::snapshotPly::verify(state, dir.path(), &error));
    QCOMPARE(error, blocked);
  }

  void unavailableHistoryModelPreservesEdits() {
    QTemporaryDir t;
    QVERIFY(t.isValid());
    const QDir d(t.path());
    QVERIFY(d.mkpath("cache") && d.mkpath("work") && d.mkpath("moved"));
    qputenv("GSW_UNTITLED_ROOT", d.filePath("cache").toUtf8());
    const auto first = d.filePath("saved.gsw");
    const auto moved = d.filePath("moved/copy.gsw");
    const auto original = d.filePath("original.ply");
    const auto temporary = d.filePath("temporary.ply");
    const auto edit = d.filePath("edit.ply");
    const QByteArray model = "ply\nformat ascii 1.0\nelement vertex 1\nproperty float x\n"
                             "property float y\nproperty float z\nend_header\n1 2 3\n";
    const auto external = QByteArray(model).replace("1 2 3", "2 3 4");
    QVERIFY(put(original, model) && put(temporary, external) && put(edit, model));
    QString error;
    gsw::RecoveryStore store(d.filePath("cache"));
    WorkspaceDocument doc;
    QVERIFY(doc.createUntitled(d.filePath("work"), "source", &error));
    QVERIFY(doc.addScenePath(original, &error));
    QVERIFY2(doc.save(first, &error), qPrintable(error));
    const auto saved = bytes(first);
    const auto take = [&] {
      return store.createProjectSnapshot(doc.recoveryManifestJson(), first, doc.rootPath(), 20, &error);
    };
    const auto good = take();
    QVERIFY(good);
    // An inactive layer is not covered by checking only scenePath.
    QVERIFY(doc.addScenePath(temporary, &error, false));
    const auto transient = take();
    QVERIFY(transient);
    QVERIFY(doc.restorePackageSnapshot(store.projectSnapshotJson(*good), &error));
    QVERIFY2(doc.save(moved, &error), qPrintable(error));
    WorkspaceDocument opened;
    QVERIFY2(opened.load(moved, &error), qPrintable(error));
    const auto archive = bytes(moved);
    const auto list = store.projectSnapshots(opened.rootPath(), &error);
    QCOMPARE(list.size(), 2);
    QVERIFY(opened.addScenePath(edit, &error));
    const auto current = opened.sceneCollectionJson();
    const auto manifest = bytes(opened.workingManifestPath());
    QSignalSpy changed(&opened, &WorkspaceDocument::changed);
    QByteArray available;
    for (const auto &item : list) {
      const auto state = store.projectSnapshotJson(item, &error);
      if (item.snapshotId == good->snapshotId) {
        available = state;
        continue;
      }
      QCOMPARE(item.snapshotId, transient->snapshotId);
      const auto history = bytes(item.snapshotPath);
      auto record = QJsonDocument::fromJson(state).object();
      const auto objects = record["sceneCollection"].toObject()["objects"].toArray();
      QVERIFY(objects.at(1).toObject()["path"].toString().startsWith("unavailable-history/"));
      QVERIFY(record.contains(gsw::snapshotPly::key));
      const auto notice = gsw::snapshotPly::notice(record);
      QVERIFY(!notice.isEmpty());
      for (bool legacy : {false, true}) {
        if (legacy) record.remove(gsw::snapshotPly::key);
        error.clear();
        QCOMPARE(gsw::snapshotPly::notice(record), notice);
        QVERIFY(!opened.restorePackageSnapshot(QJsonDocument(record).toJson(), &error));
        QCOMPARE(error, notice);
        QCOMPARE(changed.count(), 0);
        QVERIFY(opened.isModified());
        QCOMPARE(opened.sceneCollectionJson(), current);
        QCOMPARE(bytes(opened.workingManifestPath()), manifest);
        QCOMPARE(bytes(item.snapshotPath), history);
        QCOMPARE(bytes(moved), archive);
      }
    }
    QVERIFY2(opened.restorePackageSnapshot(available, &error), qPrintable(error));
    QCOMPARE(opened.sceneObjects().size(), 1);
    QCOMPARE(bytes(opened.scenePath()), model);
    QCOMPARE(bytes(first), saved);
    QCOMPARE(bytes(temporary), external);
    QCOMPARE(bytes(edit), model);
  }

  void snapshotPlyAfterSaveAs() {
    QTemporaryDir t;
    QVERIFY(t.isValid());
    QDir d(t.path());
    QVERIFY(d.mkpath("cache") && d.mkpath("work") && d.mkpath("moved"));
    qputenv("GSW_UNTITLED_ROOT", d.filePath("cache").toUtf8());
    const auto original = d.filePath("source/panel.PLY");
    const auto first = d.filePath("first.gsw");
    const auto copy = d.filePath("second.gsw");
    const auto moved = d.filePath("moved/project.gsw");
    const auto note = d.filePath("note.ply");
    const QByteArray model = "ply\nformat ascii 1.0\nelement vertex 3\nproperty float x\n"
                             "property float y\nproperty float z\nend_header\n0 0 0\n1 0 0\n0 1 0\n";
    const auto different = QByteArray(model).replace("1 0 0", "2 0 0");
    QCOMPARE(different.size(), model.size());
    QVERIFY(different != model);
    QVERIFY(put(original, model) && put(note, different));
    QString error;
    gsw::RecoveryStore store(d.filePath("cache"));
    WorkspaceDocument doc;
    QVERIFY(doc.createUntitled(d.filePath("work"), "source", &error));
    QVERIFY(doc.addScenePath(note, &error));
    QVERIFY2(doc.save(first, &error), qPrintable(error));
    const auto before = bytes(first);
    // Capture a linked layer before Save As adopts it into a different root.
    QVERIFY(doc.addScenePath(original, &error));
    QVERIFY(doc.setSceneObjectVisibility({doc.activeSceneId()}, false));
    const auto item = store.createProjectSnapshot(doc.recoveryManifestJson(), first, doc.rootPath(), 20, &error);
    QVERIFY2(item, qPrintable(error));
    const auto captured = QJsonDocument::fromJson(store.projectSnapshotJson(*item)).object();
    QVERIFY2(doc.save(copy, &error), qPrintable(error));
    QVERIFY(QFile::copy(copy, moved));
    WorkspaceDocument opened;
    QVERIFY2(opened.load(moved, &error), qPrintable(error));
    const auto list = store.projectSnapshots(opened.rootPath(), &error);
    QCOMPARE(list.size(), 1);
    QCOMPARE(list.first().snapshotId, item->snapshotId);
    const auto state = store.projectSnapshotJson(list.first(), &error);
    const auto saved = QJsonDocument::fromJson(state).object();
    const auto path = opened.sceneObjects().at(1).path;
    QVERIFY(path != original && path != doc.sceneObjects().at(1).path);
    QCOMPARE(bytes(path), model);
    const auto extra = d.filePath("unsaved.ply");
    QVERIFY(put(extra, model) && opened.addScenePath(extra, &error));
    QVERIFY(opened.setSceneTranslation({1, 2, 3}, &error));
    const auto current = opened.sceneCollectionJson();
    const auto checkpoint = bytes(opened.workingManifestPath());
    const auto archive = bytes(moved), history = bytes(list.first().snapshotPath);
    QSignalSpy changed(&opened, &WorkspaceDocument::changed);
    QVERIFY(put(path, different));
    QVERIFY(!opened.restorePackageSnapshot(state, &error));
    QVERIFY2(error.contains("panel.PLY"), qPrintable(error));
    const auto identity = saved.value("snapshotPlyIdentity").toObject();
    QCOMPARE(captured.value("snapshotPlyIdentity").toObject(), identity);
    QCOMPARE(identity.value("version").toInt(), 1);
    const auto assets = identity.value("assets").toArray();
    QCOMPARE(assets.size(), 2);
    QCOMPARE(assets.at(1).toObject().value("sha256").toString(), hash(model));
    QCOMPARE(assets.at(0).toObject().value("sha256").toString(), hash(different));
    QVERIFY(!opened.restorePackageSnapshot(state, &error));
    QCOMPARE(bytes(path), different);
    QVERIFY(QFile::rename(path, d.filePath("other-copy.PLY")));
    QVERIFY(!opened.restorePackageSnapshot(state, &error));
    QVERIFY(put(path, model.chopped(7)));
    QVERIFY(!opened.restorePackageSnapshot(state, &error));
    QVERIFY(put(path, model));
    for (const auto &bad : {QJsonObject{{"version", 2}, {"assets", assets}},
                            QJsonObject{{"version", 1}, {"assets", QJsonArray{assets.at(0)}}}}) {
      auto incomplete = saved;
      incomplete["snapshotPlyIdentity"] = bad;
      QVERIFY(!opened.restorePackageSnapshot(QJsonDocument(incomplete).toJson(), &error));
    }
    QCOMPARE(changed.count(), 0);
    QCOMPARE(opened.sceneCollectionJson(), current);
    QVERIFY(opened.isModified());
    QCOMPARE(bytes(opened.workingManifestPath()), checkpoint);
    QCOMPARE(bytes(moved), archive);
    QCOMPARE(bytes(copy), archive);
    QCOMPARE(bytes(list.first().snapshotPath), history);
    QCOMPARE(bytes(first), before);
    QCOMPARE(bytes(original), model);
    QVERIFY2(opened.restorePackageSnapshot(state, &error), qPrintable(error));
    QCOMPARE(opened.sceneObjects().size(), 2);
    QVERIFY(!QJsonDocument::fromJson(bytes(opened.workingManifestPath())).object().contains("snapshotPlyIdentity"));
    auto legacy = saved;
    legacy.remove("snapshotPlyIdentity");
    QVERIFY2(opened.restorePackageSnapshot(QJsonDocument(legacy).toJson(), &error), qPrintable(error));
    QCOMPARE(bytes(moved), archive);
  }

  void snapshotDigestTail_data() {
    QTest::addColumn<int>("fileBytes");
    QTest::newRow("before-block") << 65535;
    QTest::newRow("exact-block") << 65536;
    QTest::newRow("one-byte-tail") << 65537;
    QTest::newRow("two-blocks-and-tail") << 131073;
  }

  void snapshotDigestTail() {
    QFETCH(int, fileBytes);
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QDir dir(temp.path());
    const auto source = dir.filePath("cloud.ply");
    const auto manifest = dir.filePath("original.gsw.json");
    const auto restored = dir.filePath("restored.gsw.json");
    const int count = (fileBytes - 256) / 12;
    const QByteArray prefix = "ply\nformat binary_little_endian 1.0\ncomment ";
    const QByteArray suffix = "\nelement vertex " + QByteArray::number(count) +
                              "\nproperty float x\nproperty float y\nproperty float z\nend_header\n";
    const QByteArray original = prefix + QByteArray(fileBytes - 12 * count - prefix.size() - suffix.size(), 'a') +
                                suffix + QByteArray(12 * count, '\0');
    QCOMPARE(original.size(), fileBytes);
    const QJsonObject state{{"schemaVersion", 1}, {"rootPath", "."}, {"scenePath", "cloud.ply"}};
    const auto json = QJsonDocument(state).toJson();
    QVERIFY(put(manifest, json) && put(source, original));
    QString error;
    gsw::RecoveryStore store(dir.filePath("cache"));
    const auto item = store.createProjectSnapshot(manifest, dir.path(), 2, &error);
    QVERIFY2(item, qPrintable(error));
    const auto history = bytes(item->snapshotPath);
    const auto saved = QJsonDocument::fromJson(store.projectSnapshotJson(*item, &error)).object();
    const auto list = saved.value("snapshotPlyIdentity").toObject().value("assets").toArray();
    QCOMPARE(list.size(), 1);
    QCOMPARE(list.first().toObject().value("sha256").toString(), hash(original));
    // Only the last byte changes. The final Z is now 2.0f instead of 0.0f.
    auto alternate = original;
    alternate[alternate.size() - 1] = char(0x40);
    QVERIFY(put(source, alternate));
    QVERIFY(WorkspaceDocument::inspectPly(source).valid);
    QVERIFY(!store.restoreProjectSnapshot(*item, restored, &error));
    QVERIFY(!QFileInfo::exists(restored));
    QCOMPARE(bytes(source), alternate);
    QCOMPARE(bytes(item->snapshotPath), history);
    QCOMPARE(bytes(manifest), json);
    QVERIFY(put(source, original));
    QVERIFY2(store.restoreProjectSnapshot(*item, restored, &error), qPrintable(error));
    QCOMPARE(QJsonDocument::fromJson(bytes(restored)).object(), state);
  }

  void snapshotPlyLegacyJson() {
    QTemporaryDir t;
    QVERIFY(t.isValid());
    QDir d(t.path());
    const auto project = d.filePath("source.gsw.json"), model = d.filePath("scan.ply");
    const auto target = d.filePath("restored.gsw.json");
    const auto original = QByteArray(ply).replace("comment TextureFile detail.png\n", "");
    const auto other = QByteArray(original).replace("1 2 3", "4 5 6");
    const QJsonObject state{{"schemaVersion", 1}, {"rootPath", "."}, {"scenePath", "scan.ply"}};
    const auto source = QJsonDocument(state).toJson();
    QVERIFY(put(project, source) && put(model, original));
    gsw::RecoveryStore store(d.filePath("cache"));
    QString error;
    const auto item = store.createProjectSnapshot(project, d.path(), 1, &error);
    QVERIFY2(item, qPrintable(error));
    const auto history = bytes(item->snapshotPath);
    QVERIFY(put(model, other));
    QVERIFY(!store.restoreProjectSnapshot(*item, target, &error));
    QVERIFY(!QFileInfo::exists(target));
    QCOMPARE(bytes(model), other);
    QCOMPARE(bytes(project), source);
    const auto duplicate = store.createProjectSnapshot(project, d.path(), 1, &error);
    QVERIFY(duplicate);
    QCOMPARE(duplicate->snapshotId, item->snapshotId);
    auto missing = state;
    missing["scenePath"] = "missing.ply";
    QVERIFY(!store.createProjectSnapshot(QJsonDocument(missing).toJson(), project, d.path(), 1, &error));
    QCOMPARE(bytes(item->snapshotPath), history);
    QVERIFY(put(model, original));
    QVERIFY(!store.restoreProjectSnapshot(*item, project, &error));
    QCOMPARE(bytes(project), source);
    QVERIFY2(store.restoreProjectSnapshot(*item, target, &error), qPrintable(error));
    QCOMPARE(QJsonDocument::fromJson(bytes(target)).object(), state);
    QCOMPARE(bytes(item->snapshotPath), history);
  }

  void interruptedWorkingCopy_data() {
    QTest::addColumn<QByteArray>("model");
    QTest::addColumn<int>("missing");
    QTest::addColumn<bool>("legacy");
    const QByteArray mesh =
        "ply\nformat binary_little_endian 1.0\nelement vertex 4\n"
        "property float x\nproperty float y\nproperty float z\n"
        "element face 2\nproperty list uchar int vertex_indices\nend_header\n";
    const auto binary = [&](bool bigEndian) {
      QByteArray bytes = mesh;
      if (bigEndian) bytes.replace("little_endian","big_endian").replace("uchar int","ushort int");
      QDataStream out(&bytes, QIODevice::Append);
      out.setByteOrder(bigEndian ? QDataStream::BigEndian : QDataStream::LittleEndian);
      out.setFloatingPointPrecision(QDataStream::SinglePrecision);
      for (float v : {0.f,0.f,0.f,3.f,0.f,0.f,2.f,2.f,0.f,0.f,1.f,0.f}) out << v;
      for (int i : {1, 2}) {
        if (bigEndian) out << quint16(3);
        else out << quint8(3);
        out << 0 << i << i + 1;
      }
      return bytes;
    };
    const auto panel = binary(false);
    QCOMPARE(panel.size(), 243);
    QTest::newRow("binary-header") << panel << 90 << false;
    QTest::newRow("binary-vertices") << panel << 61 << false;
    QTest::newRow("binary-final-index") << panel << 1 << false;
    QTest::newRow("legacy-scenePath") << panel << 61 << true;
    QTest::newRow("big-endian-face") << binary(true) << 4 << false;
    QByteArray text = mesh;
    text.replace("binary_little_endian","ascii");
    text += "0 0 0\n3 0 0\n\n2\t2 0\n0 1 0\n3 0 1 2\n3.0 0 2 3";
    QTest::newRow("ascii-vertices") << text << 21 << false;
    QTest::newRow("ascii-final-index") << text << 2 << false;
  }

  void interruptedWorkingCopy() {
    QFETCH(QByteArray,model);
    QFETCH(int,missing);
    QFETCH(bool,legacy);
    QTemporaryDir t;
    QVERIFY(t.isValid());
    QDir d(t.path());
    QVERIFY(d.mkpath("cache") && d.mkpath("work"));
    qputenv("GSW_UNTITLED_ROOT", d.filePath("cache").toUtf8());
    const auto original = d.filePath("input/panel.PLY");
    const auto project = d.filePath("current.gsw");
    const auto target = d.filePath("copy.gsw");
    const auto point = d.filePath("input/note.ply");
    QVERIFY(put(original, model));
    QVERIFY(put(point, "ply\nformat ascii 1.0\nelement vertex 1\nproperty float x\n"
                       "property float y\nproperty float z\nend_header\n1 2 3"));
    QString error;
    WorkspaceDocument doc;
    QVERIFY(doc.createUntitled(d.filePath("work"), "test", &error));
    QVERIFY(doc.addScenePath(original, &error));
    if (!legacy) {
      QVERIFY(doc.setSceneObjectVisibility({doc.activeSceneId()}, false));
      QVERIFY(doc.addScenePath(point, &error));
    }
    QVERIFY2(doc.save(project, &error), qPrintable(error));
    const auto working = doc.sceneObjects().first().path;
    auto state = QJsonDocument::fromJson(doc.recoveryManifestJson()).object();
    if (legacy) state.remove("sceneCollection");
    gsw::RecoveryStore store(d.filePath("cache"));
    const auto item = store.createProjectSnapshot(QJsonDocument(state).toJson(), project, doc.rootPath(), 20, &error);
    QVERIFY2(item, qPrintable(error));
    const auto snapshot = store.projectSnapshotJson(*item, &error);
    QVERIFY(!snapshot.isEmpty());
    const auto history = bytes(item->snapshotPath), saved = bytes(project);
    QVERIFY(QFile::copy(project, target));
    const auto extra = d.filePath("input/unsaved.ply");
    QVERIFY(QFile::copy(point, extra));
    QVERIFY(doc.addScenePath(extra, &error));
    QVERIFY(doc.setSceneTranslation({2, 3, 4}, &error));
    const auto active = doc.activeSceneId();
    const auto layers = doc.sceneCollectionJson();
    const auto checkpoint = bytes(doc.workingManifestPath());
    QSignalSpy changed(&doc, &WorkspaceDocument::changed);
    QVERIFY(put(working, model.chopped(missing)));
    QVERIFY(!doc.restorePackageSnapshot(snapshot, &error));
    QVERIFY2(error.contains("panel.PLY"), qPrintable(error));
    for (const auto &dest : {QString(), target}) {
      QVERIFY(!doc.save(dest, &error));
      QVERIFY2(error.contains("panel.PLY"), qPrintable(error));
    }
    QCOMPARE(changed.count(), 0);
    QCOMPARE(doc.activeSceneId(), active);
    QCOMPARE(doc.sceneCollectionJson(), layers);
    QVERIFY(doc.isModified());
    QCOMPARE(bytes(project), saved);
    QCOMPARE(bytes(target), saved);
    QCOMPARE(bytes(item->snapshotPath), history);
    QCOMPARE(bytes(doc.workingManifestPath()), checkpoint);
    QCOMPARE(bytes(working), model.chopped(missing));
    QCOMPARE(bytes(original), model);
    QVERIFY(put(working, model));
    QVERIFY2(doc.restorePackageSnapshot(snapshot, &error), qPrintable(error));
    QCOMPARE(doc.sceneObjects().size(), legacy ? 1 : 2);
    QCOMPARE(bytes(doc.sceneObjects().first().path), model);
    QVERIFY2(doc.save({}, &error), qPrintable(error));
  }

  void cancelDuringAsciiPreflight() {
    QTemporaryDir t;
    QVERIFY(t.isValid());
    QDir d(t.path());
    QVERIFY(d.mkpath("cache") && d.mkpath("work"));
    qputenv("GSW_UNTITLED_ROOT", d.filePath("cache").toUtf8());
    WorkspaceDocument doc;
    QString error;
    const auto project = d.filePath("points.gsw");
    QVERIFY(doc.createUntitled(d.filePath("work"), "points", &error));
    QVERIFY(doc.save(project, &error));
    const auto before = bytes(project), checkpoint = bytes(doc.workingManifestPath());
    const auto model = QDir(doc.rootPath()).filePath("output/points.ply");
    QVERIFY(put(model, "ply\nformat ascii 1.0\nelement vertex 20000\nproperty float x\n"
                       "property float y\nproperty float z\nend_header\n" + QByteArray("1 2 3\n").repeated(20000)));
    QVERIFY(doc.addScenePath(model, &error));
    int polls = 0;
    doc.setPackageProgress([&](qint64, qint64 total) { return total || ++polls < 2; });
    QVERIFY(!doc.save({}, &error));
    QCOMPARE(polls, 2);
    QCOMPARE(bytes(project), before);
    QCOMPARE(bytes(doc.workingManifestPath()), checkpoint);
    QVERIFY(doc.isModified());
    doc.setPackageProgress({});
    QVERIFY2(doc.save({}, &error), qPrintable(error));
  }

  void emptyProjectAndZeroVertexHistory() {
    QTemporaryDir t;
    QVERIFY(t.isValid());
    QDir d(t.path());
    QVERIFY(d.mkpath("cache") && d.mkpath("work"));
    qputenv("GSW_UNTITLED_ROOT", d.filePath("cache").toUtf8());
    WorkspaceDocument doc;
    QString error;
    QVERIFY(doc.createUntitled(d.filePath("work"), "empty", &error));
    QVERIFY(doc.save(d.filePath("empty.gsw"), &error));
    const auto empty = doc.recoveryManifestJson();
    const auto path = QDir(doc.rootPath()).filePath("output/empty.ply");
    QVERIFY(put(path, "ply\nformat binary_little_endian 1.0\nelement vertex 0\n"
                      "property float x\nproperty float y\nproperty float z\nend_header\n"));
    QVERIFY(doc.addScenePath(path, &error));
    const auto zero = doc.recoveryManifestJson();
    QVERIFY2(doc.save({}, &error), qPrintable(error));
    // A failed history restore must leave even a clean project clean.
    const auto working = doc.workingManifestPath();
    const auto checkpoint = bytes(working), archive = bytes(doc.projectFilePath());
    const auto current = doc.sceneCollectionJson();
    QVERIFY(!doc.isModified() && !checkpoint.isEmpty() && !archive.isEmpty());
    QSignalSpy changed(&doc, &WorkspaceDocument::changed);
    QSignalSpy modified(&doc, &WorkspaceDocument::modifiedChanged);
    QVERIFY(QFile::rename(working, working + ".held") && d.mkdir(working));
    error.clear();
    QVERIFY(!doc.restorePackageSnapshot(empty, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(d.rename(working, working + ".empty") && QFile::rename(working + ".held", working));
    QCOMPARE(bytes(working), checkpoint);
    QCOMPARE(bytes(doc.projectFilePath()), archive);
    QCOMPARE(doc.sceneCollectionJson(), current);
    QVERIFY(!doc.isModified());
    QCOMPARE(changed.count(), 0);
    QCOMPARE(modified.count(), 0);
    error.clear();
    QVERIFY2(doc.restorePackageSnapshot(empty, &error), qPrintable(error));
    QVERIFY(doc.isModified());
    QCOMPARE(changed.count(), 1);
    QCOMPARE(modified.count(), 1);
    QVERIFY(doc.sceneObjects().isEmpty());
    QVERIFY2(doc.restorePackageSnapshot(zero, &error), qPrintable(error));
    QCOMPARE(doc.sceneObjects().size(), 1);
    QCOMPARE(doc.sceneMetadata().vertexCount, 0);
  }

  void implicitMeshTextureMovesOnlyWithIndexedUVs() {
    QTemporaryDir t; QVERIFY(t.isValid()); QDir d(t.path());
    QVERIFY(d.mkpath("cache")); QVERIFY(d.mkpath("work")); QVERIFY(d.mkpath("external"));
    qputenv("GSW_UNTITLED_ROOT",d.filePath("cache").toUtf8());
    const auto pkg=d.filePath("mesh.gsw");
    const auto path=d.filePath("external/wall.v2.ply");
    const QByteArray base="ply\nformat ascii 1.0\nelement vertex 3\nproperty float x\nproperty float y\n"
        "property float z\nelement face 1\nproperty list uchar int vertex_index\n";
    const QByteArray body="end_header\n0 0 0\n1 0 0\n0 1 0\n3 0 1 2";
    const QByteArray ppm="P3\n1 1\n255\n0 255 0\n";
    QVERIFY(put(d.filePath("external/wall.v2.ppm"),ppm));
    QVERIFY(put(d.filePath("external/other.ppm"),ppm));
    WorkspaceDocument doc; QString error;
    QVERIFY(put(path,base+body+"\n"));
    QVERIFY(doc.createUntitled(d.filePath("work"),"model",&error)); QVERIFY(doc.addScenePath(path,&error));
    QVERIFY2(doc.save(d.filePath("bare.gsw"),&error),qPrintable(error));
    QVERIFY(!QFileInfo::exists(QFileInfo(doc.scenePath()).dir().filePath("wall.v2.ppm")));
    const auto model=base+"property list uchar float texture_uv\n"+body+" 6 0 0 1 0 0 1\n";
    QVERIFY(put(path,model));
    WorkspaceDocument textured; QVERIFY(textured.createUntitled(d.filePath("work"),"uv",&error));
    QVERIFY(textured.addScenePath(path,&error));
    QVERIFY2(textured.save(pkg,&error),qPrintable(error)); QVERIFY(d.rename("external","offline"));
    WorkspaceDocument opened; QVERIFY2(opened.load(pkg,&error),qPrintable(error));
    const auto folder=QFileInfo(opened.scenePath()).dir();
    QCOMPARE(bytes(opened.scenePath()),model);
    QCOMPARE(bytes(folder.filePath("wall.v2.ppm")),ppm);
    QVERIFY(!QFileInfo::exists(folder.filePath("other.ppm")));
  }
  void damagedDatasetKeepsLastSave_data() {
    QTest::addColumn<QString>("damage");
    QTest::newRow("missing-view") << QStringLiteral("missing");
    QTest::newRow("same-size-view") << QStringLiteral("changed");
    QTest::newRow("missing-original") << QStringLiteral("original");
  }
  void damagedDatasetKeepsLastSave() {
    QFETCH(QString,damage);
    QTemporaryDir t; QVERIFY(t.isValid()); QDir d(t.path());
    QVERIFY(d.mkpath("cache")); QVERIFY(d.mkpath("work"));
    qputenv("GSW_UNTITLED_ROOT",d.filePath("cache").toUtf8());
    const auto dataset=d.filePath(QStringLiteral("外部/撮影"));
    const auto pkg=d.filePath(QStringLiteral("移動.gsw"));
    const QString id(64,QLatin1Char('a'));
    const auto digest=QString::fromLatin1(QCryptographicHash::hash("test",QCryptographicHash::Sha256).toHex());
    const QJsonObject manifest{{"schema","gsw.camera_dataset/1"},{"pose_policy","locked"},{"data_identity",id},
        {"views",QJsonArray{QJsonObject{{"image_path","train/a.png"}},QJsonObject{{"image_path","test/a.png"},{"sha256",digest}}}}};
    const QJsonObject info{{"version",1},{"schema","gsw.camera_dataset/1"},{"metadataPath","camera_dataset.json"},
                           {"posePolicy","locked"},{"dataIdentity",id},{"blocked",false}};
    const bool raw=damage=="original";
    if(raw){
      const QJsonObject record{{"kind","image"},{"archivePath","source/originals/a.png"},{"byteSize",4}};
      const QJsonObject media{{"version",1},{"files",QJsonArray{record}}};
      QVERIFY(put(dataset+"/source/metadata_manifest.json",QJsonDocument(media).toJson()));
      QVERIFY(put(dataset+"/source/originals/a.png","test"));
    }else{
      QVERIFY(put(dataset+"/camera_dataset.json",QJsonDocument(manifest).toJson()));
      QVERIFY(put(dataset+"/camera_dataset_info.json",QJsonDocument(info).toJson()));
    }
    QVERIFY(put(dataset+"/train/a.png","train")); QVERIFY(put(dataset+"/test/a.png","test"));
    WorkspaceDocument owner; QString error;
    QVERIFY(owner.createUntitled(d.filePath("work"),"capture",&error));
    QVERIFY(owner.setDatasetPath(dataset,&error));
    QVERIFY2(owner.save(pkg,&error),qPrintable(error));
    const auto before=bytes(pkg), checkpoint=bytes(owner.workingManifestPath());
    const auto relative=raw?QStringLiteral("/source/originals/a.png"):QStringLiteral("/test/a.png");
    const auto photo=owner.datasetPath()+relative, offline=d.filePath("offline.png");
    QVERIFY(QFile::rename(photo,offline));
    if(damage=="changed")QVERIFY(put(photo,"TEST"));
    const bool saved=owner.save({},&error);
    QVERIFY2(!saved,qPrintable(QString("published damaged dataset, replaced previous bytes=%1, views=%2")
                                .arg(bytes(pkg)!=before).arg(owner.imageCount())));
    QVERIFY(!error.isEmpty()); QCOMPARE(bytes(pkg),before);
    QCOMPARE(bytes(owner.workingManifestPath()),checkpoint);
    WorkspaceDocument copy; QVERIFY2(copy.load(pkg,&error),qPrintable(error));
    if(!raw){QCOMPARE(copy.imageCount(),2); QCOMPARE(copy.cameraDatasetIdentity(),id);}
    QCOMPARE(bytes(copy.datasetPath()+relative),QByteArray("test"));
    if(damage=="changed")QVERIFY(QFile::rename(photo,d.filePath("changed.png")));
    QVERIFY(QFile::rename(offline,photo));
    QVERIFY2(owner.save({},&error),qPrintable(error));
  }

  void changedLasPairKeepsLastSave_data() {
    QTest::addColumn<bool>("saveAs");
    QTest::addColumn<bool>("survey");
    QTest::newRow("survey-save") << false << true;
    QTest::newRow("working-save") << false << false;
    QTest::newRow("survey-save-as") << true << true;
    QTest::newRow("working-save-as") << true << false;
  }

  void changedLasPairKeepsLastSave() {
    QFETCH(bool, saveAs);
    QFETCH(bool, survey);
    QTemporaryDir t;
    QVERIFY(t.isValid());
    QDir d(t.path());
    QVERIFY(d.mkpath("work") && d.mkpath("cache") && d.mkpath("moved"));
    qputenv("GSW_UNTITLED_ROOT", d.filePath("cache").toUtf8());

    // One LAS 1.2 format-0 return at the origin, intensity 7, and its working PLY.
    QByteArray raw(94, '\0');
    raw.replace(0, 4, "LASF");
    raw[24] = 1;
    raw[25] = 2;
    {
      QDataStream out(&raw, QIODevice::Append);
      out.setByteOrder(QDataStream::LittleEndian);
      out << quint16(227) << quint32(227) << quint32(0) << quint8(0) << quint16(20)
          << quint32(1) << quint32(1) << quint32(0) << quint32(0) << quint32(0) << quint32(0)
          << 0.01 << 0.01 << 0.01;
      for (int i = 0; i < 9; ++i) out << 0.0; // offsets and bounds
      out << qint32(0) << qint32(0) << qint32(0) << quint16(7) << quint8(9)
          << quint8(0) << qint8(0) << quint8(0) << quint16(0);
      QCOMPARE(out.status(), QDataStream::Ok);
    }
    QCOMPARE(raw.size(), 227 + 20);
    QByteArray model = "ply\nformat binary_little_endian 1.0\nelement vertex 1\n"
        "property double x\nproperty double y\nproperty double z\nproperty ushort intensity\n"
        "property uchar gsw_point_intensity_code\nproperty uchar classification\n"
        "property uchar return_number\nproperty uchar number_of_returns\nproperty ushort point_source_id\nend_header\n";
    model += QByteArray(24, '\0') + QByteArray::fromHex("0700800001010000");
    const QJsonObject metadata{{"schema", "gsw.las_points/1"}, {"name", "survey.las"},
        {"pointCount", 1}, {"hasIntensity", true}, {"sourceSha256", hash(raw)}, {"workingSha256", hash(model)}};
    const auto path = d.filePath("work/las-points-test/points.ply");
    const auto blob = [](const QString &p) { return QFileInfo(p).dir().filePath("source.lasblob"); };
    QVERIFY(put(path, model) && put(blob(path), raw));
    const auto first = d.filePath("original.gsw"), moved = d.filePath("moved/survey.gsw");
    const auto target = saveAs ? d.filePath("other.gsw") : moved;
    WorkspaceDocument owner, doc;
    QString error;
    QVERIFY(owner.createUntitled(d.filePath("work"), "survey", &error));
    QVERIFY2(owner.adoptLasPointCloud(path, metadata, true, true, &error), qPrintable(error));
    QVERIFY2(owner.save(first, &error), qPrintable(error));
    const auto original = bytes(first);
    QVERIFY(QFile::copy(first, moved));
    if (saveAs) QVERIFY(QFile::copy(first, target));
    QVERIFY2(doc.load(moved, &error), qPrintable(error));
    QCOMPARE(doc.sceneObjects().size(), 1);
    QCOMPARE(doc.sceneObjects().constFirst().lasCloud, metadata);
    QVERIFY(doc.setSceneTranslation({1, 2, 3}, &error));
    const auto root = doc.rootPath(), checkpoint = doc.workingManifestPath();
    const auto prior = bytes(checkpoint);
    QVERIFY(!prior.isEmpty());
    const auto file = survey ? blob(doc.scenePath()) : doc.scenePath();
    const auto good = survey ? raw : model;
    QCOMPARE(bytes(file), good);
    auto other = good;
    other[other.size() - 8] = 8; // only the low intensity byte in either record
    QVERIFY(put(file, other));
    const auto save = [&] { return doc.save(saveAs ? target : QString(), &error); };
    const bool published = save();
    QVERIFY2(bytes(target) == original, "Replaced a good project with a mismatched LAS/LAZ measurement pair");
    QVERIFY(!published);
    QVERIFY(error.contains(QFileInfo(file).fileName()));
    QCOMPARE(bytes(moved), original);
    QCOMPARE(bytes(checkpoint), prior);
    QCOMPARE(doc.rootPath(), root);
    QCOMPARE(doc.projectFilePath(), moved);
    QVERIFY(doc.isModified());
    QCOMPARE(doc.sceneTranslation(), QVector3D(1, 2, 3));
    QCOMPARE(bytes(file), other);

    QVERIFY(put(file, good));
    QVERIFY2(save(), qPrintable(error));
    WorkspaceDocument reopened;
    QVERIFY2(reopened.load(target, &error), qPrintable(error));
    QCOMPARE(reopened.sceneTranslation(), QVector3D(1, 2, 3));
    QCOMPARE(bytes(reopened.scenePath()), model);
    QCOMPARE(bytes(blob(reopened.scenePath())), raw);
    QCOMPARE(bytes(first), original);
    if (saveAs) QCOMPARE(bytes(moved), original);
  }

  void linkedFullMipKeepsSidecarAndChecksWidths() {
    QTemporaryDir t;QVERIFY(t.isValid());QDir d(t.path());
    QVERIFY(d.mkpath("cache"));QVERIFY(d.mkpath("work"));
    qputenv("GSW_UNTITLED_ROOT",d.filePath("cache").toUtf8());
    const auto path=d.filePath("external/scene.v1.ply"), pkg=d.filePath("scene.gsw");
    const QByteArray model="ply\nformat ascii 1.0\ncomment GSW_QUALITY_REQUIRES_SIDECAR full_mip_fused_v1\n"
        "element vertex 1\nproperty float x\nproperty float y\nproperty float z\nproperty float opacity\n"
        "property float scale_0\nproperty float scale_1\nproperty float scale_2\nproperty float rot_0\n"
        "property float rot_1\nproperty float rot_2\nproperty float rot_3\nproperty float f_dc_0\n"
        "property float f_dc_1\nproperty float f_dc_2\nend_header\n1 2 3 0 -1 -1 -1 1 0 0 0 0 0 0\n";
    const QJsonObject widths{{"path","filter/f.npy"},{"sha256",hash("abcd")},{"frame","training"}};
    const QJsonObject meta{{"schema","gsw.quality_model/1"},{"representation","fused"},{"filter","full_mip"},
        {"fused_file","scene.v1.ply"},{"fused_sha256",hash(model)},{"filter_widths",widths},
        {"filter_3d_applied",true},{"raw_source_sha256",hash("raw")},{"plan_hash",hash("plan")},
        {"filter_2d",QJsonObject{{"variance",.3},{"opacity_compensation",true}}}};
    const auto quality=QJsonDocument(meta).toJson();
    QVERIFY(put(path,model));QVERIFY(put(d.filePath("external/scene.v1.quality.json"),quality));
    QVERIFY(put(d.filePath("external/filter/f.npy"),"abcd"));QVERIFY(put(d.filePath("external/filter/other"),"private"));
    WorkspaceDocument doc;QString error;
    QVERIFY(doc.createUntitled(d.filePath("work"),"model",&error));QVERIFY(doc.addScenePath(path,&error));
    QVERIFY2(doc.save(pkg,&error),qPrintable(error));QVERIFY(d.rename("external","offline"));
    WorkspaceDocument opened;QVERIFY2(opened.load(pkg,&error),qPrintable(error));
    const auto folder=QFileInfo(opened.scenePath()).dir();
    QCOMPARE(bytes(folder.filePath("scene.v1.quality.json")),quality);
    const auto linked=folder.filePath("filter/f.npy");
    QCOMPARE(bytes(linked),QByteArray("abcd"));QVERIFY(!QFileInfo::exists(folder.filePath("filter/other")));
    const auto good=bytes(pkg),checkpoint=bytes(opened.workingManifestPath());
    QVERIFY(put(linked,"abce"));QVERIFY(!opened.save({},&error));QVERIFY(!error.isEmpty());
    QCOMPARE(bytes(pkg),good);QCOMPARE(bytes(opened.workingManifestPath()),checkpoint);
    QVERIFY(put(linked,"abcd"));QVERIFY2(opened.save({},&error),qPrintable(error));
  }

  void recordedModelDependencies_data() {
    QTest::addColumn<QString>("file");
    QTest::newRow("ply") << QStringLiteral("m.ply");
    QTest::newRow("cameras") << QStringLiteral("m.cameras.json");
    QTest::newRow("texture") << QStringLiteral("detail.png");
  }
  void recordedModelDependencies() {
    QFETCH(QString,file);
    QTemporaryDir t;QVERIFY(t.isValid());QDir d(t.path());
    QVERIFY(d.mkpath("cache"));QVERIFY(d.mkpath("work"));
    qputenv("GSW_UNTITLED_ROOT",d.filePath("cache").toUtf8());
    const auto model=d.filePath("model/m.ply"), pkg=d.filePath("model.gsw");
    const QJsonObject cameras{{"schema","gsw.model_cameras/1"},{"path","m.cameras.json"},{"sha256",hash("{}")}};
    const QJsonObject texture{{"path","detail.png"},{"sha256",hash("tex")},{"bytes",3}};
    const QJsonObject scale{{"schema","gsw.coordinate_export/1"},{"ply_sha256",hash(ply)},
        {"camera_reference",cameras},{"assets",QJsonArray{texture}}};
    QVERIFY(put(model,ply));QVERIFY(put(d.filePath("model/m.cameras.json"),"{}"));
    QVERIFY(put(d.filePath("model/m.camera-scale.json"),QJsonDocument(scale).toJson()));
    QVERIFY(put(d.filePath("model/detail.png"),"tex"));
    WorkspaceDocument doc;QString error;
    QVERIFY(doc.createUntitled(d.filePath("work"),"model",&error));QVERIFY(doc.addScenePath(model,&error));
    QVERIFY2(doc.save(pkg,&error),qPrintable(error));
    const auto good=bytes(pkg),checkpoint=bytes(doc.workingManifestPath());
    const auto member=QFileInfo(doc.scenePath()).dir().filePath(file);
    auto edited=bytes(member);QVERIFY(!edited.isEmpty());
    const auto original=edited;edited[edited.size()-1]=' ';
    QVERIFY(put(member,edited));QVERIFY(!doc.save({},&error));QVERIFY(!error.isEmpty());
    QCOMPARE(bytes(pkg),good);QCOMPARE(bytes(doc.workingManifestPath()),checkpoint);
    QVERIFY(put(member,original));QVERIFY2(doc.save({},&error),qPrintable(error));
  }

  void replayRequiresArchivedInitializationReport() {
    QTemporaryDir t;QVERIFY(t.isValid());QDir d(t.path());
    QVERIFY(d.mkpath("cache"));QVERIFY(d.mkpath("work"));
    qputenv("GSW_UNTITLED_ROOT",d.filePath("cache").toUtf8());
    const auto ds=d.filePath("ds"), pkg=d.filePath("data.gsw");
    const QString first="source/initialization/inputs/a.json", second="source/scale_constraints/inputs/b.json";
    const QString report="source/initialization/reports/a.json";
    QJsonObject manifest{{"schema","gsw.camera_dataset/1"},{"views",QJsonArray{QJsonObject{{"image_path","v.png"}}}}};
    const auto original=QJsonDocument(manifest).toJson();
    manifest["initialization_derivation"]=QJsonObject{{"schema","gsw.initialization_derivation/1"},
        {"input_manifest",QJsonObject{{"path",first},{"sha256",hash(original)}}},
        {"report_manifest",QJsonObject{{"path",report},{"sha256",hash("{}")}}}};
    const auto archived=QJsonDocument(manifest).toJson();
    manifest.remove("initialization_derivation");
    manifest["scale"]=QJsonObject{{"derivation",QJsonObject{{"schema","gsw.scale_derivation/1"},
        {"input_manifest",QJsonObject{{"path",second},{"sha256",hash(archived)}}}}}};
    const QJsonObject info{{"version",1},{"schema","gsw.camera_dataset/1"},{"metadataPath","camera_dataset.json"},
        {"posePolicy","locked"},{"dataIdentity",hash("dataset")},{"blocked",false}};
    QVERIFY(put(ds+"/camera_dataset.json",QJsonDocument(manifest).toJson()));
    QVERIFY(put(ds+"/camera_dataset_info.json",QJsonDocument(info).toJson()));
    QVERIFY(put(ds+"/v.png","image"));QVERIFY(put(ds+'/'+first,original));
    QVERIFY(put(ds+'/'+second,archived));QVERIFY(put(ds+'/'+report,"{}"));
    WorkspaceDocument doc;QString error;
    QVERIFY(doc.createUntitled(d.filePath("work"),"data",&error));QVERIFY(doc.setDatasetPath(ds,&error));
    QVERIFY2(doc.save(pkg,&error),qPrintable(error));
    const auto good=bytes(pkg),checkpoint=bytes(doc.workingManifestPath());
    const auto path=doc.datasetPath()+'/'+report, offline=d.filePath("held");
    QVERIFY(QFile::rename(path,offline));QVERIFY(!doc.save({},&error));QVERIFY(!error.isEmpty());
    QCOMPARE(bytes(pkg),good);QCOMPARE(bytes(doc.workingManifestPath()),checkpoint);
    QVERIFY(QFile::rename(offline,path));QVERIFY2(doc.save({},&error),qPrintable(error));
  }

  void movedPackageDoesNotAdoptHostCameraPoses() {
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    QDir d(temp.path());
    QVERIFY(d.mkpath("work") && d.mkpath("a/cache") && d.mkpath("b/cache"));
    qputenv("GSW_UNTITLED_ROOT", d.filePath("a/cache").toUtf8());
    const auto model = d.filePath("survey/points.ply");
    const auto first = d.filePath("a/survey.gsw"), moved = d.filePath("b/moved.gsw"), copy = d.filePath("b/copy.gsw");
    QVERIFY(put(model, ply) && put(d.filePath("survey/detail.png"), "texture"));
    WorkspaceDocument source;
    QString error;
    QVERIFY(source.createUntitled(d.filePath("work"), "survey", &error));
    QVERIFY(source.addScenePath(model, &error));
    QVERIFY2(source.save(first, &error), qPrintable(error));
    const auto original = bytes(first);
    QVERIFY(QFile::copy(first, moved));
    QVERIFY(d.rename("survey", "offline"));
    const QByteArray other = R"([{"img_name":"other-survey","position":[1,2,3],"rotation":[[1,0,0],[0,1,0],[0,0,1]]}])";
    const auto outside = d.filePath("b/cameras.json");
    QVERIFY(put(outside, other));
    qputenv("GSW_UNTITLED_ROOT", d.filePath("b/cache").toUtf8());
    WorkspaceDocument doc;
    QVERIFY2(doc.load(moved, &error), qPrintable(error));
    QVERIFY2(doc.save({}, &error), qPrintable(error));
    QVERIFY(!bytes(moved).contains("other-survey"));
    QVERIFY2(doc.save(copy, &error), qPrintable(error));
    QCOMPARE(bytes(first), original);
    QCOMPARE(bytes(outside), other);
    QVERIFY(QFile::rename(outside, d.filePath("b/other.json")));
    WorkspaceDocument reopened;
    QVERIFY2(reopened.load(copy, &error), qPrintable(error));
    QCOMPARE(bytes(reopened.scenePath()), ply);
    QVERIFY(!QFileInfo(reopened.scenePath()).dir().exists("cameras.json"));
    QVERIFY(!bytes(copy).contains("other-survey"));
  }

  void directPlyPacking_data() {
    QTest::addColumn<bool>("sharedPath");
    QTest::newRow("same-path") << true;
    QTest::newRow("identical-bytes-at-distinct-paths") << false;
  }

  void directPlyPacking() {
    QFETCH(bool, sharedPath);
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    QDir dir(temp.path());
    QVERIFY(dir.mkpath("work") && dir.mkpath("cache") && dir.mkpath("moved"));
    qputenv("GSW_UNTITLED_ROOT",dir.filePath("cache").toUtf8());
    const auto a=dir.filePath("links/甲/模型 1.ply");
    const auto b=sharedPath?a:dir.filePath("links/乙/模型 1.ply");
    const auto c=dir.filePath("links/別/模型 1.ply");
    constexpr int count=4096;
    QByteArray model="ply\nformat binary_little_endian 1.0\nelement vertex 4096\n";
    for(const auto *s:{"x","y","z","f_dc_0","f_dc_1","f_dc_2","opacity",
                       "scale_0","scale_1","scale_2","rot_0","rot_1","rot_2","rot_3"})
      model+="property float "+QByteArray(s)+"\n";
    model+="end_header\n";
    const qsizetype property=model.size()+6*4;
    {
      QDataStream out(&model,QIODevice::WriteOnly|QIODevice::Append);
      out.setByteOrder(QDataStream::LittleEndian);
      out.setFloatingPointPrecision(QDataStream::SinglePrecision);
      for(int i=0;i<count;++i)
        out << i/32.f << -i/1024.f << .25f << 0.f << .5f << -.25f << 1.f
            << -1.f << -2.f << -3.f << 1.f << 0.f << 0.f << 0.f;
      QCOMPARE(out.status(),QDataStream::Ok);
    }
    auto alternate=model;
    alternate[property+3]=char(0xbf); // first opacity logit +1 to -1, same XYZ and length
    QVERIFY(alternate!=model);
    QVERIFY(put(a,model) && (sharedPath||put(b,model)) && put(c,alternate));
    WorkspaceDocument doc;
    QString error;
    QVERIFY(doc.createUntitled(dir.filePath("work"),"pack",&error));
    for(const auto &path:{a,b,c}) QVERIFY2(doc.addScenePath(path,&error),qPrintable(error));
    auto layers=doc.sceneObjects();
    QCOMPARE(layers.size(),3);
    QList<gsw::ScenePointEditSnapshot> edits;
    for(int i=0;i<3;++i) {
      auto &layer=layers[i];
      layer.translation={float(i)+.25f,-float(i),.5f};
      layer.scale={float(i+1),float(i+1),float(i+1)};
      QBitArray mask(count);
      mask.setBit(i+1);
      const QFileInfo f(layer.path);
      edits.append({layer.id,layer.path,mask,f.size(),f.lastModified().toMSecsSinceEpoch()});
    }
    QVERIFY(doc.setSceneObjectTransforms(layers,&error));
    QVERIFY(doc.setSceneObjectVisibility({layers[1].id},false));
    const auto check=[&](const WorkspaceDocument &owner) {
      const auto got=owner.sceneObjects();
      QCOMPARE(got.size(),3);
      QSet<QString> ids,keys;
      QCOMPARE(got[0].path==got[1].path,sharedPath);
      QVERIFY(got[0].path!=got[2].path && got[1].path!=got[2].path);
      for(int i=0;i<3;++i){
        const auto &layer=got[i];
        ids.insert(layer.id);
        keys.insert(layer.pointEditKey);
        QCOMPARE(layer.id,layers[i].id);
        QCOMPARE(layer.translation,layers[i].translation);
        QCOMPARE(layer.scale,layers[i].scale);
        QCOMPARE(layer.visible,i!=1);
        QCOMPARE(layer.savedDeletion,edits[i].deleted);
        const auto &payload=i==2?alternate:model;
        QCOMPARE(bytes(layer.path),payload);
        QCOMPARE(gsw::pointEdits::boundSourceSha256(owner.rootPath(),layer.pointEditKey,count),
                 hash(payload));
        QVERIFY(QDir(owner.rootPath()).relativeFilePath(layer.path).startsWith("linked-models/"));
      }
      QCOMPARE(ids.size(),3);
      QCOMPARE(keys.size(),3);
    };
    const auto first=dir.filePath("一 工程.gsw"), second=dir.filePath("二 工程.gsw");
    const auto moved=dir.filePath("moved/移動 後.gsw");
    qint64 work=0;
    doc.setPackageProgress([&](qint64 done,qint64 total){if(done==total)work=total;return true;});
    QElapsedTimer timer;
    timer.start();
    QVERIFY2(doc.saveWithScenePointEdits(edits,[&]{return doc.save(first,&error);},&error),
             qPrintable(error));
    const auto initialNs=timer.nsecsElapsed();
    const auto firstWork=work;
    const auto original=bytes(first);
    check(doc);
    QVERIFY(dir.rename("links","offline"));
    work=0;
    timer.restart();
    QVERIFY2(doc.save(second,&error),qPrintable(error));
    const auto repeatNs=timer.nsecsElapsed();
    const auto repeatWork=work;
    check(doc);
    const auto next=bytes(second);
    QCOMPARE(bytes(first),original);
    // ZIP64 members are stored uncompressed. Count complete PLY byte streams,
    // never just the common basename or repeated coordinate values.
    for(const auto *archive:{&original,&next}) {
      QVERIFY(archive->contains(QByteArray("PK\x06\x06",4)));
      QCOMPARE(archive->count(model),sharedPath?1:2);
      QCOMPARE(archive->count(alternate),1);
    }
    QVERIFY(QFile::copy(second,moved));
    WorkspaceDocument reopened;
    timer.restart();
    QVERIFY2(reopened.load(moved,&error),qPrintable(error));
    const auto reopenNs=timer.nsecsElapsed();
    check(reopened);
    const auto before=reopened.sceneObjects();
    auto changed=before[1];
    changed.translation.setZ(7);
    QVERIFY(reopened.setSceneObjectTransforms({changed},&error));
    QCOMPARE(reopened.sceneObjects()[0].translation,before[0].translation);
    auto mask=edits[1].deleted;
    mask.setBit(9);
    const QFileInfo f(changed.path);
    const gsw::ScenePointEditSnapshot update{changed.id,changed.path,mask,
        f.size(),f.lastModified().toMSecsSinceEpoch()};
    QVERIFY2(reopened.saveWithScenePointEdits({update},[&]{return reopened.save({},&error);},&error),
             qPrintable(error));
    WorkspaceDocument finalDoc;
    QVERIFY2(finalDoc.load(moved,&error),qPrintable(error));
    const auto after=finalDoc.sceneObjects();
    QCOMPARE(after.size(),3);
    QCOMPARE(after[1].savedDeletion,mask);
    QCOMPARE(after[1].translation,changed.translation);
    QVERIFY(after[1].pointEditKey!=before[1].pointEditKey);
    for(int i:{0,2}) {
      QCOMPARE(after[i].translation,before[i].translation);
      QCOMPARE(after[i].pointEditKey,before[i].pointEditKey);
      QCOMPARE(after[i].savedDeletion,before[i].savedDeletion);
    }
    QCOMPARE(bytes(second),next);
    QCOMPARE(bytes(first),original);
    QVERIFY(dir.rename("offline","links"));
    QCOMPARE(bytes(a),model);
    QCOMPARE(bytes(b),model);
    QCOMPARE(bytes(c),alternate);
    qInfo().noquote()<<"packing"<<sharedPath<<model.size()<<original.size()<<next.size()
                     <<firstWork<<repeatWork<<initialNs<<repeatNs<<reopenNs<<hash(model)<<hash(alternate);
  }

  void changedDuringPacking_data() {
    QTest::addColumn<bool>("saveAs");
    QTest::addColumn<bool>("changeMask");
    QTest::newRow("model-in-place") << false << false;
    QTest::newRow("model-new-package") << true << false;
    QTest::newRow("mask-in-place") << false << true;
    QTest::newRow("mask-new-package") << true << true;
  }

  void changedDuringPacking() {
    QFETCH(bool,saveAs);
    QFETCH(bool,changeMask);
    QTemporaryDir temp;
    QDir dir(temp.path());
    QVERIFY(temp.isValid() && dir.mkpath("work") && dir.mkpath("cache"));
    qputenv("GSW_UNTITLED_ROOT",dir.filePath("cache").toUtf8());
    const auto src=dir.filePath("links/plain.ply"), archive=dir.filePath("saved.gsw");
    const auto target=saveAs?dir.filePath("other.gsw"):archive;
    const QByteArray model="ply\nformat ascii 1.0\nelement vertex 3\nproperty float x\n"
        "property float y\nproperty float z\nproperty ushort intensity\nend_header\n"
        "0 0 0 0\n1 0 0 4\n1 0 0 8\n";
    auto other=model;
    other[other.size()-2]='7';
    QVERIFY(put(src,model));
    WorkspaceDocument doc;
    QString error;
    QVERIFY(doc.createUntitled(dir.filePath("work"),"change",&error));
    QVERIFY(doc.addScenePath(src,&error));
    QBitArray mask(3);
    mask.setBit(1);
    const QFileInfo f(src);
    const gsw::ScenePointEditSnapshot snapshot{doc.activeSceneId(),src,mask,f.size(),
        f.lastModified().toMSecsSinceEpoch()};
    QVERIFY2(doc.saveWithScenePointEdits({snapshot},[&]{return doc.save(archive,&error);},&error),
             qPrintable(error));
    const auto original=bytes(archive);
    QString path=doc.scenePath();
    if(changeMask) {
      const QFileInfo source(path);
      QBitArray alternative(3);
      alternative.setBit(2);
      QString candidateKey;
      QVERIFY(gsw::pointEdits::write(doc.rootPath(),{doc.activeSceneId(),path,alternative,
          source.size(),source.lastModified().toMSecsSinceEpoch()},&candidateKey,&error));
      const QDir root(doc.rootPath());
      other=bytes(root.filePath(gsw::pointEdits::relativeFile(candidateKey)));
      path=root.filePath(gsw::pointEdits::relativeFile(doc.sceneObjects().first().pointEditKey));
    }
    const auto prior=bytes(path);
    QCOMPARE(other.size(),prior.size());
    QVERIFY(other!=prior);
    const auto stamp=QFileInfo(path).lastModified();
    const auto replace=[&](const QByteArray &data) {
      QFile out(path);
      return out.open(QIODevice::WriteOnly) && out.write(data)==data.size() && out.flush()
          && out.setFileTime(stamp,QFileDevice::FileModificationTime);
    };
    bool attempted=false,changed=false;
    doc.setPackageProgress([&](qint64,qint64 total){
      // Simulate a same-length file revision preserving modification time
      // after preflight, before any archived payload has been streamed.
      if(total>0&&!attempted){attempted=true;changed=replace(other);}
      return true;
    });
    const auto state=doc.sceneCollectionJson();
    const bool ok=doc.save(target,&error);
    doc.setPackageProgress({});
    QVERIFY(attempted&&changed);
    QCOMPARE(bytes(path),other);
    QCOMPARE(QFileInfo(path).lastModified(),stamp);
    QVERIFY(!ok&&!error.isEmpty());
    QCOMPARE(doc.sceneCollectionJson(),state);
    QCOMPARE(bytes(src),model);
    WorkspaceDocument previous;
    QString openError;
    const bool canReopen=previous.load(archive,&openError);
    qInfo()<<"publication"<<ok<<(bytes(archive)==original)<<canReopen<<QFile::exists(target);
    QCOMPARE(hash(bytes(archive)),hash(original));
    QVERIFY2(canReopen,qPrintable(openError));
    QCOMPARE(previous.sceneObjects().first().savedDeletion,mask);
    if(saveAs) QVERIFY(!QFile::exists(target));
    QVERIFY(replace(prior));
    QVERIFY2(doc.save(target,&error),qPrintable(error));
    WorkspaceDocument checked;
    QVERIFY2(checked.load(target,&error),qPrintable(error));
    QCOMPARE(checked.sceneObjects().first().savedDeletion,mask);
    QCOMPARE(bytes(checked.scenePath()),model);
  }

  void moveAndReopenWithoutSources() {
    QTemporaryDir t; QVERIFY(t.isValid()); QDir base(t.path());
    for(const QString &p:{"working","desktop","moved","external/dataset/input","external/A","external/B","legacy"}) QVERIFY(base.mkpath(p));
    qputenv("GSW_UNTITLED_ROOT",base.filePath("cache").toUtf8());
    QVERIFY(base.mkpath("cache"));
    const QString a=base.filePath(QStringLiteral("external/A/古墳.ply")), b=base.filePath(QStringLiteral("external/B/古墳.ply"));
    QVERIFY(put(a,ply)); QVERIFY(put(b,ply+"\n"));
    QVERIFY(put(base.filePath("external/A/detail.png"),"texture-A")); QVERIFY(put(base.filePath("external/B/detail.png"),"texture-B"));
    QVERIFY(put(base.filePath("external/A/cameras.json"),"[]"));
    QVERIFY(put(base.filePath("external/A/unrelated-private.txt"),"NOT-AN-ASSET"));
    QVERIFY(put(base.filePath(QStringLiteral("external/dataset/input/写真.jpg")),"original-image"));
    QVERIFY(put(base.filePath("working/output/checkpoint.bin"),"model-output"));
    const auto photoDate=QFileInfo(base.filePath(QStringLiteral("external/dataset/input/写真.jpg"))).lastModified();
    WorkspaceDocument initial; QString error;
    QVERIFY(initial.createUntitled(base.filePath("working"),QStringLiteral("古墳"),&error));
    QVERIFY(initial.setDatasetPath(base.filePath("external/dataset"),&error));
    QVERIFY(initial.addScenePath(a,&error)); QVERIFY(initial.addScenePath(b,&error));
    const QString hidden=initial.sceneObjects().first().id;
    QVERIFY(initial.setSceneObjectVisibility({hidden},false));
    auto spatial=initial.sceneObjects();spatial[0].translation={1.25F,-3.0F,.5F};
    QVERIFY(initial.setSceneObjectTransforms(spatial,&error));
    // This legacy save really produces a manifest and a managed data tree.
    const QString legacyFile=base.filePath("legacy/old.gsw.json");
    QVERIFY2(initial.save(legacyFile,&error),qPrintable(error));
    const QByteArray oldManifest=bytes(legacyFile); QVERIFY(!oldManifest.isEmpty());
    const auto oldAlias=base.filePath("legacy/older-extension.gsw");QVERIFY(QFile::copy(legacyFile,oldAlias));
    WorkspaceDocument alias;QVERIFY(alias.load(oldAlias,&error));QVERIFY(!alias.packageSession());
    QVERIFY(!alias.save(oldAlias,&error));QCOMPARE(bytes(oldAlias),oldManifest);
    QVERIFY(alias.keepsLegacyGswOnSave());QVERIFY(alias.setSceneObjectVisibility({hidden},true));
    QVERIFY2(alias.save({},&error),qPrintable(error));QVERIFY(!alias.hasPendingDataMigration());
    WorkspaceDocument savedAlias;QVERIFY(savedAlias.load(oldAlias,&error));QVERIFY(savedAlias.sceneObjects().first().visible);
    QVERIFY(!savedAlias.packageSession());QCOMPARE(bytes(legacyFile),oldManifest);
    WorkspaceDocument old; QVERIFY2(old.load(legacyFile,&error),qPrintable(error));
    const QString package=base.filePath(QStringLiteral("desktop/单工程.gsw"));
    QVERIFY2(old.save(package,&error),qPrintable(error));
    const auto listing=QDir(base.filePath("desktop")).entryList(QDir::AllEntries|QDir::Hidden|QDir::NoDotAndDotDot);
    if(listing.size()!=1 || !bytes(package).startsWith("PK")) QFAIL("SINGLE_FILE_WITNESS: save must publish exactly one ZIP64 .gsw, not JSON plus .files");
    QCOMPARE(bytes(legacyFile),oldManifest);
    QVERIFY(QFileInfo(base.filePath("legacy/old.files/output/checkpoint.bin")).isFile());
    const auto originalBytes=bytes(package);
    QVERIFY(originalBytes.contains(QByteArray("PK\x06\x06",4)));
    QVERIFY(!originalBytes.contains("NOT-AN-ASSET"));
    QVERIFY(!originalBytes.contains("unrelated-private.txt"));
    const QString moved=base.filePath(QStringLiteral("moved/移動.gsw"));
    QVERIFY(QFile::copy(package,moved));
    QVERIFY(base.rename("external","unavailable")); QVERIFY(base.rename("legacy","legacy-offline"));
    WorkspaceDocument reopened; QVERIFY2(reopened.load(moved,&error),qPrintable(error));
    QVERIFY(reopened.projectFilePath()==moved && !reopened.isUntitled());
    QVERIFY(!reopened.rootPath().startsWith(base.filePath("moved")));
    QCOMPARE(bytes(QDir(reopened.rootPath()).filePath("output/checkpoint.bin")),QByteArray("model-output"));
    QCOMPARE(bytes(QDir(reopened.datasetPath()).filePath(QStringLiteral("input/写真.jpg"))),QByteArray("original-image"));
    QCOMPARE(QFileInfo(QDir(reopened.datasetPath()).filePath(QStringLiteral("input/写真.jpg"))).lastModified().toMSecsSinceEpoch(),photoDate.toMSecsSinceEpoch());
    const auto models=reopened.sceneObjects(); QCOMPARE(models.size(),2);
    QCOMPARE(models[0].id,hidden); QVERIFY(!models[0].visible); QVERIFY(models[1].visible);
    QCOMPARE(models[0].translation,QVector3D(1.25F,-3.F,.5F));
    QVERIFY(models[0].path!=models[1].path); QCOMPARE(bytes(models[0].path),ply); QCOMPARE(bytes(models[1].path),ply+"\n");
    QCOMPARE(bytes(QFileInfo(models[0].path).dir().filePath("detail.png")),QByteArray("texture-A"));
    QCOMPARE(bytes(QFileInfo(models[1].path).dir().filePath("detail.png")),QByteArray("texture-B"));
    QCOMPARE(bytes(QFileInfo(models[0].path).dir().filePath("cameras.json")),QByteArray("[]"));
    WorkspaceDocument stale; QVERIFY2(stale.load(moved,&error),qPrintable(error));
    QVERIFY(reopened.setSceneObjectVisibility({hidden},true));
    QVERIFY2(reopened.save({},&error),qPrintable(error));
    const auto revised=bytes(moved); QVERIFY(revised!=originalBytes); QCOMPARE(bytes(package),originalBytes);
    QVERIFY(stale.setSceneObjectVisibility({hidden},true)); QVERIFY(!stale.save({},&error)); QCOMPARE(bytes(moved),revised);
    WorkspaceDocument next; QVERIFY2(next.load(moved,&error),qPrintable(error)); QVERIFY(next.sceneObjects()[0].visible);
    QVERIFY(QFile::remove(next.sceneObjects()[0].path)); QVERIFY(!next.save({},&error)); QCOMPARE(bytes(moved),revised);
    const auto wasRoot=next.rootPath(); QVERIFY(put(base.filePath("corrupt.gsw"),revised.left(revised.size()/2)));
    QVERIFY(!next.load(base.filePath("corrupt.gsw"),&error)); QCOMPARE(next.rootPath(),wasRoot);
    QCOMPARE(QDir(base.filePath("moved")).entryList(QDir::AllEntries|QDir::Hidden|QDir::NoDotAndDotDot).size(),1);
  }
  void cancellationRecoveryAndCrc() {
    QTemporaryDir t;QVERIFY(t.isValid());QDir d(t.path());QVERIFY(d.mkpath("cache"));QVERIFY(d.mkpath("source.files/output"));QVERIFY(d.mkpath("saved"));
    qputenv("GSW_UNTITLED_ROOT",d.filePath("cache").toUtf8());
    const QString pkg=d.filePath("saved/empty.gsw");QString error;
    auto owner=std::make_unique<WorkspaceDocument>();auto &doc=*owner;QVERIFY(doc.createUntitled(d.filePath("source.files"),"owned",&error));
    QVERIFY2(doc.save(pkg,&error),qPrintable(error));const QByteArray empty=bytes(pkg);
    WorkspaceDocument copy;QVERIFY2(copy.load(pkg,&error),qPrintable(error));QVERIFY(copy.sceneObjects().isEmpty());
    const QString out=QDir(doc.rootPath()).filePath("output/stream.bin");
    QByteArray large(4*1024*1024,'X');large.replace(1024,17,"UNIQUE-payload-54");
    QVERIFY(put(out,large));
    bool cancelled=false;
    doc.setPackageProgress([&](qint64 current,qint64 total){if(total>0&&current>0){cancelled=true;return false;}return true;});
    QVERIFY(!doc.save({},&error));QVERIFY(cancelled);QCOMPARE(bytes(pkg),empty);
    doc.setPackageProgress({});QVERIFY2(doc.save({},&error),qPrintable(error));auto complete=bytes(pkg);
    const int index=complete.indexOf("UNIQUE-payload-54");QVERIFY(index>0);complete[index]='!';
    const QString bad=d.filePath("damaged.gsw");QVERIFY(put(bad,complete));const auto slot=copy.rootPath();
    QVERIFY(!copy.load(bad,&error));QCOMPARE(copy.rootPath(),slot);QCOMPARE(copy.projectFilePath(),pkg);
    const QString localModel=QDir(doc.rootPath()).filePath("output/recovered.ply");
    QVERIFY(put(localModel,ply));QVERIFY(put(QFileInfo(localModel).dir().filePath("detail.png"),"t"));
    QVERIFY(doc.addScenePath(localModel,&error));const auto before=bytes(pkg);
    QVERIFY(doc.saveManifest({},&error));QVERIFY(doc.isModified());QCOMPARE(bytes(pkg),before);
    QVERIFY(doc.packageSession());const auto session=*doc.packageSession();WorkspaceDocument recovered;
    QVERIFY(!recovered.restorePackageSession(session,&error));
    gsw::RecoveryStore catalog(d.filePath("cache"));QVERIFY(!catalog.discardWorkspace(session,&error));
    owner.reset(); // release the live document without discarding its recoverable files
    QVERIFY2(recovered.restorePackageSession(session,&error),qPrintable(error));
    QCOMPARE(recovered.scenePath(),localModel);QVERIFY(recovered.isModified());QCOMPARE(bytes(pkg),before);
    const QString cloned=d.filePath("saved/backup-copy.gsw");QVERIFY(recovered.save(cloned,&error));
    WorkspaceDocument again;QVERIFY(again.load(cloned,&error));QCOMPARE(bytes(again.scenePath()),ply);
    QVERIFY(catalog.createProjectSnapshot(again.recoveryManifestJson(),cloned,again.rootPath(),20,&error));
    QVERIFY2(again.save({},&error),qPrintable(error));WorkspaceDocument history;QVERIFY(history.load(cloned,&error));
    const auto snapshots=catalog.projectSnapshots(history.rootPath(),&error);QCOMPARE(snapshots.size(),1);
    const auto snap=catalog.projectSnapshotJson(snapshots.first(),&error);QVERIFY(history.restorePackageSnapshot(snap,&error));
    QCOMPARE(bytes(history.scenePath()),ply);QCOMPARE(QDir(d.filePath("saved")).entryList(QDir::Files).size(),2);
    gsw::ExternalBackupStore backups(d.filePath("backups"));
    const auto backup=backups.backupProject(cloned,history.rootPath(),&error);QVERIFY2(backup,qPrintable(error));
    QCOMPARE(backup->fileCount,1);QVERIFY(backups.restore(*backup,d.filePath("restored"),&error));
    QCOMPARE(QDir(d.filePath("restored")).entryList(QDir::AllEntries|QDir::Hidden|QDir::NoDotAndDotDot),QStringList{"backup-copy.gsw"});
    QCOMPARE(bytes(d.filePath("restored/backup-copy.gsw")),bytes(cloned));
  }
  void movedCropAndRejectedChangedSourcePreserveOriginalArchive() {
    QTemporaryDir t; QVERIFY(t.isValid()); QDir d(t.path());
    QVERIFY(d.mkpath("working")); QVERIFY(d.mkpath("cache")); QVERIFY(d.mkpath("moved"));
    qputenv("GSW_UNTITLED_ROOT",d.filePath("cache").toUtf8());
    const QByteArray model="ply\nformat ascii 1.0\nelement vertex 4\n"
        "property float x\nproperty float y\nproperty float z\nend_header\n"
        "0 0 0\n1 0 0\n0 1 0\n0 0 1\n";
    const auto original=d.filePath("external/example.ply");
    QVERIFY(put(original,model));
    QString error; WorkspaceDocument doc;
    QVERIFY2(doc.createUntitled(d.filePath("working"),"portable crop",&error),qPrintable(error));
    QVERIFY2(doc.addScenePath(original,&error),qPrintable(error));
    QBitArray deleted(4,false); deleted.setBit(1); deleted.setBit(3);
    const auto snapshot=[&](const WorkspaceDocument &owner,const QBitArray &mask) {
      const QFileInfo source(owner.scenePath());
      return gsw::ScenePointEditSnapshot{owner.activeSceneId(),owner.scenePath(),mask,
          source.size(),source.lastModified().toMSecsSinceEpoch()};
    };
    const auto archive=d.filePath("example.gsw");
    QVERIFY2(doc.saveWithScenePointEdits({snapshot(doc,deleted)},[&] {return doc.save(archive,&error);},&error),
             qPrintable(error));
    const auto originalArchive=bytes(archive);
    QVERIFY(originalArchive.contains("gsw.portable_project/2"));
    QCOMPARE(bytes(original),model);
    const auto moved=d.filePath("moved/copied.gsw");
    QVERIFY(QFile::copy(archive,moved));
    WorkspaceDocument reader;
    QVERIFY2(reader.load(moved,&error),qPrintable(error));
    QCOMPARE(reader.sceneObjects().constFirst().savedDeletion,deleted);
    QCOMPARE(bytes(reader.scenePath()),model);

    // A cancellation after staging must not publish the new mask.
    auto moreDeleted=deleted; moreDeleted.setBit(2);
    reader.setPackageProgress([](qint64,qint64){return false;});
    QVERIFY(!reader.saveWithScenePointEdits({snapshot(reader,moreDeleted)},[&]{return reader.save({},&error);},&error));
    reader.setPackageProgress({});
    QCOMPARE(reader.sceneObjects().constFirst().savedDeletion,deleted);
    QCOMPARE(bytes(moved),originalArchive);

    // Exercise an equal-length replacement with the original timestamp in the
    // owned extracted workspace. The public Save must reject wrong indices.
    const auto source=reader.scenePath();
    const auto modified=QFileInfo(source).lastModified();
    auto changed=model; changed.replace("1 0 0\n","2 0 0\n");
    QCOMPARE(changed.size(),model.size());
    {
      QFile f(source); QVERIFY(f.open(QIODevice::WriteOnly));
      QCOMPARE(f.write(changed),changed.size()); QVERIFY(f.flush());
      QVERIFY(f.setFileTime(modified,QFileDevice::FileModificationTime));
    }
    QVERIFY(!reader.save({},&error));
    QVERIFY(!error.isEmpty());
    QCOMPARE(bytes(moved),originalArchive);
    QCOMPARE(bytes(original),model);
    WorkspaceDocument unchanged;
    QVERIFY2(unchanged.load(moved,&error),qPrintable(error));
    QCOMPARE(unchanged.sceneObjects().constFirst().savedDeletion,deleted);
  }
};
QTEST_GUILESS_MAIN(PackageObservation)
#include "PortableProjectTests.moc"
