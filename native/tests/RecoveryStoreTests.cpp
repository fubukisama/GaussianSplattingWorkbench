#include "RecoveryStore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#ifdef Q_OS_WIN
#include <QProcess>
#include <QScopeGuard>
#include <qt_windows.h>
#include <future>
#elif defined(Q_OS_UNIX)
#include <unistd.h>
#endif
#include <QTest>

#include <algorithm>
#include <cmath>

namespace {
QByteArray fileBytes(const QString &path) {
  QFile file(path);
  return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}
} // namespace

class RecoveryStoreTests final : public QObject {
  Q_OBJECT

private slots:
  void recoversAndDiscardsAnUntitledWorkspace();
  void removesRecoveryMetadataWhenWorkspaceBecomesManaged();
  void retainsAndRestoresProjectSnapshots();
#ifdef Q_OS_WIN
  void snapshotRestorePreservesLateWriter();
#elif defined(Q_OS_UNIX)
  void snapshotRestoreRefusesDanglingName();
#endif
  void rejectsUnsafeRecoveryDeletion();
  void rejectsRedirectedSnapshotHistory();
  void preservesViewportGridValuesWithoutLosingRecoveryModelState();
  void legacyRecoveryOmitsViewportGridUntilExplicitlyProvided();
};

void RecoveryStoreTests::recoversAndDiscardsAnUntitledWorkspace() {
  QTemporaryDir temporary;
  QVERIFY(temporary.isValid());
  const QString workspaceBase =
      QDir(temporary.path()).filePath(QStringLiteral("recovery"));
  gsw::RecoveryStore store(workspaceBase);

  QString error;
  const std::optional<gsw::RecoveryWorkspace> started =
      store.beginWorkspace(QStringLiteral("现场重建"), &error);
  QVERIFY2(started.has_value(), qPrintable(error));
  QVERIFY(QFileInfo::exists(started->rootPath));

  QFile payload(
      QDir(started->rootPath).filePath(QStringLiteral("frame.jpg")));
  QVERIFY(payload.open(QIODevice::WriteOnly));
  QCOMPARE(payload.write("frame"), qint64(5));
  payload.close();

  gsw::RecoveryWorkspace checkpoint = *started;
  checkpoint.datasetPath =
      QDir(started->rootPath).filePath(QStringLiteral("dataset"));
  checkpoint.sceneTranslation = QVector3D(2.0F, -1.0F, 0.5F);
  checkpoint.sceneRotation = QQuaternion::fromAxisAndAngle(
      QVector3D(0.0F, 0.0F, 1.0F), 42.0F);
  checkpoint.sceneScale = QVector3D(1.25F, 0.8F, 2.0F);
  checkpoint.sceneCollection = {{"activeId", "second"}, {"objects", QJsonArray{
      QJsonObject{{"id", "first"}, {"path", "first.ply"}},
      QJsonObject{{"id", "second"}, {"path", "second.ply"}}}}};
  QVERIFY2(store.checkpoint(checkpoint, &error), qPrintable(error));

  const QList<gsw::RecoveryWorkspace> recovered =
      gsw::RecoveryStore(workspaceBase).recoverableWorkspaces(&error);
  QVERIFY2(error.isEmpty(), qPrintable(error));
  QCOMPARE(recovered.size(), 1);
  QCOMPARE(recovered.constFirst().sessionId, started->sessionId);
  QCOMPARE(recovered.constFirst().displayName, QStringLiteral("现场重建"));
  QCOMPARE(recovered.constFirst().datasetPath,
           QDir::cleanPath(checkpoint.datasetPath));
  QCOMPARE(recovered.constFirst().sceneTranslation,
           checkpoint.sceneTranslation);
  QVERIFY(1.0F - std::abs(QQuaternion::dotProduct(
                      recovered.constFirst().sceneRotation.normalized(),
                      checkpoint.sceneRotation.normalized())) <
          1.0e-6F);
  QCOMPARE(recovered.constFirst().sceneScale, checkpoint.sceneScale);
  QCOMPARE(recovered.constFirst().sceneCollection, checkpoint.sceneCollection);
  QVERIFY(QFileInfo::exists(QDir(recovered.constFirst().rootPath)
                                .filePath(QStringLiteral("frame.jpg"))));

  QVERIFY2(store.discardWorkspace(recovered.constFirst(), &error),
           qPrintable(error));
  QVERIFY(!QFileInfo::exists(started->rootPath));
  QVERIFY(store.recoverableWorkspaces(&error).isEmpty());
}

