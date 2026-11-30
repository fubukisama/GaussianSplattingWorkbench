#include "WorkspaceDocument.h"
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
class PackageObservation : public QObject { Q_OBJECT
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
    WorkspaceDocument initial; QString error;
    QVERIFY(initial.createUntitled(base.filePath("working"),QStringLiteral("古墳"),&error));
    QVERIFY(initial.setDatasetPath(base.filePath("external/dataset"),&error));
    QVERIFY(initial.addScenePath(a,&error)); QVERIFY(initial.addScenePath(b,&error));
    const QString hidden=initial.sceneObjects().first().id;
    QVERIFY(initial.setSceneObjectVisibility({hidden},false));
    // This legacy save really produces a manifest and a managed data tree.
    const QString legacyFile=base.filePath("legacy/old.gsw.json");
    QVERIFY2(initial.save(legacyFile,&error),qPrintable(error));
    const QByteArray oldManifest=bytes(legacyFile); QVERIFY(!oldManifest.isEmpty());
    WorkspaceDocument old; QVERIFY2(old.load(legacyFile,&error),qPrintable(error));
    const QString package=base.filePath(QStringLiteral("desktop/单工程.gsw"));
    QVERIFY2(old.save(package,&error),qPrintable(error));
    const auto listing=QDir(base.filePath("desktop")).entryList(QDir::AllEntries|QDir::Hidden|QDir::NoDotAndDotDot);
    if(listing.size()!=1 || !bytes(package).startsWith("PK")) QFAIL("SINGLE_FILE_WITNESS: save must publish exactly one ZIP64 .gsw, not JSON plus .files");
    QCOMPARE(bytes(legacyFile),oldManifest);
    QVERIFY(QFileInfo(base.filePath("legacy/old.files/output/checkpoint.bin")).isFile());
    const auto originalBytes=bytes(package);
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
    const auto models=reopened.sceneObjects(); QCOMPARE(models.size(),2);
    QCOMPARE(models[0].id,hidden); QVERIFY(!models[0].visible); QVERIFY(models[1].visible);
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
};
QTEST_GUILESS_MAIN(PackageObservation)
#include "roundtrip.moc"
