#include <QCoreApplication>
#include "ExternalBackupStore.h"
#include "PortableProject.h"
#include "CatalogPathGuard.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QUuid>

#include <algorithm>

namespace gsw {
namespace {

QString normalizedAbsolutePath(const QString &path) {
  return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}

void assignError(QString *target, const QString &message) {
  if (target != nullptr) {
    *target = message;
  }
}

bool pathInside(const QString &root, const QString &candidate) {
  const QString relative =
      QDir(normalizedAbsolutePath(root))
          .relativeFilePath(normalizedAbsolutePath(candidate));
  return !QDir::isAbsolutePath(relative) && relative != QStringLiteral("..") &&
         !relative.startsWith(QStringLiteral("../")) &&
         !relative.startsWith(QStringLiteral("..\\"));
}

QString safeName(QString value) {
  value.replace(QRegularExpression(QStringLiteral(R"([<>:"/\\|?*]+)")),
                QStringLiteral("_"));
  value = value.trimmed();
  return value.isEmpty() ? QStringLiteral("project") : value;
}

QString projectName(const QString &projectFilePath) {
  QString name = QFileInfo(projectFilePath).fileName();
  const QString suffix = QStringLiteral(".gsw.json");
  if (name.endsWith(suffix, Qt::CaseInsensitive)) {
    name.chop(suffix.size());
  } else {
    name = QFileInfo(projectFilePath).completeBaseName();
  }
  return safeName(name);
}

QString projectKey(const QString &projectFilePath) {
  const QByteArray digest =
      QCryptographicHash::hash(
          normalizedAbsolutePath(projectFilePath).toUtf8(),
          QCryptographicHash::Sha256)
          .toHex()
          .left(12);
  return QStringLiteral("%1-%2")
      .arg(projectName(projectFilePath), QString::fromLatin1(digest));
}

QString hashFile(const QString &path, QString *errorMessage) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to read backup source: %1")
                    .arg(file.errorString()));
    return {};
  }
  QCryptographicHash hash(QCryptographicHash::Sha256);
  constexpr qint64 chunkSize = 4LL * 1024LL * 1024LL;
  while (!file.atEnd()) {
    const QByteArray chunk = file.read(chunkSize);
    if (file.error() != QFileDevice::NoError) {
      assignError(errorMessage,
                  QCoreApplication::translate("Workbench", "Unable to hash backup source: %1")
                      .arg(file.errorString()));
      return {};
    }
    hash.addData(chunk);
  }
  return QString::fromLatin1(hash.result().toHex());
}

QString storeObject(const QString &sourcePath, const QString &objectsRoot,
                    QString *errorMessage) {
  QFile input(sourcePath);
  if (!input.open(QIODevice::ReadOnly)) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to open backup source: %1")
                    .arg(input.errorString()));
    return {};
  }
  QTemporaryFile temporary(
      QDir(objectsRoot).filePath(QStringLiteral(".partial-XXXXXX")));
  if (!temporary.open()) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to create backup object: %1")
                    .arg(temporary.errorString()));
    return {};
  }
  QCryptographicHash hash(QCryptographicHash::Sha256);
  constexpr qint64 chunkSize = 4LL * 1024LL * 1024LL;
  while (!input.atEnd()) {
    const QByteArray chunk = input.read(chunkSize);
    if (input.error() != QFileDevice::NoError ||
        temporary.write(chunk) != chunk.size()) {
      const QString detail =
          input.error() != QFileDevice::NoError ? input.errorString()
                                                : temporary.errorString();
      assignError(errorMessage,
                  QCoreApplication::translate("Workbench", "Unable to write backup object: %1")
                      .arg(detail));
      return {};
    }
    hash.addData(chunk);
  }
  input.close();
  if (!temporary.flush()) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to flush backup object: %1")
                    .arg(temporary.errorString()));
    return {};
  }
  temporary.close();

  const QString sha256 = QString::fromLatin1(hash.result().toHex());
  QString verificationError;
  if (hashFile(sourcePath, &verificationError) != sha256) {
    assignError(errorMessage,
                verificationError.isEmpty()
                    ? QCoreApplication::translate("Workbench", "Backup source changed while it was being copied.")
                    : verificationError);
    return {};
  }
  const QString objectPath =
      QDir(objectsRoot).filePath(sha256 + QStringLiteral(".object"));
  // Objects can be shared by older snapshots. Only our temporary file is
  // disposable; a read failure or a different digest never grants ownership.
  const QFileInfo existing(objectPath);
  const bool redirected = existing.isSymLink() || existing.isJunction();
  if (!redirected && existing.isFile()) {
    if (hashFile(objectPath, &verificationError) == sha256) return sha256;
    assignError(errorMessage,
                verificationError.isEmpty()
                    ? QCoreApplication::translate("Workbench", "Backup object checksum mismatch: %1")
                          .arg(objectPath)
                    : QDir::toNativeSeparators(objectPath) + QLatin1Char('\n') + verificationError);
    return {};
  }
  if (redirected || existing.exists() || !temporary.rename(objectPath)) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to publish backup object: %1")
                    .arg(objectPath));
    return {};
  }
  temporary.setAutoRemove(false);
  return sha256;
}