void RecoveryStoreTests::removesRecoveryMetadataWhenWorkspaceBecomesManaged() {
  QTemporaryDir temporary;
  QVERIFY(temporary.isValid());
  QDir root(temporary.path());
  const QString workspaceBase =
      root.filePath(QStringLiteral("recovery"));
  gsw::RecoveryStore store(workspaceBase);
  QString error;
  const std::optional<gsw::RecoveryWorkspace> started =
      store.beginWorkspace(QStringLiteral("现场重建"), &error);
  QVERIFY2(started.has_value(), qPrintable(error));

  const QString managedRoot =
      root.filePath(QStringLiteral("saved/project.files"));
  QVERIFY(root.mkpath(QStringLiteral("saved/project.files/.gsw")));
  QVERIFY(QFile::copy(
      QDir(started->rootPath)
          .filePath(QStringLiteral(".gsw/recovery-state.json")),
      QDir(managedRoot)
          .filePath(QStringLiteral(".gsw/recovery-state.json"))));

  QVERIFY2(store.completeWorkspace(*started, managedRoot, &error),
           qPrintable(error));
  QVERIFY(!QFileInfo::exists(started->rootPath));
  QVERIFY(!QFileInfo::exists(
      QDir(managedRoot)
          .filePath(QStringLiteral(".gsw/recovery-state.json"))));
}

void RecoveryStoreTests::retainsAndRestoresProjectSnapshots() {
  QTemporaryDir temporary;
  QVERIFY(temporary.isValid());
  const QDir root(temporary.path());
  QVERIFY(root.mkpath(QStringLiteral("project.files")));
  const QString projectFile =
      root.filePath(QStringLiteral("project.gsw.json"));
  const QString projectData =
      root.filePath(QStringLiteral("project.files"));
  gsw::RecoveryStore store(
      root.filePath(QStringLiteral("recovery-catalog")));

  const auto writeRevision = [&projectFile](const int revision) {
    QFile file(projectFile);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
      return false;
    }
    return file.write(
               QStringLiteral("{\"revision\":%1}").arg(revision).toUtf8()) >
           0;
  };

  QString error;
  QVERIFY(writeRevision(1));
  const std::optional<gsw::ProjectSnapshot> first =
      store.createProjectSnapshot(projectFile, projectData, 2, &error);
  QVERIFY2(first.has_value(), qPrintable(error));

  QVERIFY(writeRevision(2));
  QVERIFY2(store.createProjectSnapshot(projectFile, projectData, 2, &error)
               .has_value(),
           qPrintable(error));
  QVERIFY(writeRevision(3));
  QVERIFY2(store.createProjectSnapshot(projectFile, projectData, 2, &error)
               .has_value(),
           qPrintable(error));
  const std::optional<gsw::ProjectSnapshot> duplicate =
      store.createProjectSnapshot(projectFile, projectData, 2, &error);
  QVERIFY2(duplicate.has_value(), qPrintable(error));

  const QList<gsw::ProjectSnapshot> snapshots =
      store.projectSnapshots(projectData, &error);
  QVERIFY2(error.isEmpty(), qPrintable(error));
  QCOMPARE(snapshots.size(), 2);
  QVERIFY(std::none_of(snapshots.cbegin(), snapshots.cend(),
                       [&first](const gsw::ProjectSnapshot &snapshot) {
                         return snapshot.snapshotId == first->snapshotId;
                       }));
  QCOMPARE(duplicate->snapshotId, snapshots.constFirst().snapshotId);

  const QString restored =
      root.filePath(QStringLiteral("restored.gsw.json"));
  QVERIFY2(store.restoreProjectSnapshot(snapshots.constLast(), restored,
                                        &error),
           qPrintable(error));
  QFile restoredFile(restored);
  QVERIFY(restoredFile.open(QIODevice::ReadOnly));
  QCOMPARE(restoredFile.readAll(), QByteArray("{\"revision\":2}"));
  auto bad = snapshots.first();
  bad.snapshotId = QStringLiteral("wrong-id");
  QVERIFY(!store.discardProjectSnapshot(bad, projectData, &error));
  QVERIFY(!store.discardProjectSnapshot(snapshots.first(), temporary.path() + "/outside", &error));
  QVERIFY(store.discardProjectSnapshot(snapshots.first(), projectData, &error));
  QCOMPARE(store.projectSnapshots(projectData).size(), 1);
  QVERIFY(QFileInfo::exists(projectFile));
  QVERIFY(QFileInfo::exists(restored));
  QVERIFY(QFileInfo::exists(snapshots.last().snapshotPath));
}

