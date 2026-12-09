#include "WorkspaceDocument.h"
#include "ExternalBackupStore.h"
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QtTest>
using gsw::WorkspaceDocument;
namespace {
bool put(const QString &path,const QByteArray &bytes) {
  if(!QDir().mkpath(QFileInfo(path).absolutePath()))return false;
  QFile f(path); return f.open(QIODevice::WriteOnly) && f.write(bytes)==bytes.size();
}
QByteArray bytes(const QString &path) {QFile f(path);return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();}
const QByteArray ply="ply\nformat ascii 1.0\ncomment TextureFile detail.png\nelement vertex 1\nproperty float x\nproperty float y\nproperty float z\nend_header\n1 2 3\n";
}
class PackageObservation : public QObject {
  Q_OBJECT
private slots:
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