std::optional<ExternalBackupSnapshot>
readSnapshot(const QString &manifestPath, QJsonObject *manifestRoot,
             QString *errorMessage) {
  QFile manifest(manifestPath);
  if (!manifest.open(QIODevice::ReadOnly)) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to open backup manifest: %1")
                    .arg(manifest.errorString()));
    return std::nullopt;
  }
  QJsonParseError parseError;
  const QJsonDocument document =
      QJsonDocument::fromJson(manifest.readAll(), &parseError);
  if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Invalid backup manifest: %1")
                    .arg(parseError.errorString()));
    return std::nullopt;
  }
  const QJsonObject root = document.object();
  if (root.value(QStringLiteral("schemaVersion")).toInt() != 1 ||
      !root.value(QStringLiteral("files")).isArray()) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unsupported backup manifest."));
    return std::nullopt;
  }
  ExternalBackupSnapshot snapshot;
  snapshot.snapshotId =
      root.value(QStringLiteral("snapshotId")).toString();
  snapshot.manifestPath = normalizedAbsolutePath(manifestPath);
  snapshot.projectKey =
      root.value(QStringLiteral("projectKey")).toString();
  snapshot.projectName =
      root.value(QStringLiteral("projectName")).toString();
  snapshot.createdUtc = QDateTime::fromString(
      root.value(QStringLiteral("createdUtc")).toString(), Qt::ISODate);
  snapshot.fileCount =
      root.value(QStringLiteral("files")).toArray().size();
  snapshot.totalBytes =
      root.value(QStringLiteral("totalBytes")).toInteger();
  if (!snapshot.isValid()) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Backup manifest is incomplete."));
    return std::nullopt;
  }
  if (manifestRoot != nullptr) {
    *manifestRoot = root;
  }
  return snapshot;
}

} // namespace

ExternalBackupStore::ExternalBackupStore(QString backupRoot)
    : mBackupRoot(
          QDir(normalizedAbsolutePath(backupRoot))
              .filePath(QStringLiteral("Gaussian Scene Workbench Backups"))) {}

