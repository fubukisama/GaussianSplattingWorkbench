#include "ExternalBackupStore.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>
#ifdef Q_OS_WIN
#include <QProcess>
#include <QScopeGuard>
#include <qt_windows.h>
#endif

namespace {
bool put(const QString &path, const QByteArray &data) {
  QFile file(path);
  return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.flush();
}

QByteArray contents(const QString &path) {
  QFile file(path);
  return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

QString objectWithBytes(const gsw::ExternalBackupStore &store, const QByteArray &data) {
  QDirIterator it(store.rootPath(), {QStringLiteral("*.object")}, QDir::Files,
                  QDirIterator::Subdirectories);
  while (it.hasNext()) {
    const auto path = it.next();
    if (contents(path) == data) return path;
  }
  return {};
}
} // namespace

class ExternalBackupStoreTests final : public QObject {
  Q_OBJECT

private slots:
  void deduplicatesAndRestoresProjectBackups();
  void restoresExternallyLinkedDatasetAndSceneIntoManagedData();
  void preservesMisplacedRevisionOnReuse();
  void refusesRedirectedBackupStorage_data();
  void refusesRedirectedBackupStorage();
#ifdef Q_OS_WIN
  void preservesTemporarilyUnreadableObject();
#endif
};

void ExternalBackupStoreTests::preservesMisplacedRevisionOnReuse() {
  QTemporaryDir temp;
  QVERIFY(temp.isValid());
  QDir root(temp.path());
  QVERIFY(root.mkpath("source/project.files"));
  const auto project = root.filePath("source/project.gsw.json");
  const auto data = root.filePath("source/project.files");
  const QByteArray a = R"({"schemaVersion":1,"revision":1})";
  const QByteArray b = R"({"schemaVersion":1,"revision":2})";
  gsw::ExternalBackupStore store(root.filePath("backup"));
  QString error;
  QVERIFY(put(project, a));
  const auto first = store.backupProject(project, data, &error);
  QVERIFY2(first, qPrintable(error));
  QVERIFY(put(project, b));
  const auto second = store.backupProject(project, data, &error);
  QVERIFY2(second, qPrintable(error));
  const auto firstObject = objectWithBytes(store, a);
  const auto secondObject = objectWithBytes(store, b);
  QVERIFY(!firstObject.isEmpty() && !secondObject.isEmpty());
  const auto firstManifest = contents(first->manifestPath);
  const auto secondManifest = contents(second->manifestPath);

  // An interrupted move left A's only remaining copy under B's object name.
  // Backing up the unchanged B must not destroy A, even if sizes match.
  const auto held = root.filePath("held");
  QVERIFY(QFile::rename(secondObject, held));
  QVERIFY(QFile::rename(firstObject, secondObject));
  const auto attempt = store.backupProject(project, data, &error);
  QVERIFY2(contents(secondObject) == a, "backup replaced the only copy of a different revision");
  QVERIFY(!attempt);
  QCOMPARE(error, QStringLiteral("Backup object checksum mismatch: %1").arg(secondObject));
  QCOMPARE(contents(project), b);
  QCOMPARE(contents(held), b);
  QCOMPARE(contents(first->manifestPath), firstManifest);
  QCOMPARE(contents(second->manifestPath), secondManifest);
  QCOMPARE(store.snapshots().size(), 2);
  QVERIFY(QFileInfo(secondObject).dir().entryList({".partial-*"}, QDir::Files | QDir::Hidden).isEmpty());

  // Correct only the placement, not the data. Both original snapshots must work.
  QVERIFY(QFile::rename(secondObject, firstObject));
  QVERIFY(QFile::rename(held, secondObject));
  for (const auto &snapshot : {*first, *second}) {
    const auto dest = root.filePath(snapshot.snapshotId);
    QVERIFY2(store.restore(snapshot, dest, &error), qPrintable(error));
    const auto json = QJsonDocument::fromJson(contents(QDir(dest).filePath("project.gsw.json")));
    QCOMPARE(json.object()["revision"].toInt(), snapshot.snapshotId == first->snapshotId ? 1 : 2);
  }
  QVERIFY2(store.backupProject(project, data, &error), qPrintable(error));
  QCOMPARE(store.snapshots().size(), 3);
}

#ifdef Q_OS_WIN
void ExternalBackupStoreTests::preservesTemporarilyUnreadableObject() {
  QTemporaryDir temp;
  QVERIFY(temp.isValid());
  QDir root(temp.path());
  QVERIFY(root.mkpath("source/project.files"));
  const auto project = root.filePath("source/project.gsw.json");
  const auto data = root.filePath("source/project.files");
  const QByteArray original = R"({"schemaVersion":1,"revision":3})";
  QVERIFY(put(project, original));
  gsw::ExternalBackupStore store(root.filePath("backup"));
  QString error;
  const auto first = store.backupProject(project, data, &error);
  QVERIFY2(first, qPrintable(error));
  const auto object = objectWithBytes(store, original);
  QVERIFY(!object.isEmpty());
  const auto manifest = contents(first->manifestPath);
  const auto path = QDir::toNativeSeparators(object).toStdWString();
  BY_HANDLE_FILE_INFORMATION before{};
  QString readError;
  std::optional<gsw::ExternalBackupSnapshot> attempt;
  {
    // Deny another read, but do not let the OS protect the object from deletion.
    const auto handle = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_DELETE,
                                    nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    QVERIFY(handle != INVALID_HANDLE_VALUE);
    const auto release = qScopeGuard([&] { CloseHandle(handle); });
    QVERIFY(GetFileInformationByHandle(handle, &before));
    QFile reader(object);
    QVERIFY(!reader.open(QIODevice::ReadOnly));
    readError = reader.errorString();
    attempt = store.backupProject(project, data, &error);
  }
  QVERIFY2(contents(object) == original, "a read failure must not delete a valid shared object");
  // Republishing the same bytes also loses the original shared object. Compare
  // file IDs: the incoming sibling already existed while the old handle was open.
  {
    const auto handle = CreateFileW(path.c_str(), GENERIC_READ,
                                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                    nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    QVERIFY(handle != INVALID_HANDLE_VALUE);
    const auto release = qScopeGuard([&] { CloseHandle(handle); });
    BY_HANDLE_FILE_INFORMATION after{};
    QVERIFY(GetFileInformationByHandle(handle, &after));
    QVERIFY((before.nFileIndexHigh || before.nFileIndexLow) &&
            (after.nFileIndexHigh || after.nFileIndexLow));
    qInfo("BACKUP_ID before=%lu:%lu:%lu after=%lu:%lu:%lu bytes=equal",
          before.dwVolumeSerialNumber, before.nFileIndexHigh, before.nFileIndexLow,
          after.dwVolumeSerialNumber, after.nFileIndexHigh, after.nFileIndexLow);
    QVERIFY2(before.dwVolumeSerialNumber == after.dwVolumeSerialNumber &&
                 before.nFileIndexHigh == after.nFileIndexHigh &&
                 before.nFileIndexLow == after.nFileIndexLow,
             "a read failure must not delete a valid shared object");
  }
  QVERIFY(!attempt);
  QCOMPARE(error, QDir::toNativeSeparators(object) + QLatin1Char('\n') +
                      QStringLiteral("Unable to read backup source: %1").arg(readError));
  QCOMPARE(contents(project), original);
  QCOMPARE(contents(first->manifestPath), manifest);
  QCOMPARE(store.snapshots().size(), 1);
  QVERIFY(QFileInfo(object).dir().entryList({".partial-*"}, QDir::Files | QDir::Hidden).isEmpty());
  const auto dest = root.filePath("restored");
  QVERIFY2(store.restore(*first, dest, &error), qPrintable(error));
  const auto json = QJsonDocument::fromJson(contents(QDir(dest).filePath("project.gsw.json")));
  QCOMPARE(json.object()["revision"].toInt(), 3);
  QVERIFY2(store.backupProject(project, data, &error), qPrintable(error));
}
#endif

void ExternalBackupStoreTests::refusesRedirectedBackupStorage_data() {
  QTest::addColumn<QString>("folder");
  QTest::newRow("catalog") << QStringLiteral("catalog");
  QTest::newRow("project") << QStringLiteral("project");
  QTest::newRow("objects") << QStringLiteral("objects");
  QTest::newRow("snapshots") << QStringLiteral("snapshots");
}

void ExternalBackupStoreTests::refusesRedirectedBackupStorage() {
  QFETCH(QString, folder);
  QTemporaryDir temp;
  QVERIFY(temp.isValid());
  QDir root(temp.path());
  QVERIFY(root.mkpath("source/project.files") && root.mkdir("other"));
  const auto project = root.filePath("source/project.gsw.json");
  const auto data = root.filePath("source/project.files");
  QVERIFY(put(project, R"({"schemaVersion":1,"revision":1})"));
  gsw::ExternalBackupStore store(root.filePath("backup"));
  QString error;
  const auto first = store.backupProject(project, data, &error);
  QVERIFY2(first, qPrintable(error));
  const auto catalog = store.rootPath();
  const auto group = QDir(catalog).filePath(first->projectKey);
  const auto link = folder == "catalog" ? catalog : folder == "project" ? group : QDir(group).filePath(folder);
  const auto target = root.filePath("other");
  QVERIFY(QDir().rename(link, root.filePath("held")));
#ifdef Q_OS_WIN
  QProcess junction;
  junction.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args) {
    args->flags |= CREATE_NO_WINDOW;
  });
  junction.start(qEnvironmentVariable("ComSpec", "cmd.exe"),
                 {"/d", "/c", "mklink", "/J", QDir::toNativeSeparators(link),
                  QDir::toNativeSeparators(target)});
  QVERIFY(junction.waitForFinished(5000) && junction.exitCode() == 0 && QFileInfo(link).isJunction());
#else
  QVERIFY(QFile::link(target, link));
#endif
  const QByteArray next = R"({"schemaVersion":1,"revision":2})";
  QVERIFY(put(project, next));
  const auto attempt = store.backupProject(project, data, &error);
  QVERIFY2(QDir(target).isEmpty(), "backup wrote through a redirected storage directory");
  QVERIFY(!attempt && !error.isEmpty());
  QCOMPARE(contents(project), next);
}