#ifdef Q_OS_WIN
void RecoveryStoreTests::snapshotRestorePreservesLateWriter() {
  QTemporaryDir temp;
  QVERIFY(temp.isValid());
  const QDir root(temp.path());
  QVERIFY(root.mkdir("data") && root.mkdir("output"));
  const QDir output(root.filePath("output"));
  const auto target = output.filePath("survey-restored.gsw.json");
  const auto contender = root.filePath("other.gsw.json");
  const QByteArray other = R"({"schemaVersion":1,"revision":"other"})";
  QFile prepared(contender);
  QVERIFY(prepared.open(QIODevice::WriteOnly | QIODevice::NewOnly));
  QCOMPARE(prepared.write(other), other.size());
  prepared.close();
  QCOMPARE(fileBytes(contender), other);

  // Give the real writer substantial JSON to serialize after it starts writing.
  // The event and exclusive move below, not elapsed time, establish the order.
  const QJsonObject state{{"schemaVersion", 1}, {"revision", "snapshot"},
      {"notes", QStringLiteral("survey / frame 0248\tmeasured\n").repeated(256 * 1024)}};
  const auto original = QJsonDocument(state).toJson(QJsonDocument::Compact);
  gsw::RecoveryStore store(root.filePath("catalog"));
  QString error;
  const auto snapshot = store.createProjectSnapshot(original, root.filePath("survey.gsw.json"),
                                                    root.filePath("data"), 2, &error);
  QVERIFY2(snapshot, qPrintable(error));
  const auto history = fileBytes(snapshot->snapshotPath);
  QVERIFY(!history.isEmpty());

  // No other process uses this empty directory. Arm the filesystem notification
  // before starting restore, then claim the final name without replacement.
  const auto all = QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot;
  QVERIFY(output.isEmpty(all));
  const auto watched = QDir::toNativeSeparators(output.path()).toStdWString();
  const auto from = QDir::toNativeSeparators(contender).toStdWString();
  const auto to = QDir::toNativeSeparators(target).toStdWString();
  const auto signal = FindFirstChangeNotificationW(watched.c_str(), FALSE, FILE_NOTIFY_CHANGE_FILE_NAME);
  QVERIFY(signal != INVALID_HANDLE_VALUE);
  const auto closeSignal = qScopeGuard([&] { FindCloseChangeNotification(signal); });
  auto restoring = std::async(std::launch::async, [&] {
    return store.restoreProjectSnapshot(*snapshot, target, &error);
  });
  const bool notified = WaitForSingleObject(signal, 10000) == WAIT_OBJECT_0;
  const bool claimed = notified && MoveFileW(from.c_str(), to.c_str());
  const bool restored = restoring.get();
  QVERIFY2(notified, "no output event observed; fixture inconclusive");
  QVERIFY2(claimed, "other writer did not acquire the free name; fixture inconclusive");
  const auto result = fileBytes(target);
  qInfo("SNAPSHOT_PUBLICATION claimed=1 restored=%d other=%d snapshot=%d",
        int(restored), int(result == other), int(result == original));
  QVERIFY2(result == other, "snapshot restore replaced a later writer's project");
  QVERIFY(!restored);
  QCOMPARE(error, QStringLiteral("恢复目标已存在，未覆盖文件：%1").arg(QDir::toNativeSeparators(target)));
  QCOMPARE(fileBytes(snapshot->snapshotPath), history);
  QCOMPARE(QDir(output.path()).entryList(all), QStringList{QFileInfo(target).fileName()});
  const auto retry = output.filePath("retry.gsw.json");
  QVERIFY2(store.restoreProjectSnapshot(*snapshot, retry, &error), qPrintable(error));
  QCOMPARE(fileBytes(retry), original);
  QCOMPARE(fileBytes(target), other);
}
#elif defined(Q_OS_UNIX)
void RecoveryStoreTests::snapshotRestoreRefusesDanglingName() {
  QTemporaryDir temp;
  QVERIFY(temp.isValid());
  const QDir root(temp.path());
  QVERIFY(root.mkdir("data") && root.mkdir("output"));
  gsw::RecoveryStore store(root.filePath("catalog"));
  QString error;
  const QByteArray original = R"({"revision":1})";
  const auto snapshot = store.createProjectSnapshot(original, root.filePath("survey.gsw.json"),
                                                    root.filePath("data"), 2, &error);
  QVERIFY2(snapshot, qPrintable(error));
  const auto history = fileBytes(snapshot->snapshotPath);
  const auto target = root.filePath("output/survey-restored.gsw.json");
  const auto missing = root.filePath("missing.gsw.json");
  QVERIFY(::symlink(QFile::encodeName(missing).constData(), QFile::encodeName(target).constData()) == 0);
  QVERIFY(QFileInfo(target).isSymbolicLink() && !QFileInfo::exists(target));
  const bool restored = store.restoreProjectSnapshot(*snapshot, target, &error);
  QVERIFY2(!QFileInfo::exists(missing) && QFileInfo(target).isSymbolicLink(),
           "snapshot restore wrote through or replaced a dangling destination");
  QVERIFY(!restored && !error.isEmpty());
  QCOMPARE(fileBytes(snapshot->snapshotPath), history);
  const auto retry = root.filePath("output/retry.gsw.json");
  QVERIFY2(store.restoreProjectSnapshot(*snapshot, retry, &error), qPrintable(error));
  QCOMPARE(fileBytes(retry), original);
}
#endif