std::optional<ExternalBackupSnapshot>
ExternalBackupStore::backupProject(const QString &projectFilePath,
                                   const QString &projectDataRoot,
                                   QString *errorMessage,
                                   const QString &linkedDatasetPath,
                                   const QString &linkedScenePath) const {
  if (errorMessage != nullptr) {
    errorMessage->clear();
  }
  const QString projectFile = normalizedAbsolutePath(projectFilePath);
  const QString dataRoot = normalizedAbsolutePath(projectDataRoot);
  const bool packed=projectFile.endsWith(QStringLiteral(".gsw"),Qt::CaseInsensitive)&&!portable::legacyJson(projectFile);
  if (!QFileInfo(projectFile).isFile() || (!packed && !QFileInfo(dataRoot).isDir())) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Project file or data directory is missing."));
    return std::nullopt;
  }
  if (pathInside(dataRoot, mBackupRoot)) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Choose a backup location outside the project "
                               "data directory."));
    return std::nullopt;
  }

  const QString key = projectKey(projectFile);
  const QString projectBackupRoot = QDir(mBackupRoot).filePath(key);
  const QString objectsRoot =
      QDir(projectBackupRoot).filePath(QStringLiteral("objects"));
  const QString snapshotsRoot =
      QDir(projectBackupRoot).filePath(QStringLiteral("snapshots"));
  // Validate each child of the configured location before creating anything
  // below it. A single recursive mkpath could already write through a junction.
  const QString location = QFileInfo(mBackupRoot).absolutePath();
  for (const QString &directory : {mBackupRoot, projectBackupRoot, objectsRoot, snapshotsRoot}) {
    const QFileInfo node(directory);
    if (node.isSymLink() || node.isJunction() || !QDir().mkpath(directory) ||
        !safeCatalogChild(location, directory)) {
      assignError(errorMessage,
                  QCoreApplication::translate("Workbench", "Unable to create external backup store: %1")
                      .arg(directory));
      return std::nullopt;
    }
  }

  struct SourceFile {
    QString path;
    QString restorePath;
  };
  QList<SourceFile> sourceFiles = {
      {projectFile, QFileInfo(projectFile).fileName()}};
  // The verified archive already owns all linked assets. A backup of a
  // portable project is the exact file, not a second copy of its working tree.
  const QString dataDirectoryName = packed ? QString() : QFileInfo(dataRoot).fileName();
  if(!packed){
    QDirIterator iterator(dataRoot,
                        QDir::Files | QDir::Hidden | QDir::System |
                            QDir::NoSymLinks,
                        QDirIterator::Subdirectories);
  while (iterator.hasNext()) {
    const QString source = iterator.next();
    const QString relative = QDir(dataRoot).relativeFilePath(source);
    sourceFiles.append(
        {source, QDir(dataDirectoryName).filePath(relative)});
  }
  }
  QString datasetPathOverride;
  QString scenePathOverride;
  const QString linkedDataset =
      linkedDatasetPath.isEmpty()
          ? QString()
          : normalizedAbsolutePath(linkedDatasetPath);
  const QString linkedScene =
      linkedScenePath.isEmpty() ? QString()
                                : normalizedAbsolutePath(linkedScenePath);
  if (!packed && !linkedDataset.isEmpty() && QFileInfo(linkedDataset).isDir() &&
      !pathInside(dataRoot, linkedDataset)) {
    datasetPathOverride = QStringLiteral("external/dataset");
    QDirIterator datasetIterator(
        linkedDataset,
        QDir::Files | QDir::Hidden | QDir::System | QDir::NoSymLinks,
        QDirIterator::Subdirectories);
    while (datasetIterator.hasNext()) {
      const QString source = datasetIterator.next();
      const QString relative =
          QDir(linkedDataset).relativeFilePath(source);
      sourceFiles.append(
          {source,
           QDir(dataDirectoryName)
               .filePath(QDir(datasetPathOverride).filePath(relative))});
    }
  }
  if (!packed && !linkedScene.isEmpty() && QFileInfo(linkedScene).isFile() &&
      !pathInside(dataRoot, linkedScene)) {
    if (!linkedDataset.isEmpty() && !datasetPathOverride.isEmpty() &&
        pathInside(linkedDataset, linkedScene)) {
      scenePathOverride =
          QDir(datasetPathOverride)
              .filePath(QDir(linkedDataset).relativeFilePath(linkedScene));
    } else {
      scenePathOverride =
          QDir(QStringLiteral("external/scene"))
              .filePath(QFileInfo(linkedScene).fileName());
      sourceFiles.append(
          {linkedScene,
           QDir(dataDirectoryName).filePath(scenePathOverride)});
    }
  }
  std::sort(sourceFiles.begin(), sourceFiles.end(),
            [](const SourceFile &left, const SourceFile &right) {
              return left.restorePath < right.restorePath;
            });

  QJsonArray files;
  qint64 totalBytes = 0;
  for (const SourceFile &source : sourceFiles) {
    const QString sha256 =
        storeObject(source.path, objectsRoot, errorMessage);
    if (sha256.isEmpty()) {
      return std::nullopt;
    }
    const qint64 size = QFileInfo(source.path).size();
    files.append(QJsonObject{
        {QStringLiteral("restorePath"),
         QDir::fromNativeSeparators(source.restorePath)},
        {QStringLiteral("sha256"), sha256},
        {QStringLiteral("size"), size}});
    totalBytes += size;
  }

  const QString snapshotId =
      QUuid::createUuid().toString(QUuid::WithoutBraces);
  const QDateTime createdUtc = QDateTime::currentDateTimeUtc();
  const QString manifestPath =
      QDir(snapshotsRoot)
          .filePath(QStringLiteral("%1-%2.backup.json")
                        .arg(createdUtc.toString(
                                 QStringLiteral("yyyyMMdd-HHmmsszzz")),
                             snapshotId));
  const QJsonObject manifest{
      {QStringLiteral("schemaVersion"), 1},
      {QStringLiteral("snapshotId"), snapshotId},
      {QStringLiteral("projectKey"), key},
      {QStringLiteral("projectName"), projectName(projectFile)},
      {QStringLiteral("createdUtc"),
       createdUtc.toString(Qt::ISODateWithMs)},
      {QStringLiteral("projectRestorePath"),
       QFileInfo(projectFile).fileName()},
      {QStringLiteral("dataDirectoryName"), dataDirectoryName},
      {QStringLiteral("datasetPathOverride"), datasetPathOverride},
      {QStringLiteral("scenePathOverride"), scenePathOverride},
      {QStringLiteral("totalBytes"), totalBytes},
      {QStringLiteral("files"), files}};
  QSaveFile output(manifestPath);
  output.setDirectWriteFallback(false);
  if (!output.open(QIODevice::WriteOnly)) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to create backup manifest: %1")
                    .arg(output.errorString()));
    return std::nullopt;
  }
  const QByteArray serialized =
      QJsonDocument(manifest).toJson(QJsonDocument::Indented);
  if (output.write(serialized) != serialized.size()) {
    output.cancelWriting();
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to write backup manifest: %1")
                    .arg(output.errorString()));
    return std::nullopt;
  }
  if (!output.commit()) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to commit backup manifest: %1")
                    .arg(output.errorString()));
    return std::nullopt;
  }
  return ExternalBackupSnapshot{
      snapshotId, normalizedAbsolutePath(manifestPath), key,
      projectName(projectFile), createdUtc, files.size(), totalBytes};
}