void ExternalBackupStoreTests::deduplicatesAndRestoresProjectBackups() {
  QTemporaryDir temporary;
  QVERIFY(temporary.isValid());
  QDir root(temporary.path());
  QVERIFY(root.mkpath(QStringLiteral("source/project.files/images")));
  QVERIFY(root.mkpath(QStringLiteral("backup")));
  const QString projectFile =
      root.filePath(QStringLiteral("source/project.gsw.json"));
  const QString dataRoot =
      root.filePath(QStringLiteral("source/project.files"));
  QFile manifest(projectFile);
  QVERIFY(manifest.open(QIODevice::WriteOnly));
  QCOMPARE(manifest.write("{\"schemaVersion\":1}"), qint64(19));
  manifest.close();
  QFile image(
      QDir(dataRoot).filePath(QStringLiteral("images/frame.jpg")));
  QVERIFY(image.open(QIODevice::WriteOnly));
  QCOMPARE(image.write("same-image"), qint64(10));
  image.close();

  gsw::ExternalBackupStore store(
      root.filePath(QStringLiteral("backup")));
  QString error;
  const std::optional<gsw::ExternalBackupSnapshot> first =
      store.backupProject(projectFile, dataRoot, &error);
  QVERIFY2(first.has_value(), qPrintable(error));
  QCOMPARE(first->fileCount, qsizetype(2));

  QVERIFY(manifest.open(QIODevice::WriteOnly | QIODevice::Truncate));
  QCOMPARE(manifest.write("{\"schemaVersion\":2}"), qint64(19));
  manifest.close();
  const std::optional<gsw::ExternalBackupSnapshot> second =
      store.backupProject(projectFile, dataRoot, &error);
  QVERIFY2(second.has_value(), qPrintable(error));

  qsizetype objectCount = 0;
  QDirIterator objects(store.rootPath(),
                       {QStringLiteral("*.object")},
                       QDir::Files, QDirIterator::Subdirectories);
  while (objects.hasNext()) {
    objects.next();
    ++objectCount;
  }
  QCOMPARE(objectCount, qsizetype(3));
  QCOMPARE(store.snapshots(&error).size(), 2);
  auto mismatched = *first;
  mismatched.snapshotId = QStringLiteral("wrong-id");
  QVERIFY(!store.discardSnapshot(mismatched, &error));
  gsw::ExternalBackupStore wrongCatalog(root.filePath(QStringLiteral("unrelated")));
  QVERIFY(!wrongCatalog.discardSnapshot(*first, &error));
  QVERIFY(QFileInfo::exists(first->manifestPath));
  QVERIFY2(store.discardSnapshot(*first, &error), qPrintable(error));
  QVERIFY(!QFileInfo::exists(first->manifestPath));
  QCOMPARE(store.snapshots(&error).size(), 1);
  QVERIFY(QFileInfo::exists(projectFile));
  QVERIFY(QFileInfo::exists(image.fileName()));
  // The surviving backup must restore shared data after sibling deletion.

  const QString restoredRoot =
      root.filePath(QStringLiteral("restored"));
  QVERIFY2(store.restore(*second, restoredRoot, &error),
           qPrintable(error));
  QFile restoredManifest(
      QDir(restoredRoot).filePath(QStringLiteral("project.gsw.json")));
  QVERIFY(restoredManifest.open(QIODevice::ReadOnly));
  const QJsonObject restoredProject =
      QJsonDocument::fromJson(restoredManifest.readAll()).object();
  QCOMPARE(restoredProject.value(QStringLiteral("schemaVersion")).toInt(), 2);
  QCOMPARE(restoredProject.value(QStringLiteral("rootPath")).toString(),
           QStringLiteral("project.files"));
  QFile restoredImage(QDir(restoredRoot).filePath(
      QStringLiteral("project.files/images/frame.jpg")));
  QVERIFY(restoredImage.open(QIODevice::ReadOnly));
  QCOMPARE(restoredImage.readAll(), QByteArray("same-image"));
}