void RecoveryStoreTests::rejectsRedirectedSnapshotHistory() {
  for (bool redirectParent : {false, true}) {
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    QDir root(temp.path());
    QVERIFY(root.mkpath("project/.gsw") && root.mkpath("other/history"));
    const QString project = root.filePath("project");
    const QString link = root.filePath(redirectParent ? "project/.gsw" : "project/.gsw/history");
    const QString target = root.filePath(redirectParent ? "other" : "other/history");
    if (redirectParent) QVERIFY(root.rmdir("project/.gsw"));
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
    gsw::RecoveryStore store(root.filePath("catalog"));
    QString error;
    const auto made = store.createProjectSnapshot(QByteArrayLiteral("{\"revision\":1}"),
        root.filePath("sample.gsw"), project, 1, &error);
    QVERIFY2(!made, "must not publish a snapshot through a redirected history directory");
    QVERIFY(!error.isEmpty());
    QVERIFY(QDir(root.filePath("other/history")).isEmpty());
  }
}

void RecoveryStoreTests::rejectsUnsafeRecoveryDeletion() {
  QTemporaryDir temporary;
  QVERIFY(temporary.isValid());
  gsw::RecoveryStore store(QDir(temporary.path()).filePath("catalog"));
  QString error;
  const auto first = store.beginWorkspace("First", &error);
  const auto second = store.beginWorkspace("Second", &error);
  QVERIFY(first && second);
  auto mismatch = *first;
  mismatch.sessionId = second->sessionId;
  QVERIFY(!store.discardWorkspace(mismatch, &error));
  gsw::RecoveryStore outside(QDir(temporary.path()).filePath("outside"));
  QVERIFY(!outside.discardWorkspace(*first, &error));
  auto rootTarget = *first;
  rootTarget.rootPath = QDir(temporary.path()).filePath("catalog");
  QVERIFY(!store.discardWorkspace(rootTarget, &error));
  QCOMPARE(store.recoverableWorkspaces().size(), 2);
  QVERIFY(store.discardWorkspace(*first, &error));
  QCOMPARE(store.recoverableWorkspaces().size(), 1);
  QVERIFY(QFileInfo::exists(second->rootPath));
}