QList<ExternalBackupSnapshot>
ExternalBackupStore::snapshots(QString *errorMessage) const {
  if (errorMessage != nullptr) {
    errorMessage->clear();
  }
  QList<ExternalBackupSnapshot> result;
  if (!QDir(mBackupRoot).exists()) {
    return result;
  }
  QStringList invalid;
  QDirIterator iterator(mBackupRoot, {QStringLiteral("*.backup.json")},
                        QDir::Files | QDir::NoSymLinks,
                        QDirIterator::Subdirectories);
  while (iterator.hasNext()) {
    const QString path = iterator.next();
    QString readError;
    const std::optional<ExternalBackupSnapshot> snapshot =
        readSnapshot(path, nullptr, &readError);
    if (snapshot.has_value()) {
      result.append(*snapshot);
    } else {
      invalid.append(QStringLiteral("%1: %2").arg(path, readError));
    }
  }
  std::sort(result.begin(), result.end(),
            [](const ExternalBackupSnapshot &left,
               const ExternalBackupSnapshot &right) {
              return left.createdUtc > right.createdUtc;
            });
  if (!invalid.isEmpty()) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Some external backups are invalid:\n%1")
                    .arg(invalid.join(QLatin1Char('\n'))));
  }
  return result;
}

bool ExternalBackupStore::discardSnapshot(const ExternalBackupSnapshot &snapshot,
                                         QString *errorMessage) const {
  const auto stored = readSnapshot(snapshot.manifestPath, nullptr, errorMessage);
  if (!safeCatalogChild(mBackupRoot, snapshot.manifestPath) || !stored ||
      stored->snapshotId != snapshot.snapshotId || stored->projectKey != snapshot.projectKey) {
    assignError(errorMessage, QCoreApplication::translate("Workbench", "快照位置或标识不匹配，已拒绝删除。"));
    return false;
  }
  // Objects are shared by multiple manifests; deleting them would break other backups.
  if (!QFile::remove(snapshot.manifestPath)) {
    assignError(errorMessage, QCoreApplication::translate("Workbench", "无法删除快照文件：%1").arg(snapshot.manifestPath));
    return false;
  }
  return true;
}