void ExternalBackupStoreTests::
    restoresExternallyLinkedDatasetAndSceneIntoManagedData() {
  QTemporaryDir temporary;
  QVERIFY(temporary.isValid());
  QDir root(temporary.path());
  QVERIFY(root.mkpath(QStringLiteral("source/project.files")));
  QVERIFY(root.mkpath(QStringLiteral("external-dataset/images")));
  QVERIFY(root.mkpath(QStringLiteral("external-scene")));
  QVERIFY(root.mkpath(QStringLiteral("backup")));
  const QString projectFile =
      root.filePath(QStringLiteral("source/project.gsw.json"));
  const QString dataRoot =
      root.filePath(QStringLiteral("source/project.files"));
  const QString dataset =
      root.filePath(QStringLiteral("external-dataset"));
  const QString scene =
      root.filePath(QStringLiteral("external-scene/scene.ply"));
  QFile manifest(projectFile);
  QVERIFY(manifest.open(QIODevice::WriteOnly));
  manifest.write(QJsonDocument(QJsonObject{
                   {QStringLiteral("schemaVersion"), 1},
                   {QStringLiteral("rootPath"),
                    QStringLiteral("project.files")},
                   {QStringLiteral("datasetPath"), dataset},
                   {QStringLiteral("scenePath"), scene}})
                   .toJson(QJsonDocument::Compact));
  manifest.close();
  QFile image(QDir(dataset).filePath(QStringLiteral("images/frame.jpg")));
  QVERIFY(image.open(QIODevice::WriteOnly));
  QCOMPARE(image.write("external-image"), qint64(14));
  image.close();
  QFile sceneFile(scene);
  QVERIFY(sceneFile.open(QIODevice::WriteOnly));
  QCOMPARE(sceneFile.write("external-scene"), qint64(14));
  sceneFile.close();

  gsw::ExternalBackupStore store(
      root.filePath(QStringLiteral("backup")));
  QString error;
  const std::optional<gsw::ExternalBackupSnapshot> snapshot =
      store.backupProject(projectFile, dataRoot, &error, dataset, scene);
  QVERIFY2(snapshot.has_value(), qPrintable(error));
  const QString restoredRoot =
      root.filePath(QStringLiteral("restored"));
  QVERIFY2(store.restore(*snapshot, restoredRoot, &error),
           qPrintable(error));

  QVERIFY(QFileInfo::exists(QDir(restoredRoot).filePath(
      QStringLiteral(
          "project.files/external/dataset/images/frame.jpg"))));
  QVERIFY(QFileInfo::exists(QDir(restoredRoot).filePath(
      QStringLiteral(
          "project.files/external/scene/scene.ply"))));
  QFile restoredProject(
      QDir(restoredRoot).filePath(QStringLiteral("project.gsw.json")));
  QVERIFY(restoredProject.open(QIODevice::ReadOnly));
  const QJsonObject project =
      QJsonDocument::fromJson(restoredProject.readAll()).object();
  QCOMPARE(project.value(QStringLiteral("datasetPath")).toString(),
           QStringLiteral("external/dataset"));
  QCOMPARE(project.value(QStringLiteral("scenePath")).toString(),
           QStringLiteral("external/scene/scene.ply"));
}

QTEST_GUILESS_MAIN(ExternalBackupStoreTests)
#include "ExternalBackupStoreTests.moc"