void RecoveryStoreTests::preservesViewportGridValuesWithoutLosingRecoveryModelState() {
  QTemporaryDir temporary;
  QVERIFY(temporary.isValid());
  const QString base = QDir(temporary.path()).filePath("recovery");
  gsw::RecoveryStore store(base);
  QString error;
  const auto started = store.beginWorkspace("Grid recovery", &error);
  QVERIFY2(started.has_value(), qPrintable(error));
  auto checkpoint = *started;
  checkpoint.projectFilePath = QDir(checkpoint.rootPath).filePath("saved.gsw.json");
  checkpoint.datasetPath = QDir(checkpoint.rootPath).filePath("dataset");
  checkpoint.scenePath = QDir(checkpoint.rootPath).filePath("source.ply");
  checkpoint.sceneTranslation = {2.0F, -3.0F, 0.75F};
  checkpoint.sceneRotation = QQuaternion::fromAxisAndAngle({0.0F, 0.0F, 1.0F}, 42.0F);
  checkpoint.sceneScale = {1.25F, 0.8F, 2.0F};
  checkpoint.sceneCollection = {{"activeId", "retained-model"}, {"objects", QJsonArray{
      QJsonObject{{"id", "retained-model"}, {"path", checkpoint.scenePath}, {"visible", false}}}}};
  const QByteArray source("ply\nformat ascii 1.0\nelement vertex 1\nproperty float x\nproperty float y\nproperty float z\nend_header\n1 2 3\n");
  QFile payload(checkpoint.scenePath);
  QVERIFY(payload.open(QIODevice::WriteOnly));
  QCOMPARE(payload.write(source), source.size());
  payload.close();
  const QJsonObject full{{"version", 1}, {"spacingMode", "fixed"}, {"majorSpacing", 2.5},
      {"subdivisions", 5}, {"density", 1.0}, {"displayUnit", "scene"},
      {"gridVisible", true}, {"axesVisible", true}};
  const QList<QJsonValue> values{full, QJsonObject{{"majorSpacing", 0.25}, {"gridVisible", false}},
      QJsonObject{}, QJsonValue(QJsonValue::Null), QJsonValue(QStringLiteral("unexpected")),
      QJsonValue(42), QJsonValue(true), QJsonArray{1, 2},
      QJsonObject{{"version", 99}, {"density", "malformed"}}};
  for (const auto &value : values) {
    // Recovery is a lossless transport for the optional presentation value.
    // Its caller validates/warns; bad view preferences must not drop models.
    checkpoint.viewportGrid = value;
    QVERIFY2(store.checkpoint(checkpoint, &error), qPrintable(error));
    QFile state(QDir(checkpoint.rootPath).filePath(".gsw/recovery-state.json"));
    QVERIFY(state.open(QIODevice::ReadOnly));
    const auto serialized = QJsonDocument::fromJson(state.readAll()).object();
    state.close();
    QVERIFY(serialized.contains("viewportGrid"));
    QCOMPARE(serialized.value("viewportGrid"), value);
    const auto recovered = gsw::RecoveryStore(base).recoverableWorkspaces(&error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(recovered.size(), 1);
    const auto actual = recovered.constFirst();
    QCOMPARE(actual.viewportGrid, value);
    QCOMPARE(actual.sessionId, checkpoint.sessionId);
    QCOMPARE(actual.displayName, checkpoint.displayName);
    QCOMPARE(actual.rootPath, QDir::cleanPath(checkpoint.rootPath));
    QCOMPARE(actual.projectFilePath, QDir::cleanPath(checkpoint.projectFilePath));
    QCOMPARE(actual.datasetPath, QDir::cleanPath(checkpoint.datasetPath));
    QCOMPARE(actual.scenePath, QDir::cleanPath(checkpoint.scenePath));
    QCOMPARE(actual.sceneCollection, checkpoint.sceneCollection);
    QCOMPARE(actual.sceneTranslation, checkpoint.sceneTranslation);
    QCOMPARE(actual.sceneScale, checkpoint.sceneScale);
    QVERIFY(1.0F - std::abs(QQuaternion::dotProduct(actual.sceneRotation.normalized(),
        checkpoint.sceneRotation.normalized())) < 1.0e-6F);
    QVERIFY(actual.updatedUtc.isValid() && actual.updatedUtc >= started->updatedUtc);
    QVERIFY(payload.open(QIODevice::ReadOnly));
    QCOMPARE(payload.readAll(), source);
    payload.close();
  }
}

void RecoveryStoreTests::legacyRecoveryOmitsViewportGridUntilExplicitlyProvided() {
  QTemporaryDir temporary;
  QVERIFY(temporary.isValid());
  const QString base = QDir(temporary.path()).filePath("legacy-recovery");
  gsw::RecoveryStore store(base);
  QString error;
  const auto started = store.beginWorkspace("Legacy view preferences", &error);
  QVERIFY2(started.has_value(), qPrintable(error));
  QVERIFY(started->viewportGrid.isUndefined());
  const QString statePath = QDir(started->rootPath).filePath(".gsw/recovery-state.json");
  QFile state(statePath);
  QVERIFY(state.open(QIODevice::ReadOnly));
  QVERIFY(!QJsonDocument::fromJson(state.readAll()).object().contains("viewportGrid"));
  state.close();
  auto recovered = store.recoverableWorkspaces(&error);
  QVERIFY2(error.isEmpty(), qPrintable(error));
  QCOMPARE(recovered.size(), 1);
  QVERIFY(recovered.constFirst().viewportGrid.isUndefined());
  auto checkpoint = recovered.constFirst();
  checkpoint.viewportGrid = QJsonObject{};
  QVERIFY(store.checkpoint(checkpoint, &error));
  recovered = store.recoverableWorkspaces(&error);
  QCOMPARE(recovered.size(), 1);
  QVERIFY(recovered.constFirst().viewportGrid.isObject());
  QVERIFY(recovered.constFirst().viewportGrid.toObject().isEmpty());
  checkpoint.viewportGrid = QJsonValue(QJsonValue::Undefined);
  QVERIFY(store.checkpoint(checkpoint, &error));
  QVERIFY(state.open(QIODevice::ReadOnly));
  QVERIFY(!QJsonDocument::fromJson(state.readAll()).object().contains("viewportGrid"));
  state.close();
  recovered = store.recoverableWorkspaces(&error);
  QCOMPARE(recovered.size(), 1);
  QVERIFY(recovered.constFirst().viewportGrid.isUndefined());
  QCOMPARE(recovered.constFirst().sessionId, started->sessionId);
  QCOMPARE(recovered.constFirst().rootPath, QDir::cleanPath(started->rootPath));
}

QTEST_GUILESS_MAIN(RecoveryStoreTests)
#include "RecoveryStoreTests.moc"