bool ExternalBackupStore::restore(
    const ExternalBackupSnapshot &snapshot, const QString &destinationRoot,
    QString *errorMessage) const {
  if (errorMessage != nullptr) {
    errorMessage->clear();
  }
  QJsonObject manifest;
  const std::optional<ExternalBackupSnapshot> stored =
      readSnapshot(snapshot.manifestPath, &manifest, errorMessage);
  if (!stored.has_value() ||
      stored->snapshotId != snapshot.snapshotId) {
    if (stored.has_value()) {
      assignError(errorMessage,
                  QCoreApplication::translate("Workbench", "Backup snapshot identity mismatch."));
    }
    return false;
  }
  const QJsonArray files =
      manifest.value(QStringLiteral("files")).toArray();
  const auto directoryError = [&] {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to create backup restore directory."));
    return false;
  };
  const auto occupied = [&] {
    assignError(errorMessage, QCoreApplication::translate("Workbench", "恢复目标已存在，未覆盖文件：%1")
                                  .arg(QDir::toNativeSeparators(destinationRoot)));
    return false;
  };
  const auto emptyDirectory = [](const QFileInfo &info) {
    return info.isDir() && !info.isSymLink() && !info.isJunction() && info.isReadable() &&
           QDir(info.filePath()).isEmpty(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
  };
  const QFileInfo requested(normalizedAbsolutePath(destinationRoot));
  if (destinationRoot.trimmed().isEmpty() || requested.isRoot()) return directoryError();
  const bool wasEmpty = requested.exists();
  if ((wasEmpty && !emptyDirectory(requested)) || requested.isSymLink() || requested.isJunction())
    return occupied();
  const auto created = requested.birthTime();

  // Stage next to the first missing component so failure leaves no part of
  // a nested destination behind. Only the private sibling is auto-removed.
  QFileInfo slot = requested;
  QString suffix;
  while (!slot.dir().exists()) {
    const QFileInfo parent(slot.absolutePath());
    if (wasEmpty || parent.exists() || parent.isSymLink() || parent.isJunction() ||
        parent.filePath() == slot.filePath()) return directoryError();
    suffix.prepend(QLatin1Char('/') + slot.fileName());
    slot = parent;
  }
  QTemporaryDir staged(slot.dir().filePath(QStringLiteral(".gsw-restore-XXXXXX")));
  if (!staged.isValid()) return directoryError();
  const QString destination = staged.path() + suffix;
  const auto projectPath = manifest.value(QStringLiteral("projectRestorePath")).toString();
  const auto dataDirectoryName = manifest.value(QStringLiteral("dataDirectoryName")).toString();
  const auto component = [](const QString &name) {
    return !name.isEmpty() && name != QStringLiteral(".") && name != QStringLiteral("..") &&
           !name.contains(QLatin1Char('/')) && !name.contains(QLatin1Char('\\')) &&
           !QDir::isAbsolutePath(name) && QFileInfo(name).fileName() == name;
  };
  if (!component(projectPath) || (!dataDirectoryName.isEmpty() && !component(dataDirectoryName))) {
    assignError(errorMessage, QCoreApplication::translate("Workbench", "Backup manifest contains an invalid file."));
    return false;
  }
  bool projectCopied = false;
  const QString projectBackupRoot =
      QFileInfo(QFileInfo(snapshot.manifestPath).absolutePath())
          .absolutePath();
  const QString objectsRoot =
      QDir(projectBackupRoot).filePath(QStringLiteral("objects"));
  static const QRegularExpression digestPattern(QStringLiteral("^[0-9a-f]{64}$"));
  for (const QJsonValue &value : files) {
    const QJsonObject file = value.toObject();
    const QString relative =
        file.value(QStringLiteral("restorePath")).toString();
    const QString sha256 =
        file.value(QStringLiteral("sha256")).toString();
    const qint64 size = file.value(QStringLiteral("size")).toInteger(-1);
    const QString target = QDir(destination).filePath(relative);
    const QString object =
        QDir(objectsRoot).filePath(sha256 + QStringLiteral(".object"));
    const QFileInfo objectInfo(object);
    if ((relative != projectPath &&
         (dataDirectoryName.isEmpty() || !relative.startsWith(dataDirectoryName + QLatin1Char('/')))) ||
        relative.isEmpty() || QDir::isAbsolutePath(relative) || QDir::cleanPath(relative) != relative ||
        !pathInside(destination, target) || sha256.size() != 64 || !digestPattern.match(sha256).hasMatch() ||
        size < 0 || !objectInfo.isFile() || objectInfo.size() != size) {
      assignError(errorMessage,
                  QCoreApplication::translate("Workbench", "Backup manifest contains an invalid file."));
      return false;
    }
    if (!QDir().mkpath(QFileInfo(target).absolutePath())) {
      assignError(errorMessage,
                  QCoreApplication::translate("Workbench", "Unable to create restored directory: %1")
                      .arg(QFileInfo(target).absolutePath()));
      return false;
    }
    // Two distinct sources (e.g. a managed photo and a linked photo) may
    // map to the same restore path. Never replace a previously staged file.
    QFile input(object);
    QFile output(target);
    if (!input.open(QIODevice::ReadOnly)) {
      assignError(errorMessage, QCoreApplication::translate("Workbench", "Unable to read backup source: %1")
                                    .arg(input.errorString()));
      return false;
    }
    if (!output.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
      assignError(errorMessage,
                  QCoreApplication::translate("Workbench", "Unable to restore backup file: %1")
                      .arg(relative));
      return false;
    }
    // Validate the same stream that will be published, not a prior open.
    QCryptographicHash digest(QCryptographicHash::Sha256);
    qint64 copied = 0;
    while (!input.atEnd()) {
      const QByteArray chunk = input.read(4LL * 1024LL * 1024LL);
      if (input.error() != QFileDevice::NoError || chunk.isEmpty() || chunk.size() > size - copied) {
        assignError(errorMessage, QCoreApplication::translate("Workbench", "Unable to restore backup file: %1")
                                      .arg(relative));
        return false;
      }
      if (output.write(chunk) != chunk.size()) {
        assignError(errorMessage,
                    QCoreApplication::translate("Workbench", "Unable to write restored file: %1")
                        .arg(relative));
        return false;
      }
      digest.addData(chunk);
      copied += chunk.size();
    }
    if (copied != size || digest.result().toHex() != sha256.toLatin1()) {
      assignError(errorMessage, QCoreApplication::translate("Workbench", "Backup object checksum mismatch: %1")
                                    .arg(object));
      return false;
    }
    const bool flushed = output.flush();
    output.close();
    if (!flushed || output.error() != QFileDevice::NoError) {
      assignError(errorMessage,
                  QCoreApplication::translate("Workbench", "Unable to publish restored file: %1")
                      .arg(relative));
      return false;
    }
    if (relative == projectPath) projectCopied = true;
  }
  if (!projectCopied) {
    assignError(errorMessage, QCoreApplication::translate("Workbench", "Backup manifest contains an invalid file."));
    return false;
  }
  const QString datasetPathOverride =
      manifest.value(QStringLiteral("datasetPathOverride")).toString();
  const QString scenePathOverride =
      manifest.value(QStringLiteral("scenePathOverride")).toString();
  if (!dataDirectoryName.isEmpty() || !datasetPathOverride.isEmpty() ||
      !scenePathOverride.isEmpty()) {
    const QString restoredProject = QDir(destination).filePath(projectPath);
    QFile projectFile(restoredProject);
    if (!projectFile.open(QIODevice::ReadOnly)) {
      assignError(errorMessage,
                  QCoreApplication::translate("Workbench", "Unable to open restored project for link "
                                 "repair: %1")
                      .arg(projectFile.errorString()));
      return false;
    }
    QJsonParseError parseError;
    QJsonDocument projectDocument =
        QJsonDocument::fromJson(projectFile.readAll(), &parseError);
    projectFile.close();
    if (parseError.error != QJsonParseError::NoError ||
        !projectDocument.isObject()) {
      assignError(errorMessage,
                  QCoreApplication::translate("Workbench", "Restored project JSON is invalid: %1")
                      .arg(parseError.errorString()));
      return false;
    }
    QJsonObject project = projectDocument.object();
    if (!dataDirectoryName.isEmpty()) {
      project.insert(QStringLiteral("rootPath"), dataDirectoryName);
    }
    if (!datasetPathOverride.isEmpty()) {
      project.insert(QStringLiteral("datasetPath"),
                     datasetPathOverride);
    }
    if (!scenePathOverride.isEmpty()) {
      project.insert(QStringLiteral("scenePath"), scenePathOverride);
    }
    QSaveFile repairedProject(restoredProject);
    repairedProject.setDirectWriteFallback(false);
    if (!repairedProject.open(QIODevice::WriteOnly)) {
      assignError(errorMessage,
                  QCoreApplication::translate("Workbench", "Unable to repair restored project links: %1")
                      .arg(repairedProject.errorString()));
      return false;
    }
    const QByteArray repaired =
        QJsonDocument(project).toJson(QJsonDocument::Indented);
    if (repairedProject.write(repaired) != repaired.size()) {
      repairedProject.cancelWriting();
      assignError(errorMessage,
                  QCoreApplication::translate("Workbench", "Unable to write restored project links: %1")
                      .arg(repairedProject.errorString()));
      return false;
    }
    if (!repairedProject.commit()) {
      assignError(errorMessage,
                  QCoreApplication::translate("Workbench", "Unable to commit restored project links: %1")
                      .arg(repairedProject.errorString()));
      return false;
    }
  }

  // A missing root is one same-volume rename, including any missing parents.
  const QFileInfo current(slot.filePath());
  if (!wasEmpty) {
    if (current.exists() || current.isSymLink() || current.isJunction()) return occupied();
    if (!slot.dir().rename(QFileInfo(staged.path()).fileName(), slot.fileName()))
      return directoryError();
    staged.setAutoRemove(false);
    return true;
  }

  // Preserve an existing empty directory itself (including its ACL and any
  // open handles). Reserve only a new, empty marker. Two simultaneous restores
  // must not interleave publication even if their project names differ.
  if (!emptyDirectory(current) || current.birthTime() != created) return occupied();
  QDir target(current.filePath());
  const auto marker = QStringLiteral(".gsw-restore-claim");
  if (!target.mkdir(marker)) return occupied();
  const auto release = qScopeGuard([&] { target.rmdir(marker); });
  const auto entries = target.entryList(QDir::AllEntries | QDir::Hidden | QDir::System |
                                        QDir::NoDotAndDotDot);
  if (entries.size() != 1 || entries.front() != marker) return occupied();

  // The manifest contains only the top-level project and its optional data
  // tree. Expose the project last; never merge the tree with another writer.
  QDir prepared(staged.path());
  const bool hasData = !dataDirectoryName.isEmpty() && prepared.exists(dataDirectoryName);
  const auto data = target.filePath(dataDirectoryName);
  if (hasData && !prepared.rename(dataDirectoryName, data)) return directoryError();
  if (!prepared.rename(projectPath, target.filePath(projectPath))) {
    if (hasData) {
      // The tree was briefly visible. If it can be moved aside, keep it for
      // manual inspection rather than recursively deleting possible edits.
      if (target.rename(dataDirectoryName, prepared.filePath(dataDirectoryName)))
        staged.setAutoRemove(false);
    }
    return directoryError();
  }
  return true;
}

QString ExternalBackupStore::rootPath() const { return mBackupRoot; }

} // namespace gsw
