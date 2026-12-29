#include <QCoreApplication>
#include <QCryptographicHash>
#include "WorkspaceDocument.h"
#include "PlyPayload.h"
#include "SnapshotPlyIdentity.h"
#include "GlbImportRecord.h"
#include "SceneTransformComparison.h"
#include "E57Import.h"
#include "PtxImport.h"
#include "UntitledWorkspaceStorage.h"
#include "ViewportGridSettings.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QRegularExpression>
#include <QSet>
#include <QUuid>

#include <algorithm>
#include <cmath>

namespace gsw {

enum class PlyCheck { Header, Import, WorkingCopy };
static PlyMetadata readPlyMetadata(const QString &filePath, QString *errorMessage,
                                   PlyCheck check, QJsonObject *station = nullptr,
                                   const std::function<void()> &poll = {});

namespace {
QString normalizedAbsolutePath(const QString &path) {
  return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}

Qt::CaseSensitivity pathCaseSensitivity() {
#ifdef Q_OS_WIN
  return Qt::CaseInsensitive;
#else
  return Qt::CaseSensitive;
#endif
}

bool pathsEqual(const QString &left, const QString &right) {
  return normalizedAbsolutePath(left).compare(normalizedAbsolutePath(right),
                                              pathCaseSensitivity()) == 0;
}

// Station names, paths and vertex counts may coincide. A project must never
// attach the saved pose and sensor fields to another station's working PLY.
// Reuse the standalone import checks, without looking up the original E57.
bool verifyStationFile(const QString &path, const QJsonObject &expected, QString *error) {
  QJsonObject actual;
  if (QFileInfo(path).isFile() &&
      readPlyMetadata(path, nullptr, PlyCheck::Import, &actual).valid &&
      actual == expected) return true;
  if (error) *error = QDir::toNativeSeparators(path) + QLatin1Char('\n') +
      QCoreApplication::translate("Workbench", "无法验证 E57 扫描站工作文件；工程未修改。");
  return false;
}

bool verifyStationFiles(const QList<SceneObject> &objects, QString *error) {
  for (const auto &o : objects)
    if (!o.e57Station.isEmpty() && !verifyStationFile(o.path, o.e57Station, error)) return false;
  return true;
}

bool pointEditError(const QString &source, QString *error) {
  if (error) *error = QCoreApplication::translate(
      "Workbench", "无法核对模型的删点记录：%1").arg(QDir::toNativeSeparators(source));
  return false;
}

// Prepare before mutating the document. The reader must not quietly drop a crop
// if a model or its immutable record is missing, corrupt or out of date.
bool verifyCollectionPointEdits(const QJsonObject &state, const QString &root,
                                QHash<QString, QBitArray> *masks, QString *error) {
  QSet<QString> ids;
  for (const auto &row : state.value(QStringLiteral("objects")).toArray()) {
    const auto item = row.toObject();
    const auto id = item.value(QStringLiteral("id")).toString();
    const auto path = item.value(QStringLiteral("path")).toString();
    const auto crop = item.value(QStringLiteral("pointEditKey"));
    if (!crop.isUndefined()) {
      if (id.isEmpty() || ids.contains(id) || path.isEmpty()) return pointEditError(path, error);
      const auto source = QDir::isAbsolutePath(path) ? normalizedAbsolutePath(path)
          : normalizedAbsolutePath(QDir(root).filePath(path));
      const auto metadata = WorkspaceDocument::inspectPly(source);
      if (!metadata.valid || metadata.looksLikeMesh() || metadata.vertexCount != item.value("vertexCount").toInteger())
        return pointEditError(source, error);
      QBitArray mask;
      if (!pointEdits::read(root, crop.toString(), source, metadata.vertexCount, &mask, error)) return false;
      masks->insert(id, std::move(mask));
    } else if (masks->contains(id)) {
      return pointEditError(path, error);
    }
    ids.insert(id);
  }
  return true;
}

bool relativePathInside(const QString &rootPath, const QString &candidatePath,
                        QString *relativePath = nullptr) {
  if (rootPath.isEmpty() || candidatePath.isEmpty()) {
    return false;
  }
  const QString relative =
      QDir(rootPath).relativeFilePath(normalizedAbsolutePath(candidatePath));
  const bool inside = !QDir::isAbsolutePath(relative) &&
                      relative != QStringLiteral("..") &&
                      !relative.startsWith(QStringLiteral("../")) &&
                      !relative.startsWith(QStringLiteral("..\\"));
  if (inside && relativePath != nullptr) {
    *relativePath = relative;
  }
  return inside;
}

QString portablePathForRoot(const QString &absolutePath,
                            const QString &rootPath) {
  QString relative;
  return relativePathInside(rootPath, absolutePath, &relative) ? relative
                                                               : absolutePath;
}

QString remapManagedPath(const QString &absolutePath,
                         const QString &oldRootPath,
                         const QString &newRootPath) {
  if (absolutePath.isEmpty()) {
    return {};
  }
  QString relative;
  if (!relativePathInside(oldRootPath, absolutePath, &relative)) {
    return absolutePath;
  }
  return relative == QStringLiteral(".")
             ? newRootPath
             : QDir::cleanPath(QDir(newRootPath).filePath(relative));
}

QJsonObject cameraInfoWithPortablePath(QJsonObject info, const QString &oldRoot,
                                     const QString &newRoot, bool portable) {
  if (info.isEmpty()) return info;
  const QString path = remapManagedPath(info.value(QStringLiteral("metadataPath")).toString(), oldRoot, newRoot);
  info.insert(QStringLiteral("metadataPath"), portable ? portablePathForRoot(path, newRoot) : path);
  return info;
}

// This is a cached presentation/identity record only. Actual camera/image/K
// admission is always revalidated by the shared backend before training.
QJsonObject cameraInfoForDataset(const QString &datasetPath, const QJsonObject &expected = {}) {
  if (datasetPath.isEmpty()) return {};
  const QDir dataset(datasetPath);
  const QString metadata = dataset.filePath(QStringLiteral("camera_dataset.json"));
  const QString infoPath = dataset.filePath(QStringLiteral("camera_dataset_info.json"));
  const auto failure = [&](const char *code) {
    QJsonObject info = expected;
    info.insert(QStringLiteral("version"), 1);
    info.insert(QStringLiteral("schema"), QStringLiteral("gsw.camera_dataset/1"));
    info.insert(QStringLiteral("posePolicy"), QStringLiteral("locked"));
    info.insert(QStringLiteral("metadataPath"), expected.value(QStringLiteral("metadataPath")).toString(metadata));
    info.insert(QStringLiteral("blocked"), true);
    info.insert(QStringLiteral("errors"), QJsonArray{QString::fromLatin1(code)});
    return info;
  };
  const QFileInfo infoFile(infoPath);
  if (!infoFile.exists()) {
    return (!expected.isEmpty() || QFileInfo(metadata).exists())
        ? failure("camera_dataset_info_missing") : QJsonObject();
  }
  if (!infoFile.isFile() || infoFile.isSymLink() || infoFile.size() > 4 * 1024 * 1024)
    return failure("camera_dataset_info_invalid");
  QFile file(infoPath);
  if (!file.open(QIODevice::ReadOnly)) return failure("camera_dataset_info_unreadable");
  const auto document = QJsonDocument::fromJson(file.readAll());
  if (!document.isObject()) return failure("camera_dataset_info_invalid");
  QJsonObject info = document.object();
  if (info.value(QStringLiteral("version")).toInt() != 1 ||
      info.value(QStringLiteral("schema")).toString() != QStringLiteral("gsw.camera_dataset/1") ||
      info.value(QStringLiteral("posePolicy")).toString() != QStringLiteral("locked") ||
      info.value(QStringLiteral("dataIdentity")).toString().isEmpty())
    return failure("camera_dataset_info_invalid");
  const QString storedPath = info.value(QStringLiteral("metadataPath")).toString();
  const QString canonicalPath = QDir::cleanPath(QDir::isAbsolutePath(storedPath)
      ? storedPath : dataset.filePath(storedPath));
  if (storedPath.isEmpty() || !relativePathInside(datasetPath, canonicalPath))
    return failure("camera_dataset_info_path_invalid");
  const QString expectedIdentity = expected.value(QStringLiteral("dataIdentity")).toString();
  if (!expectedIdentity.isEmpty() && expectedIdentity != info.value(QStringLiteral("dataIdentity")).toString())
    return failure("camera_data_identity_mismatch");
  info.insert(QStringLiteral("metadataPath"), canonicalPath);
  return info;
}

QString projectStem(const QString &projectFilePath) {
  QString name = QFileInfo(projectFilePath).fileName();
  const QString suffix = QStringLiteral(".gsw.json");
  if (name.endsWith(suffix, Qt::CaseInsensitive)) {
    name.chop(suffix.size());
  } else {
    name = QFileInfo(projectFilePath).completeBaseName();
  }
  return name.isEmpty() ? QStringLiteral("Gaussian Scene Project") : name;
}

void assignError(QString *target, const QString &message) {
  if (target != nullptr) {
    *target = message;
  }
}

bool workflowKindSupported(const QString &kind) {
  return kind == QStringLiteral("scale_version") ||
         kind == QStringLiteral("initialization_version") ||
         kind == QStringLiteral("geometry_product") ||
         kind == QStringLiteral("training_batch");
}

bool workflowRelativePath(const QString &path, QString *relative) {
  const QString portable = QDir::fromNativeSeparators(path);
  const QString clean = QDir::cleanPath(portable);
  if (portable.isEmpty() || portable.contains(QLatin1Char(':')) ||
      QDir::isAbsolutePath(portable) || clean == QStringLiteral(".") ||
      clean == QStringLiteral("..") || clean.startsWith(QStringLiteral("../")) ||
      clean.contains(QChar::Null)) return false;
  if (relative != nullptr) *relative = clean;
  return true;
}

QString workflowArtifactStatus(const QString &rootPath, const QString &relative) {
  QString portable;
  if (!workflowRelativePath(relative, &portable)) return QStringLiteral("unsafe");
  const QFileInfo root(rootPath);
  if (root.isSymLink() || root.isJunction()) return QStringLiteral("unsafe");
  if (!root.exists()) return QStringLiteral("missing");
  if (!root.isDir()) return QStringLiteral("invalid");
  const QString canonicalRoot = root.canonicalFilePath();
  QString current = rootPath;
  for (const QString &part : portable.split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
    current = QDir(current).filePath(part);
    const QFileInfo info(current);
    if (info.isSymLink() || info.isJunction()) return QStringLiteral("unsafe");
    if (!info.exists()) return QStringLiteral("missing");
    if (!info.isDir()) return QStringLiteral("invalid");
    if (!relativePathInside(canonicalRoot, info.canonicalFilePath()))
      return QStringLiteral("unsafe");
  }
  return QStringLiteral("available");
}

void workflowError(QString *errorMessage, const QString &code,
                   const QString &detail = {}) {
  assignError(errorMessage, QCoreApplication::translate("Workbench", "Invalid project file: %1")
      .arg(code + (detail.isEmpty() ? QString() : QStringLiteral(": ") + detail)));
}

bool workflowRecordsFromJson(const QJsonValue &value, QJsonArray *records,
                             QString *errorMessage) {
  QJsonArray normalized;
  if (value.isUndefined()) {
    *records = normalized;
    return true;
  }
  if (!value.isArray()) {
    workflowError(errorMessage, QStringLiteral("workflow_artifact_registry_invalid"));
    return false;
  }
  QSet<QString> seen;
  for (const QJsonValue &entry : value.toArray()) {
    const QJsonObject record = entry.toObject();
    QString relative;
    const QString kind = record.value(QStringLiteral("kind")).toString();
    if (!entry.isObject() || record.size() != 2 ||
        !record.value(QStringLiteral("kind")).isString() ||
        !record.value(QStringLiteral("path")).isString() || !workflowKindSupported(kind) ||
        !workflowRelativePath(record.value(QStringLiteral("path")).toString(), &relative)) {
      workflowError(errorMessage, QStringLiteral("workflow_artifact_registry_invalid"));
      return false;
    }
    const QString key = kind + QLatin1Char('|') +
        (pathCaseSensitivity() == Qt::CaseInsensitive ? relative.toCaseFolded() : relative);
    if (seen.contains(key)) continue;
    seen.insert(key);
    normalized.append(QJsonObject{{QStringLiteral("kind"), kind}, {QStringLiteral("path"), relative}});
  }
  *records = normalized;
  return true;
}

bool finiteVector(const QVector3D &value) {
  return std::isfinite(value.x()) && std::isfinite(value.y()) &&
         std::isfinite(value.z());
}

bool finiteQuaternion(const QQuaternion &value) {
  return std::isfinite(value.scalar()) && std::isfinite(value.x()) &&
         std::isfinite(value.y()) && std::isfinite(value.z()) &&
         value.lengthSquared() > 1.0e-12F;
}

QQuaternion normalizedRotation(const QQuaternion &rotation) {
  if (!finiteQuaternion(rotation)) {
    return {};
  }
  QQuaternion normalized = rotation.normalized();
  if (normalized.scalar() < 0.0F) {
    normalized = QQuaternion(-normalized.scalar(), -normalized.x(),
                             -normalized.y(), -normalized.z());
  }
  return normalized;
}

QVector3D normalizedScale(const QVector3D &scale) {
  if (!finiteVector(scale) || std::abs(scale.x()) < 1.0e-4F ||
      std::abs(scale.y()) < 1.0e-4F || std::abs(scale.z()) < 1.0e-4F) {
    return QVector3D(1.0F, 1.0F, 1.0F);
  }
  return QVector3D(std::clamp(scale.x(), -1.0e4F, 1.0e4F),
                   std::clamp(scale.y(), -1.0e4F, 1.0e4F),
                   std::clamp(scale.z(), -1.0e4F, 1.0e4F));
}

QJsonObject sceneTransformJson(const QVector3D &translation,
                               const QQuaternion &rotation,
                               const QVector3D &scale) {
  const QQuaternion normalized = normalizedRotation(rotation);
  const QVector3D normalizedSceneScale = normalizedScale(scale);
  return {{QStringLiteral("translation"),
           QJsonArray{translation.x(), translation.y(), translation.z()}},
          {QStringLiteral("rotation"),
           QJsonArray{normalized.scalar(), normalized.x(), normalized.y(),
                      normalized.z()}},
          {QStringLiteral("scale"),
           QJsonArray{normalizedSceneScale.x(), normalizedSceneScale.y(),
                      normalizedSceneScale.z()}}};
}

QQuaternion sceneRotationFromJson(const QJsonValue &value) {
  if (!value.isObject()) {
    return {};
  }
  const QJsonArray rotation =
      value.toObject().value(QStringLiteral("rotation")).toArray();
  if (rotation.size() != 4) {
    return {};
  }
  return normalizedRotation(
      QQuaternion(static_cast<float>(rotation.at(0).toDouble()),
                  static_cast<float>(rotation.at(1).toDouble()),
                  static_cast<float>(rotation.at(2).toDouble()),
                  static_cast<float>(rotation.at(3).toDouble())));
}

QVector3D sceneTranslationFromJson(const QJsonValue &value) {
  if (!value.isObject()) {
    return {};
  }
  const QJsonArray translation =
      value.toObject().value(QStringLiteral("translation")).toArray();
  if (translation.size() != 3) {
    return {};
  }
  const QVector3D parsed(static_cast<float>(translation.at(0).toDouble()),
                         static_cast<float>(translation.at(1).toDouble()),
                         static_cast<float>(translation.at(2).toDouble()));
  return finiteVector(parsed) ? parsed : QVector3D();
}

QVector3D sceneScaleFromJson(const QJsonValue &value) {
  if (!value.isObject()) {
    return QVector3D(1.0F, 1.0F, 1.0F);
  }
  const QJsonArray scale =
      value.toObject().value(QStringLiteral("scale")).toArray();
  if (scale.size() != 3) {
    return QVector3D(1.0F, 1.0F, 1.0F);
  }
  return normalizedScale(
      QVector3D(static_cast<float>(scale.at(0).toDouble()),
                static_cast<float>(scale.at(1).toDouble()),
                static_cast<float>(scale.at(2).toDouble())));
}

constexpr auto kDataMigrationMarker = ".gsw-data-migration.json";

bool writeDataMigrationMarker(const QString &dataRoot,
                              const QString &projectFilePath,
                              const QString &sourceRoot,
                              QString *errorMessage) {
  const QString markerPath =
      QDir(dataRoot).filePath(QString::fromLatin1(kDataMigrationMarker));
  QSaveFile marker(markerPath);
  if (!marker.open(QIODevice::WriteOnly)) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to create data migration marker: %1")
                    .arg(marker.errorString()));
    return false;
  }

  const QJsonObject markerJson{
      {QStringLiteral("version"), 1},
      {QStringLiteral("projectFilePath"),
       normalizedAbsolutePath(projectFilePath)},
      {QStringLiteral("sourceRoot"), normalizedAbsolutePath(sourceRoot)}};
  const QByteArray serialized =
      QJsonDocument(markerJson).toJson(QJsonDocument::Compact);
  if (marker.write(serialized) != serialized.size()) {
    marker.cancelWriting();
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to write data migration marker: %1")
                    .arg(marker.errorString()));
    return false;
  }
  if (!marker.commit()) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to commit data migration marker: %1")
                    .arg(marker.errorString()));
    return false;
  }
  return true;
}

bool dataMigrationMarkerMatches(const QString &dataRoot,
                                const QString &projectFilePath,
                                const QString &sourceRoot) {
  QFile marker(
      QDir(dataRoot).filePath(QString::fromLatin1(kDataMigrationMarker)));
  if (!marker.open(QIODevice::ReadOnly)) {
    return false;
  }
  QJsonParseError parseError;
  const QJsonDocument document =
      QJsonDocument::fromJson(marker.readAll(), &parseError);
  if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
    return false;
  }
  const QJsonObject markerJson = document.object();
  return markerJson.value(QStringLiteral("version")).toInt() == 1 &&
         pathsEqual(
             markerJson.value(QStringLiteral("projectFilePath")).toString(),
             projectFilePath) &&
         pathsEqual(markerJson.value(QStringLiteral("sourceRoot")).toString(),
                    sourceRoot);
}

bool copyDirectoryTree(const QString &sourceRoot, const QString &targetRoot,
                       const QStringList &excludedPaths,
                       QString *errorMessage) {
  if (!QDir().mkpath(targetRoot)) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to create project data directory: %1")
                    .arg(targetRoot));
    return false;
  }

  QDirIterator iterator(sourceRoot,
                        QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden |
                            QDir::System,
                        QDirIterator::Subdirectories);
  while (iterator.hasNext()) {
    const QString sourcePath = iterator.next();
    bool excluded = false;
    for (const QString &excludedPath : excludedPaths) {
      if (!excludedPath.isEmpty() && pathsEqual(sourcePath, excludedPath)) {
        excluded = true;
        break;
      }
    }
    if (excluded) {
      continue;
    }

    const QFileInfo sourceInfo = iterator.fileInfo();
    if (sourceInfo.isSymLink() || sourceInfo.isJunction()) {
      assignError(
          errorMessage,
          QCoreApplication::translate("Workbench", "Project data contains an unsupported symbolic link: %1")
              .arg(sourcePath));
      return false;
    }
    const QString relativePath = QDir(sourceRoot).relativeFilePath(sourcePath);
    const QString targetPath = QDir(targetRoot).filePath(relativePath);
    if (sourceInfo.isDir()) {
      if (!QDir().mkpath(targetPath)) {
        assignError(errorMessage,
                    QCoreApplication::translate("Workbench", "Unable to create project data directory: %1")
                        .arg(targetPath));
        return false;
      }
      continue;
    }
    if (!QDir().mkpath(QFileInfo(targetPath).absolutePath()) ||
        !QFile::copy(sourcePath, targetPath)) {
      assignError(
          errorMessage,
          QCoreApplication::translate("Workbench", "Unable to copy project data: %1").arg(sourcePath));
      return false;
    }
  }
  return true;
}

qint64 countImageFiles(const QString &rootPath) {
  static const QSet<QString> extensions = {
      QStringLiteral("jpg"),  QStringLiteral("jpeg"), QStringLiteral("png"),
      QStringLiteral("tif"),  QStringLiteral("tiff"), QStringLiteral("bmp"),
      QStringLiteral("webp"), QStringLiteral("exr")};

  qint64 count = 0;
  const QFileInfoList files =
      QDir(rootPath).entryInfoList(QDir::Files | QDir::NoSymLinks);
  for (const QFileInfo &info : files) {
    if (extensions.contains(info.suffix().toLower())) {
      ++count;
    }
  }
  return count;
}

QStringList reconstructionArtifactPaths(const QString &datasetPath) {
  if (datasetPath.isEmpty() || !QFileInfo(datasetPath).isDir()) {
    return {};
  }
  const QDir dataset(datasetPath);
  QStringList artifacts;
  const auto appendExisting = [&artifacts](const QString &path) {
    const QString cleanPath = QDir::cleanPath(path);
    if (QFileInfo::exists(cleanPath) && !artifacts.contains(cleanPath)) {
      artifacts.append(cleanPath);
    }
  };
  for (const QString &name :
       {QStringLiteral("distorted"), QStringLiteral("sparse"),
        QStringLiteral("stereo"), QStringLiteral("database.db"),
        QStringLiteral(".alignment_cache"),
        QStringLiteral(".colmap-undistorted"),
        QStringLiteral(".gsw/previews/colmap")}) {
    appendExisting(dataset.filePath(name));
  }
  const QFileInfoList transientArtifacts = dataset.entryInfoList(
      {QStringLiteral(".colmap-undistorted-*"),
       QStringLiteral(".colmap-backup-*")},
      QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden |
          QDir::System,
      QDir::Name);
  for (const QFileInfo &artifact : transientArtifacts) {
    appendExisting(artifact.absoluteFilePath());
  }
  return artifacts;
}
} // namespace

bool PlyMetadata::looksLikeGaussianSplat() const {
  const QSet<QString> propertySet(properties.cbegin(), properties.cend());
  return propertySet.contains(QStringLiteral("opacity")) &&
         propertySet.contains(QStringLiteral("scale_0")) &&
         propertySet.contains(QStringLiteral("rot_0"));
}

WorkspaceDocument::WorkspaceDocument(QObject *parent) : QObject(parent) {}

bool WorkspaceDocument::hasProject() const { return !mRootPath.isEmpty(); }
bool WorkspaceDocument::isUntitled() const {
  return hasProject() && mProjectFilePath.isEmpty();
}
bool WorkspaceDocument::isModified() const { return mModified; }
QString WorkspaceDocument::projectName() const { return mProjectName; }
QString WorkspaceDocument::rootPath() const { return mRootPath; }
QString WorkspaceDocument::projectFilePath() const { return mProjectFilePath; }
QString WorkspaceDocument::datasetPath() const { return mDatasetPath; }
QString WorkspaceDocument::cameraDatasetPath() const { return mCameraDatasetInfo.value(QStringLiteral("metadataPath")).toString(); }
QString WorkspaceDocument::cameraDatasetIdentity() const { return mCameraDatasetInfo.value(QStringLiteral("dataIdentity")).toString(); }
QString WorkspaceDocument::cameraPosePolicy() const { return mCameraDatasetInfo.value(QStringLiteral("posePolicy")).toString(QStringLiteral("solve")); }
QJsonObject WorkspaceDocument::cameraDatasetInfo() const { return mCameraDatasetInfo; }
QJsonObject WorkspaceDocument::viewportGridSettings() const { return mViewportGridSettings; }

bool WorkspaceDocument::setViewportGridSettings(const QJsonObject &settings,
                                                QString *errorMessage) {
  if (!hasProject()) {
    assignError(errorMessage, QCoreApplication::translate("Workbench", "No project is open."));
    return false;
  }
  if (!ViewportGridSettings::fromJson(settings).has_value()) {
    assignError(errorMessage, QCoreApplication::translate("Workbench", "视口网格设置无效。"));
    return false;
  }
  if (mHasViewportGridSettings && mViewportGridSettings == settings) return true;
  mViewportGridSettings = settings;
  mHasViewportGridSettings = true;
  setModified(true);
  // Deliberately not changed(): presentation edits must not reload models,
  // workers, cameras, coordinate contracts or the scene collection.
  emit viewportGridSettingsChanged();
  return true;
}

QJsonArray WorkspaceDocument::workflowArtifacts() const {
  QJsonArray result;
  for (const QJsonValue &value : mWorkflowArtifacts) {
    QJsonObject record = value.toObject();
    const QString status = workflowArtifactStatus(mRootPath, record.value(QStringLiteral("path")).toString());
    record.insert(QStringLiteral("available"), status == QStringLiteral("available"));
    record.insert(QStringLiteral("status"), status);
    result.append(record);
  }
  return result;
}

bool WorkspaceDocument::addWorkflowArtifact(const QString &kind, const QString &path,
                                            QString *errorMessage) {
  if (!hasProject() || !workflowKindSupported(kind)) {
    workflowError(errorMessage, QStringLiteral("workflow_artifact_kind_invalid"), kind);
    return false;
  }
  const QString candidate = QDir::isAbsolutePath(path) ? normalizedAbsolutePath(path)
      : normalizedAbsolutePath(QDir(mRootPath).filePath(path));
  QString relative;
  if (!relativePathInside(mRootPath, candidate, &relative) ||
      !workflowRelativePath(relative, &relative) ||
      workflowArtifactStatus(mRootPath, relative) != QStringLiteral("available")) {
    workflowError(errorMessage, QStringLiteral("workflow_artifact_path_invalid"), path);
    return false;
  }
  for (const QJsonValue &value : mWorkflowArtifacts) {
    const auto record = value.toObject();
    if (record.value(QStringLiteral("kind")).toString() == kind &&
        record.value(QStringLiteral("path")).toString().compare(relative, pathCaseSensitivity()) == 0)
      return true;
  }
  mWorkflowArtifacts.append(QJsonObject{{QStringLiteral("kind"), kind}, {QStringLiteral("path"), relative}});
  setModified(true);
  emit changed();
  return true;
}
QString WorkspaceDocument::scenePath() const { return mScenePath; }
QVector3D WorkspaceDocument::sceneTranslation() const {
  return mSceneTranslation;
}
QQuaternion WorkspaceDocument::sceneRotation() const { return mSceneRotation; }
QVector3D WorkspaceDocument::sceneScale() const { return mSceneScale; }
qint64 WorkspaceDocument::imageCount() const { return mImageCount; }
PlyMetadata WorkspaceDocument::sceneMetadata() const { return mSceneMetadata; }
bool WorkspaceDocument::hasPendingDataMigration() const {
  return !mPendingDataRoot.isEmpty();
}

bool WorkspaceDocument::isDatasetManaged() const {
  if (!hasProject() || mDatasetPath.isEmpty()) {
    return false;
  }
  const QString managedDatasetsRoot =
      QDir(mRootPath).filePath(QStringLiteral("datasets"));
  QString relative;
  return relativePathInside(managedDatasetsRoot, mDatasetPath, &relative) &&
         relative != QStringLiteral(".");
}

bool WorkspaceDocument::hasManagedReconstructionData() const {
  return isDatasetManaged() &&
         !reconstructionArtifactPaths(mDatasetPath).isEmpty();
}

bool WorkspaceDocument::create(const QString &rootPath, QString *errorMessage) {
  const QFileInfo rootInfo(rootPath);
  if (!rootInfo.exists() || !rootInfo.isDir()) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Project directory does not exist: %1").arg(rootPath));
    return false;
  }

  mRootPath = normalizedAbsolutePath(rootPath);
  mProjectName = QDir(mRootPath).dirName();
  if (mProjectName.isEmpty()) {
    mProjectName = QStringLiteral("Gaussian Scene Project");
  }
  mProjectFilePath.clear();
  mPackageSession.reset(); mPackageLease.reset(); mPackageRevision.clear();
  mDatasetPath.clear();
  mCameraDatasetInfo = {};
  mViewportGridSettings = {};
  mHasViewportGridSettings = false;
  mWorkflowArtifacts = {};
  mScenePath.clear();
  mSceneObjects.clear();
  mActiveSceneId.clear();
  setProperty(glbImport::Layers, {});
  mSceneTranslation = {};
  mSceneRotation = {};
  mSceneScale = QVector3D(1.0F, 1.0F, 1.0F);
  mPendingDataRoot.clear();
  mImageCount = 0;
  mSceneMetadata = {};
  setModified(true);
  emit viewportGridSettingsChanged();
  emit changed();
  return true;
}

bool WorkspaceDocument::createUntitled(const QString &workingRoot,
                                       const QString &displayName,
                                       QString *errorMessage) {
  const QFileInfo rootInfo(workingRoot);
  if (!rootInfo.exists() || !rootInfo.isDir()) {
    assignError(
        errorMessage,
        QCoreApplication::translate("Workbench", "Temporary project directory does not exist: %1").arg(workingRoot));
    return false;
  }

  mRootPath = normalizedAbsolutePath(workingRoot);
  mProjectName = displayName.trimmed().isEmpty() ? QCoreApplication::translate("Workbench", "Untitled Project")
                                                 : displayName.trimmed();
  mProjectFilePath.clear();
  mPackageSession.reset(); mPackageLease.reset(); mPackageRevision.clear();
  mDatasetPath.clear();
  mCameraDatasetInfo = {};
  mViewportGridSettings = {};
  mHasViewportGridSettings = false;
  mWorkflowArtifacts = {};
  mScenePath.clear();
  mSceneObjects.clear();
  mActiveSceneId.clear();
  setProperty(glbImport::Layers, {});
  mSceneTranslation = {};
  mSceneRotation = {};
  mSceneScale = QVector3D(1.0F, 1.0F, 1.0F);
  mPendingDataRoot.clear();
  mImageCount = 0;
  mSceneMetadata = {};
  setModified(false);
  emit viewportGridSettingsChanged();
  emit changed();
  return true;
}

bool WorkspaceDocument::load(const QString &filePath, QString *errorMessage) {
  if (portable::isFile(filePath) && !portable::legacyJson(filePath)) {
    const auto base=defaultUntitledWorkspaceBase(errorMessage); if(base.isEmpty())return false;
    RecoveryStore store(base); const auto session=store.beginWorkspace(projectStem(filePath),errorMessage);
    if(!session)return false;
    auto lease=store.lockPackageSession(*session,errorMessage);if(!lease){(void)store.discardWorkspace(*session);return false;}
    QJsonObject state;
    if(!portable::open(filePath,session->rootPath,&state,errorMessage,mPackageProgress) ||
       !applyManifest(state,portable::workingManifest(session->rootPath),session,filePath,false,errorMessage)){
      lease.reset();(void)store.discardWorkspace(*session);return false;
    }
    mPackageLease=std::move(lease);
    return true;
  }
  QFile file(filePath);
  if (!file.open(QIODevice::ReadOnly)) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to open project: %1").arg(file.errorString()));
    return false;
  }

  QJsonParseError parseError;
  const QJsonDocument document =
      QJsonDocument::fromJson(file.readAll(), &parseError);
  if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Invalid project file: %1").arg(parseError.errorString()));
    return false;
  }

  return applyManifest(document.object(),filePath,{},filePath,false,errorMessage);
}

QString WorkspaceDocument::workingManifestPath() const {
  return mPackageSession ? portable::workingManifest(mRootPath) : mProjectFilePath;
}
bool WorkspaceDocument::keepsLegacyGswOnSave() const {
  return !mPackageSession && portable::isFile(mProjectFilePath) && portable::legacyJson(mProjectFilePath);
}

bool WorkspaceDocument::restorePackageSession(const RecoveryWorkspace &session,QString *error) {
  auto lease=mPackageLease;
  if(!ownsPackageSession(session)){
    const auto base=defaultUntitledWorkspaceBase(error);if(base.isEmpty())return false;
    lease=RecoveryStore(base).lockPackageSession(session,error);if(!lease)return false;
  }
  const auto path=portable::workingManifest(session.rootPath); QFile f(path);
  if(!portable::isFile(session.projectFilePath)||!f.open(QIODevice::ReadOnly)||f.size()>16*1024*1024){
    assignError(error,QCoreApplication::translate("Workbench","无法打开工程恢复工作区：%1").arg(path));return false;
  }
  if(!applyManifest(QJsonDocument::fromJson(f.readAll()).object(),path,session,session.projectFilePath,true,error))return false;
  mPackageLease=std::move(lease);return true;
}
bool WorkspaceDocument::reloadWorkingState(QString *error) {
  if(!mPackageSession)return load(mProjectFilePath,error);
  auto s=*mPackageSession;s.projectFilePath=mProjectFilePath;return restorePackageSession(s,error);
}
bool WorkspaceDocument::restorePackageSnapshot(const QByteArray &snapshot,QString *error) {
  auto state=QJsonDocument::fromJson(snapshot).object();
  if(!mPackageSession||state.value("rootPath").toString().isEmpty()||
      !pathsEqual(state.value("rootPath").toString(),mRootPath)||state.contains("pendingDataRoot")){
    assignError(error,QCoreApplication::translate("Workbench","工程恢复工作区不匹配。"));return false;
  }
  // A saved layer needs its working PLY, not the external GLB in its provenance.
  // Check before applyManifest replaces the current scene and its edit state.
  QSet<QString> checked;
  const auto available = [this, error, &checked](const QString &stored) {
    if (!stored.endsWith(QStringLiteral(".ply"), Qt::CaseInsensitive)) return true;
    const QFileInfo file(resolvePortablePath(stored));
    if (checked.contains(file.filePath())) return true;
    const auto path = QDir::toNativeSeparators(file.filePath());
    if (!file.isFile() || !file.isReadable()) {
      assignError(error, QCoreApplication::translate("Workbench", "文件不存在或无法读取：%1").arg(path));
      return false;
    }
    QString reason;
    if (!readPlyMetadata(file.filePath(), &reason, PlyCheck::WorkingCopy).valid) {
      assignError(error, path + QLatin1Char('\n') + reason);
      return false;
    }
    checked.insert(file.filePath());
    return true;
  };
  const auto layers = state.value("sceneCollection").toObject().value("objects").toArray();
  if (layers.isEmpty() && !available(state.value("scenePath").toString())) return false;
  for (const auto &layer : layers) {
    if (!available(layer.toObject().value("path").toString())) return false;
  }
  // A well-formed, same-length replacement can still belong to another revision.
  if (!snapshotPly::verify(state, mRootPath, error)) return false;
  state.remove(snapshotPly::key);
  state["packageRevision"]=mPackageRevision;state["packageFormat"]=portable::manifestFormat(state);state["rootPath"]=".";
  // Live change signals refresh the viewport and create new history entries.
  // Verify and commit the normalized working manifest before publishing either.
  WorkspaceDocument staged;
  staged.mPackageLease = mPackageLease;
  if (!staged.applyManifest(state, workingManifestPath(), mPackageSession, mProjectFilePath, true, error) ||
      !staged.saveManifest({}, error)) return false;

  // Keep the current session, revision, paths and progress callback. Adopt the
  // exact state just written without a second, fallible read of the assets.
  mProjectName = std::move(staged.mProjectName);
  mDatasetPath = std::move(staged.mDatasetPath);
  mCameraDatasetInfo = std::move(staged.mCameraDatasetInfo);
  mImageCount = staged.mImageCount;
  mViewportGridSettings = std::move(staged.mViewportGridSettings);
  mHasViewportGridSettings = staged.mHasViewportGridSettings;
  mWorkflowArtifacts = std::move(staged.mWorkflowArtifacts);
  mPendingDataRoot = std::move(staged.mPendingDataRoot);
  mSceneObjects = std::move(staged.mSceneObjects);
  mActiveSceneId = std::move(staged.mActiveSceneId);
  mScenePath = std::move(staged.mScenePath);
  mSceneMetadata = std::move(staged.mSceneMetadata);
  mSceneTranslation = staged.mSceneTranslation;
  mSceneRotation = staged.mSceneRotation;
  mSceneScale = staged.mSceneScale;
  setProperty(glbImport::Layers, staged.property(glbImport::Layers));
  setModified(true);
  emit viewportGridSettingsChanged();
  emit changed();
  return true;
}
bool WorkspaceDocument::applyManifest(const QJsonObject &root,const QString &filePath,
    const std::optional<RecoveryWorkspace> &session,const QString &publicPath,bool recovered,QString *errorMessage) {
  const int schemaVersion = root.value(QStringLiteral("schemaVersion")).toInt();
  if (schemaVersion != 1) {
    assignError(
        errorMessage,
        QCoreApplication::translate("Workbench", "Unsupported project schema version: %1").arg(schemaVersion));
    return false;
  }

  // Keep a malformed present optional field distinct from a missing legacy
  // field, and validate before replacing any part of the current project.
  const QJsonValue loadedGridValue = root.value(QStringLiteral("viewportGrid"));
  if (!ViewportGridSettings::fromJson(loadedGridValue).has_value()) {
    assignError(errorMessage, QCoreApplication::translate("Workbench", "视口网格设置无效。"));
    return false;
  }
  const bool hasLoadedGridSettings = !loadedGridValue.isUndefined();
  const QJsonObject loadedGridSettings = hasLoadedGridSettings ? loadedGridValue.toObject() : QJsonObject{};

  const QString loadedProjectFilePath = normalizedAbsolutePath(filePath);
  const QString storedRoot = root.value(QStringLiteral("rootPath")).toString();
  const QString projectDirectory = QFileInfo(loadedProjectFilePath).absolutePath();
  QString loadedRootPath;
  if (storedRoot.isEmpty()) {
    loadedRootPath = projectDirectory;
  } else if (QDir::isAbsolutePath(storedRoot)) {
    loadedRootPath = normalizedAbsolutePath(storedRoot);
  } else {
    loadedRootPath =
        QDir::cleanPath(QDir(projectDirectory).absoluteFilePath(storedRoot));
  }
  const auto collection = root.value(QStringLiteral("sceneCollection")).toObject();
  QHash<QString, QBitArray> savedMasks;
  if (!verifyCollectionPointEdits(collection, loadedRootPath, &savedMasks, errorMessage)) return false;
  QJsonArray loadedWorkflowArtifacts;
  if (!workflowRecordsFromJson(root.value(QStringLiteral("workflowArtifacts")),
                               &loadedWorkflowArtifacts, errorMessage)) return false;
  if(session && (!pathsEqual(loadedRootPath,session->rootPath)||storedRoot!="."||root.contains("pendingDataRoot")||
                 !portable::supportsFormat(root.value("packageFormat").toString())||QUuid(root.value("packageRevision").toString()).isNull())){
    assignError(errorMessage,QCoreApplication::translate("Workbench","工程恢复工作区不匹配。"));return false;
  }
  for (const auto &row : collection.value("objects").toArray()) {
    const auto item = row.toObject();
    const auto station = item.value("e57Station").toObject();
    if (station.value("schema") != "gsw.e57_station/1") continue;
    const auto path = item.value("path").toString();
    const auto source = QDir::isAbsolutePath(path) ? path : QDir(loadedRootPath).filePath(path);
    if (!verifyStationFile(source, station, errorMessage)) return false;
  }
  mProjectFilePath = normalizedAbsolutePath(publicPath);
  mPackageSession=session;
  if(!session)mPackageLease.reset();
  if(mPackageSession)mPackageSession->projectFilePath=mProjectFilePath;
  mPackageRevision=mPackageSession?root.value("packageRevision").toString():QString();
  mRootPath = loadedRootPath;
  mWorkflowArtifacts = loadedWorkflowArtifacts;
  mViewportGridSettings = loadedGridSettings;
  mHasViewportGridSettings = hasLoadedGridSettings;
  mProjectName = root.value(QStringLiteral("projectName"))
                     .toString(QDir(mRootPath).dirName());
  mDatasetPath =
      resolvePortablePath(root.value(QStringLiteral("datasetPath")).toString());
  mCameraDatasetInfo = root.value(QStringLiteral("cameraDataset")).toObject();
  if (!mCameraDatasetInfo.isEmpty())
    mCameraDatasetInfo.insert(QStringLiteral("metadataPath"), resolvePortablePath(mCameraDatasetInfo.value(QStringLiteral("metadataPath")).toString()));
  mCameraDatasetInfo = cameraInfoForDataset(mDatasetPath, mCameraDatasetInfo);
  mScenePath =
      resolvePortablePath(root.value(QStringLiteral("scenePath")).toString());
  mSceneTranslation = sceneTranslationFromJson(
      root.value(QStringLiteral("sceneTransform")));
  mSceneRotation =
      sceneRotationFromJson(root.value(QStringLiteral("sceneTransform")));
  mSceneScale =
      sceneScaleFromJson(root.value(QStringLiteral("sceneTransform")));
  const QString storedPendingDataRoot =
      root.value(QStringLiteral("pendingDataRoot")).toString();
  mPendingDataRoot =
      storedPendingDataRoot.isEmpty() ? QString()
      : QDir::isAbsolutePath(storedPendingDataRoot)
          ? normalizedAbsolutePath(storedPendingDataRoot)
          : normalizedAbsolutePath(
                QDir(projectDirectory).filePath(storedPendingDataRoot));
  mImageCount = countDatasetImages(mDatasetPath);
  mSceneMetadata = inspectPly(mScenePath);
  applySceneCollection(collection, savedMasks);
  setModified(recovered);
  emit viewportGridSettingsChanged();
  emit changed();
  return true;
}

bool WorkspaceDocument::savePackage(const QString &target,QString *error) {
  if(error)error->clear();
  if(portable::legacyJson(target)){
    assignError(error,QCoreApplication::translate("Workbench","旧工程清单不会被替换，请选择新的 .gsw 文件名。"));return false;
  }
  const bool same=mPackageSession && pathsEqual(target,mProjectFilePath);
  // Data newly linked since opening is adopted into a fresh owned working
  // tree. Ordinary repeated Save streams straight from the current tree.
  bool stage=!same || (!mDatasetPath.isEmpty()&&!relativePathInside(mRootPath,mDatasetPath)) ||
             (!mScenePath.isEmpty()&&!relativePathInside(mRootPath,mScenePath));
  for(const auto &o:sceneObjects())stage|=!relativePathInside(mRootPath,o.path);
  const auto base=defaultUntitledWorkspaceBase(error);if(base.isEmpty())return false;
  RecoveryStore store(base); auto session=stage?store.beginWorkspace(projectStem(target),error):mPackageSession;
  if(!session)return false;
  auto lease=stage?store.lockPackageSession(*session,error):mPackageLease;
  if(!lease){if(stage)(void)store.discardWorkspace(*session);return false;}
  auto state=QJsonDocument::fromJson(recoveryManifestJson()).object();
  if(!same)state["projectName"]=projectStem(target);
  QJsonObject published;
  if(!portable::save(target,mRootPath,workingManifestPath(),state,same?mPackageRevision:QString(),
          stage?session->rootPath:QString(),&published,error,mPackageProgress)){
    if(stage){lease.reset();(void)store.discardWorkspace(*session);}
    return false;
  }
  if(!applyManifest(published,portable::workingManifest(session->rootPath),session,target,false,error))return false;
  mPackageLease=std::move(lease);return true;
}

bool WorkspaceDocument::save(const QString &filePath, QString *errorMessage) {
  if (!hasProject()) {
    assignError(errorMessage, QCoreApplication::translate("Workbench", "No project is open."));
    return false;
  }

  if(filePath.isEmpty() && keepsLegacyGswOnSave())return saveManifest({},errorMessage);
  const QString targetPath =
      filePath.isEmpty() ? mProjectFilePath : normalizedAbsolutePath(filePath);
  if (!verifyStationFiles(mSceneObjects, errorMessage)) return false;
  if(portable::isFile(targetPath))return savePackage(targetPath,errorMessage);
  if (hasSavedPointEdits()) {
    assignError(errorMessage, QCoreApplication::translate(
        "Workbench", "保存删点结果需要新的单文件工程，请使用工程另存为。"));
    return false;
  }
  if (targetPath.isEmpty()) {
    assignError(errorMessage, QCoreApplication::translate("Workbench", "A project file path is required."));
    return false;
  }

  const QFileInfo targetInfo(targetPath);
  if (!QFileInfo(targetInfo.absolutePath()).isDir()) {
    assignError(errorMessage, QCoreApplication::translate("Workbench", "Project save directory does not exist: %1")
                                  .arg(targetInfo.absolutePath()));
    return false;
  }

  const bool saveAs =
      !filePath.isEmpty() &&
      (mProjectFilePath.isEmpty() || !pathsEqual(targetPath, mProjectFilePath));
  const QString oldRootPath = mRootPath;
  QString savedRootPath = mRootPath;
  QString savedDatasetPath = mDatasetPath;
  QString savedScenePath = mScenePath;
  QString savedProjectName = mProjectName;
  bool createdDataRoot = false;

  if (saveAs) {
    const QString targetDataRoot = projectDataRootForFile(targetPath);
    if (!pathsEqual(oldRootPath, targetDataRoot)) {
      if (relativePathInside(oldRootPath, targetDataRoot)) {
        assignError(errorMessage, QCoreApplication::translate("Workbench", "Choose a project file outside the "
                                     "current working data directory."));
        return false;
      }
      if (QFileInfo::exists(targetDataRoot)) {
        assignError(errorMessage,
                    QCoreApplication::translate("Workbench", "Project data directory already exists: %1")
                        .arg(targetDataRoot));
        return false;
      }

      const QString stagingRoot =
          QDir(targetInfo.absolutePath())
              .filePath(
                  QStringLiteral(".%1.gsw-stage-%2")
                      .arg(QFileInfo(targetDataRoot).fileName(),
                           QUuid::createUuid().toString(QUuid::WithoutBraces)));
      const QStringList exclusions = {mProjectFilePath, targetPath};
      if (!copyDirectoryTree(oldRootPath, stagingRoot, exclusions,
                             errorMessage)) {
        QDir(stagingRoot).removeRecursively();
        return false;
      }
      if (!QDir().rename(stagingRoot, targetDataRoot)) {
        QDir(stagingRoot).removeRecursively();
        assignError(errorMessage,
                    QCoreApplication::translate("Workbench", "Unable to finalize project data directory: %1")
                        .arg(targetDataRoot));
        return false;
      }
      createdDataRoot = true;
      savedRootPath = normalizedAbsolutePath(targetDataRoot);
      savedDatasetPath =
          remapManagedPath(mDatasetPath, oldRootPath, savedRootPath);
      savedScenePath = remapManagedPath(mScenePath, oldRootPath, savedRootPath);
    }
    savedProjectName = projectStem(targetPath);
  }

  QJsonObject root;
  root.insert(QStringLiteral("schemaVersion"), 1);
  root.insert(QStringLiteral("application"),
              QStringLiteral("Gaussian Scene Workbench"));
  root.insert(QStringLiteral("projectName"), savedProjectName);
  const QString projectDirectory = QFileInfo(targetPath).absolutePath();
  QString relativeRoot;
  const QString storedRoot =
      relativePathInside(projectDirectory, savedRootPath, &relativeRoot)
          ? relativeRoot
          : savedRootPath;
  root.insert(QStringLiteral("rootPath"), storedRoot);
  root.insert(QStringLiteral("datasetPath"),
              portablePathForRoot(savedDatasetPath, savedRootPath));
  if (!mCameraDatasetInfo.isEmpty()) root.insert(QStringLiteral("cameraDataset"),
      cameraInfoWithPortablePath(mCameraDatasetInfo, oldRootPath, savedRootPath, true));
  root.insert(QStringLiteral("scenePath"),
              portablePathForRoot(savedScenePath, savedRootPath));
  root.insert(QStringLiteral("sceneTransform"),
              sceneTransformJson(mSceneTranslation, mSceneRotation,
                                 mSceneScale));
  root.insert(QStringLiteral("sceneCollection"), sceneCollectionJson(savedRootPath));
  if (mHasViewportGridSettings) root.insert(QStringLiteral("viewportGrid"), mViewportGridSettings);
  root.insert(QStringLiteral("workflowArtifacts"), mWorkflowArtifacts);
  root.insert(QStringLiteral("updatedUtc"),
              QDateTime::currentDateTimeUtc().toString(Qt::ISODate));

  QSaveFile output(targetPath);
  if (!output.open(QIODevice::WriteOnly)) {
    if (createdDataRoot) {
      QDir(savedRootPath).removeRecursively();
    }
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to save project: %1").arg(output.errorString()));
    return false;
  }
  const QByteArray serialized =
      QJsonDocument(root).toJson(QJsonDocument::Indented);
  if (output.write(serialized) != serialized.size()) {
    output.cancelWriting();
    if (createdDataRoot) {
      QDir(savedRootPath).removeRecursively();
    }
    assignError(
        errorMessage,
        QCoreApplication::translate("Workbench", "Unable to write project file: %1").arg(output.errorString()));
    return false;
  }
  if (!output.commit()) {
    if (createdDataRoot) {
      QDir(savedRootPath).removeRecursively();
    }
    assignError(
        errorMessage,
        QCoreApplication::translate("Workbench", "Unable to commit project file: %1").arg(output.errorString()));
    return false;
  }

  mProjectName = savedProjectName;
  mRootPath = savedRootPath;
  mProjectFilePath = targetPath;
  mPackageSession.reset();mPackageLease.reset();mPackageRevision.clear();
  mDatasetPath = savedDatasetPath;
  mCameraDatasetInfo = cameraInfoWithPortablePath(mCameraDatasetInfo, oldRootPath, savedRootPath, false);
  mScenePath = savedScenePath;
  restoreSceneCollection(root.value(QStringLiteral("sceneCollection")).toObject());
  mPendingDataRoot.clear();
  setModified(false);
  emit changed();
  return true;
}

bool WorkspaceDocument::saveManifest(const QString &filePath,
                                     QString *errorMessage) {
  if (!hasProject()) {
    assignError(errorMessage, QCoreApplication::translate("Workbench", "No project is open."));
    return false;
  }

  const QString targetPath =
      filePath.isEmpty() ? mProjectFilePath : normalizedAbsolutePath(filePath);
  if (!verifyStationFiles(mSceneObjects, errorMessage)) return false;
  if(portable::isFile(targetPath) &&
     (mPackageSession || (QFileInfo::exists(targetPath) && !portable::legacyJson(targetPath)))){
    if(!mPackageSession||!pathsEqual(targetPath,mProjectFilePath)){
      assignError(errorMessage,QCoreApplication::translate("Workbench","任务结束后才能保存完整的单文件工程。"));return false;
    }
    auto state=QJsonDocument::fromJson(recoveryManifestJson()).object();
    state["rootPath"]=".";state["packageRevision"]=mPackageRevision;state["packageFormat"]=portable::manifestFormat(state);
    if(!portable::writeWorking(mRootPath,state,errorMessage))return false;
    setModified(true);return true; // a local autosave is not a published project
  }
  if (hasSavedPointEdits()) {
    assignError(errorMessage, QCoreApplication::translate(
        "Workbench", "保存删点结果需要新的单文件工程，请使用工程另存为。"));
    return false;
  }
  if (targetPath.isEmpty()) {
    assignError(errorMessage, QCoreApplication::translate("Workbench", "A project file path is required."));
    return false;
  }

  const QFileInfo targetInfo(targetPath);
  if (!QFileInfo(targetInfo.absolutePath()).isDir()) {
    assignError(errorMessage, QCoreApplication::translate("Workbench", "Project save directory does not exist: %1")
                                  .arg(targetInfo.absolutePath()));
    return false;
  }

  const bool saveAs =
      !filePath.isEmpty() &&
      (mProjectFilePath.isEmpty() || !pathsEqual(targetPath, mProjectFilePath));
  QString pendingDataRoot = mPendingDataRoot;
  if (saveAs) {
    pendingDataRoot = projectDataRootForFile(targetPath);
    if (!pathsEqual(mRootPath, pendingDataRoot)) {
      if (relativePathInside(mRootPath, pendingDataRoot)) {
        assignError(errorMessage, QCoreApplication::translate("Workbench", "Choose a project file outside the "
                                     "current working data directory."));
        return false;
      }
      if (QFileInfo::exists(pendingDataRoot)) {
        assignError(errorMessage,
                    QCoreApplication::translate("Workbench", "Project data directory already exists: %1")
                        .arg(pendingDataRoot));
        return false;
      }
    } else {
      pendingDataRoot.clear();
    }
  }

  const QString savedProjectName =
      saveAs ? projectStem(targetPath) : mProjectName;
  const QString projectDirectory = targetInfo.absolutePath();
  QJsonObject root;
  root.insert(QStringLiteral("schemaVersion"), 1);
  root.insert(QStringLiteral("application"),
              QStringLiteral("Gaussian Scene Workbench"));
  root.insert(QStringLiteral("projectName"), savedProjectName);
  QString relativeRoot;
  root.insert(QStringLiteral("rootPath"),
              relativePathInside(projectDirectory, mRootPath, &relativeRoot)
                  ? relativeRoot
                  : mRootPath);
  root.insert(QStringLiteral("datasetPath"),
              portablePathForRoot(mDatasetPath, mRootPath));
  if (!mCameraDatasetInfo.isEmpty()) root.insert(QStringLiteral("cameraDataset"),
      cameraInfoWithPortablePath(mCameraDatasetInfo, mRootPath, mRootPath, true));
  root.insert(QStringLiteral("scenePath"),
              portablePathForRoot(mScenePath, mRootPath));
  root.insert(QStringLiteral("sceneTransform"),
              sceneTransformJson(mSceneTranslation, mSceneRotation,
                                 mSceneScale));
  root.insert(QStringLiteral("sceneCollection"), sceneCollectionJson(mRootPath));
  if (mHasViewportGridSettings) root.insert(QStringLiteral("viewportGrid"), mViewportGridSettings);
  if (!pendingDataRoot.isEmpty()) {
    QString relativePendingRoot;
    root.insert(QStringLiteral("pendingDataRoot"),
                relativePathInside(projectDirectory, pendingDataRoot,
                                   &relativePendingRoot)
                    ? relativePendingRoot
                    : pendingDataRoot);
  }
  root.insert(QStringLiteral("workflowArtifacts"), mWorkflowArtifacts);
  root.insert(QStringLiteral("updatedUtc"),
              QDateTime::currentDateTimeUtc().toString(Qt::ISODate));

  QSaveFile output(targetPath);
  if (!output.open(QIODevice::WriteOnly)) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to save project: %1").arg(output.errorString()));
    return false;
  }
  const QByteArray serialized =
      QJsonDocument(root).toJson(QJsonDocument::Indented);
  if (output.write(serialized) != serialized.size()) {
    output.cancelWriting();
    assignError(
        errorMessage,
        QCoreApplication::translate("Workbench", "Unable to write project file: %1").arg(output.errorString()));
    return false;
  }
  if (!output.commit()) {
    assignError(
        errorMessage,
        QCoreApplication::translate("Workbench", "Unable to commit project file: %1").arg(output.errorString()));
    return false;
  }

  mProjectName = savedProjectName;
  mProjectFilePath = targetPath;
  mPendingDataRoot = pendingDataRoot;
  setModified(false);
  emit changed();
  return true;
}

QByteArray WorkspaceDocument::recoveryManifestJson() const {
  if (!hasProject()) {
    return {};
  }
  QJsonObject root;
  if(mPackageSession)root["packageRevision"]=mPackageRevision;
  root.insert(QStringLiteral("schemaVersion"), 1);
  root.insert(QStringLiteral("application"),
              QStringLiteral("Gaussian Scene Workbench"));
  root.insert(QStringLiteral("projectName"), mProjectName);
  root.insert(QStringLiteral("rootPath"), mRootPath);
  root.insert(QStringLiteral("datasetPath"),
              portablePathForRoot(mDatasetPath, mRootPath));
  if (!mCameraDatasetInfo.isEmpty()) root.insert(QStringLiteral("cameraDataset"),
      cameraInfoWithPortablePath(mCameraDatasetInfo, mRootPath, mRootPath, true));
  root.insert(QStringLiteral("scenePath"),
              portablePathForRoot(mScenePath, mRootPath));
  root.insert(QStringLiteral("sceneTransform"),
              sceneTransformJson(mSceneTranslation, mSceneRotation,
                                 mSceneScale));
  root.insert(QStringLiteral("sceneCollection"), sceneCollectionJson(mRootPath));
  if(mPackageSession)root["packageFormat"]=portable::manifestFormat(root);
  if (mHasViewportGridSettings) root.insert(QStringLiteral("viewportGrid"), mViewportGridSettings);
  root.insert(QStringLiteral("workflowArtifacts"), mWorkflowArtifacts);
  if (!mPendingDataRoot.isEmpty()) {
    root.insert(QStringLiteral("pendingDataRoot"), mPendingDataRoot);
  }
  root.insert(QStringLiteral("updatedUtc"),
              QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
  return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

bool WorkspaceDocument::finalizeDataMigration(QString *errorMessage) {
  if (!hasPendingDataMigration()) {
    return true;
  }
  if (mProjectFilePath.isEmpty()) {
    assignError(
        errorMessage,
        QCoreApplication::translate("Workbench", "A project file is required before migrating project data."));
    return false;
  }

  const QString oldRootPath = mRootPath;
  const QString targetDataRoot = mPendingDataRoot;
  if (relativePathInside(oldRootPath, targetDataRoot)) {
    assignError(errorMessage, QCoreApplication::translate("Workbench", "Choose a project file outside the current "
                                 "working data directory."));
    return false;
  }
  bool publishedByThisCall = false;
  if (QFileInfo::exists(targetDataRoot)) {
    if (!QFileInfo(targetDataRoot).isDir() ||
        !dataMigrationMarkerMatches(targetDataRoot, mProjectFilePath,
                                    oldRootPath)) {
      assignError(
          errorMessage,
          QCoreApplication::translate("Workbench", "Project data directory already exists and does not belong to "
             "this pending save: %1")
              .arg(targetDataRoot));
      return false;
    }
  } else {
    const QFileInfo targetInfo(targetDataRoot);
    const QString stagingRoot =
        QDir(targetInfo.absolutePath())
            .filePath(
                QStringLiteral(".%1.gsw-stage-%2")
                    .arg(targetInfo.fileName(),
                         QUuid::createUuid().toString(QUuid::WithoutBraces)));
    const QStringList exclusions = {mProjectFilePath, targetDataRoot};
    if (!copyDirectoryTree(oldRootPath, stagingRoot, exclusions,
                           errorMessage)) {
      QDir(stagingRoot).removeRecursively();
      return false;
    }
    if (!writeDataMigrationMarker(stagingRoot, mProjectFilePath, oldRootPath,
                                  errorMessage)) {
      QDir(stagingRoot).removeRecursively();
      return false;
    }
    if (!QDir().rename(stagingRoot, targetDataRoot)) {
      QDir(stagingRoot).removeRecursively();
      assignError(errorMessage,
                  QCoreApplication::translate("Workbench", "Unable to finalize project data directory: %1")
                      .arg(targetDataRoot));
      return false;
    }
    publishedByThisCall = true;
  }

  const QString oldDatasetPath = mDatasetPath;
  const auto oldCameraDatasetInfo = mCameraDatasetInfo;
  const QString oldScenePath = mScenePath;
  const auto oldCollection = sceneCollectionJson();
  const auto migratedCollection = sceneCollectionJson(targetDataRoot);
  mRootPath = normalizedAbsolutePath(targetDataRoot);
  mDatasetPath = remapManagedPath(oldDatasetPath, oldRootPath, mRootPath);
  mCameraDatasetInfo = cameraInfoWithPortablePath(oldCameraDatasetInfo, oldRootPath, mRootPath, false);
  mScenePath = remapManagedPath(oldScenePath, oldRootPath, mRootPath);
  restoreSceneCollection(migratedCollection);
  mPendingDataRoot.clear();

  if (!saveManifest({}, errorMessage)) {
    mRootPath = oldRootPath;
    mDatasetPath = oldDatasetPath;
    mCameraDatasetInfo = oldCameraDatasetInfo;
    mScenePath = oldScenePath;
    restoreSceneCollection(oldCollection);
    mPendingDataRoot = targetDataRoot;
    if (publishedByThisCall) {
      QDir(targetDataRoot).removeRecursively();
    }
    return false;
  }
  QFile::remove(
      QDir(targetDataRoot).filePath(QString::fromLatin1(kDataMigrationMarker)));
  return true;
}

bool WorkspaceDocument::setDatasetPath(const QString &path,
                                       QString *errorMessage) {
  const QFileInfo info(path);
  if (!info.exists() || !info.isDir()) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Dataset directory does not exist: %1").arg(path));
    return false;
  }
  mDatasetPath = normalizedAbsolutePath(path);
  mCameraDatasetInfo = cameraInfoForDataset(mDatasetPath);
  mImageCount = countDatasetImages(mDatasetPath);
  setModified(true);
  emit changed();
  return true;
}

bool WorkspaceDocument::setVerifiedCameraDatasetPath(const QString &path,
    const QJsonObject &expectedSummary, QString *errorMessage) {
  const auto fail = [&] {
    workflowError(errorMessage, QStringLiteral("initialization_version_changed_before_adoption"));
    return false;
  };
  QString relative;
  const QString directory = normalizedAbsolutePath(path);
  if (!hasProject() || !relativePathInside(mRootPath, directory, &relative) ||
      workflowArtifactStatus(mRootPath, relative) != QStringLiteral("available")) return fail();
  static const QRegularExpression sha(QStringLiteral("^[0-9a-f]{64}$"));
  const QString identity = expectedSummary.value(QStringLiteral("dataIdentity")).toString();
  if (!sha.match(identity).hasMatch()) return fail();
  const QDir version(directory);
  const auto readBound = [&](const QString &name, const QString &expected) {
    const QString selected = version.filePath(name); const QFileInfo info(selected);
    if (!info.isFile() || info.isSymLink() || info.isJunction() || info.size() > 16 * 1024 * 1024 ||
        !sha.match(expected).hasMatch()) return QJsonObject{};
    QFile file(selected);
    if (!file.open(QIODevice::ReadOnly)) return QJsonObject{};
    const QByteArray bytes = file.readAll();
    if (QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex()) != expected)
      return QJsonObject{};
    QJsonParseError error;
    const auto document = QJsonDocument::fromJson(bytes, &error);
    return error.error == QJsonParseError::NoError && document.isObject() ? document.object() : QJsonObject{};
  };
  const auto manifest = readBound(QStringLiteral("camera_dataset.json"), expectedSummary.value(QStringLiteral("manifestSha256")).toString());
  auto info = readBound(QStringLiteral("camera_dataset_info.json"), expectedSummary.value(QStringLiteral("infoSha256")).toString());
  if (manifest.value(QStringLiteral("schema")) != QStringLiteral("gsw.camera_dataset/1") ||
      manifest.value(QStringLiteral("pose_policy")) != QStringLiteral("locked") ||
      manifest.value(QStringLiteral("data_identity")) != identity ||
      info.value(QStringLiteral("version")).toInt() != 1 ||
      info.value(QStringLiteral("schema")) != QStringLiteral("gsw.camera_dataset/1") ||
      info.value(QStringLiteral("posePolicy")) != QStringLiteral("locked") ||
      info.value(QStringLiteral("dataIdentity")) != identity ||
      !info.value(QStringLiteral("blocked")).isBool() || info.value(QStringLiteral("blocked")).toBool() ||
      !info.value(QStringLiteral("errors")).isArray() || !info.value(QStringLiteral("errors")).toArray().isEmpty()) return fail();
  const QString metadata = info.value(QStringLiteral("metadataPath")).toString();
  if (metadata.isEmpty() || QFileInfo(QDir::isAbsolutePath(metadata) ? metadata : version.filePath(metadata)).canonicalFilePath() !=
      QFileInfo(version.filePath(QStringLiteral("camera_dataset.json"))).canonicalFilePath()) return fail();
  const auto material = manifest.value(QStringLiteral("initialization")).toObject().value(QStringLiteral("materialization")).toObject();
  const QString artifactRelative = material.value(QStringLiteral("path")).toString();
  QString artifactClean;
  if (!artifactRelative.startsWith(QStringLiteral("source/initialization/points/")) ||
      !artifactRelative.endsWith(QStringLiteral(".npz")) || !workflowRelativePath(artifactRelative, &artifactClean) ||
      artifactClean != artifactRelative) return fail();
  const QString artifact = version.filePath(artifactRelative); const QFileInfo artifactInfo(artifact);
  if (!artifactInfo.isFile() || artifactInfo.isSymLink() || artifactInfo.isJunction() ||
      workflowArtifactStatus(mRootPath, QDir(mRootPath).relativeFilePath(artifactInfo.absolutePath())) != QStringLiteral("available")) return fail();
  QFile artifactFile(artifact); QCryptographicHash digest(QCryptographicHash::Sha256);
  if (!artifactFile.open(QIODevice::ReadOnly) || !digest.addData(&artifactFile) ||
      !sha.match(material.value(QStringLiteral("sha256")).toString()).hasMatch() ||
      QString::fromLatin1(digest.result().toHex()) != material.value(QStringLiteral("sha256")).toString()) return fail();
  // Commit the checked cached bytes, not a second unbound summary read. The
  // worker/next training preflight separately validates all image and lineage
  // bytes; these native hashes do not claim an independent accuracy audit.
  info.insert(QStringLiteral("metadataPath"), version.filePath(QStringLiteral("camera_dataset.json")));
  mDatasetPath = directory; mCameraDatasetInfo = info; mImageCount = countDatasetImages(directory);
  setModified(true); emit changed(); return true;
}

QList<SceneObject> WorkspaceDocument::sceneObjects() const {
  QList<SceneObject> result = mSceneObjects;
  for (auto &object : result) {
    if (object.id == mActiveSceneId) {
      object.path = mScenePath;
      object.translation = mSceneTranslation;
      object.rotation = mSceneRotation;
      object.scale = mSceneScale;
      object.vertexCount = mSceneMetadata.vertexCount;
    }
  }
  return result;
}

QString WorkspaceDocument::savedTextLayerReference(const QString &viewId, const QString &source,
                                                    const QBitArray &deleted) const {
  if (!mPackageSession || isModified() || mProjectFilePath.isEmpty() ||
      viewId != mActiveSceneId || source.isEmpty() || source != mScenePath) return {};
  const auto canonical = [](const QString &s) {
    const QUuid id(s);
    return !id.isNull() && id.toString(QUuid::WithoutBraces) == s;
  };
  if (!canonical(viewId) || !canonical(mPackageRevision)) return {};
  for (const auto &layer : mSceneObjects) {
    if (layer.id != viewId) continue;
    const auto &metadata = layer.textCloud;
    if (source != layer.path || metadata.value("schema") != "gsw.text_points/1" ||
        !metadata.value("columnsZeroBased").isArray() ||
        !(metadata.value("hasRgb").toBool() || metadata.value("hasIntensity").toBool()) ||
        metadata.value("pointCount").toInteger() != layer.vertexCount ||
        layer.vertexCount <= 0 || layer.vertexCount != mSceneMetadata.vertexCount) return {};
    // A separate model export can mark viewport edits exported without saving the project.
    if (!deleted.isEmpty() && deleted.size() != layer.vertexCount) return {};
    if (layer.savedDeletion.isEmpty() ? deleted.count(true) != 0 : deleted != layer.savedDeletion) return {};
    return mPackageRevision + QLatin1Char('.') + viewId;
  }
  return {};
}

bool WorkspaceDocument::hasSavedPointEdits() const {
  return std::any_of(mSceneObjects.cbegin(), mSceneObjects.cend(),
                     [](const auto &object) { return !object.pointEditKey.isEmpty(); });
}

bool WorkspaceDocument::saveWithScenePointEdits(const QList<ScenePointEditSnapshot> &snapshots,
                                               const std::function<bool()> &write, QString *error) {
  if (snapshots.isEmpty()) return write();
  const auto prior = mSceneObjects;
  const auto modified = mModified;
  if (!stageScenePointEdits(snapshots, error)) return false;
  if (write()) return true;
  mSceneObjects = prior;
  setModified(modified);
  return false;
}

bool WorkspaceDocument::stageScenePointEdits(const QList<ScenePointEditSnapshot> &snapshots, QString *error) {
  if (snapshots.isEmpty()) return true;
  if (!hasProject()) return pointEditError(mRootPath, error);
  auto updated = sceneObjects();
  bool changed = false;
  for (const auto &snapshot : snapshots) {
    auto object = std::find_if(updated.begin(), updated.end(),
        [&](const auto &candidate) { return candidate.id == snapshot.id; });
    if (object == updated.end() || !pathsEqual(object->path, snapshot.source) ||
        object->vertexCount != snapshot.deleted.size() || snapshot.deleted.isEmpty())
      return pointEditError(snapshot.source, error);
    const bool untrimmed = snapshot.deleted.count(true) == 0;
    if (untrimmed ? object->pointEditKey.isEmpty() : object->savedDeletion == snapshot.deleted) continue;
    const QFileInfo source(object->path);
    if (!source.isFile() || source.size() != snapshot.sourceSize ||
        source.lastModified().toMSecsSinceEpoch() != snapshot.sourceModified)
      return pointEditError(snapshot.source, error);
    QString key;
    if (!pointEdits::write(mRootPath, snapshot, &key, error)) return false;
    object->pointEditKey = key;
    object->savedDeletion = key.isEmpty() ? QBitArray() : snapshot.deleted;
    changed = true;
  }
  if (changed) {
    mSceneObjects = std::move(updated);
    // Stage before atomically publishing. Do not rebuild the viewport or mark
    // the user's edit persisted while the new package can still be cancelled.
    setModified(true);
  }
  return true;
}

void WorkspaceDocument::storeActiveScene() {
  mSceneObjects = sceneObjects();
}

QJsonObject WorkspaceDocument::sceneCollectionJson(const QString &rootPath) const {
  const QString targetRoot = rootPath.isEmpty() ? mRootPath : rootPath;
  QJsonArray objects;
  const auto origins = glbImport::layers(*this);
  for (const auto &object : sceneObjects()) {
    QJsonObject entry{
        {QStringLiteral("id"), object.id},
        {QStringLiteral("path"), portablePathForRoot(
             remapManagedPath(object.path, mRootPath, targetRoot), targetRoot)},
        {QStringLiteral("transform"), sceneTransformJson(object.translation, object.rotation, object.scale)},
        {QStringLiteral("vertexCount"), object.vertexCount},
        {QStringLiteral("visible"), object.visible}};
    if (!object.e57Station.isEmpty()) {
      entry.insert(QStringLiteral("e57Station"),object.e57Station);
      entry.insert(QStringLiteral("intensityView"),object.intensityView);
    }
    if (!object.textCloud.isEmpty()) {
      entry.insert(QStringLiteral("textCloud"),object.textCloud);
      entry.insert(QStringLiteral("intensityView"),object.intensityView);
    }
    if(!object.lasCloud.isEmpty()){
      entry.insert(QStringLiteral("lasCloud"),object.lasCloud);
      entry.insert(QStringLiteral("intensityView"),object.intensityView);
    }
    if (origins.contains(object.id)) entry.insert("glbImport", origins.value(object.id));
    if (!object.pointEditKey.isEmpty()) entry.insert(QStringLiteral("pointEditKey"), object.pointEditKey);
    objects.append(entry);
  }
  return {{QStringLiteral("objects"), objects},
          {QStringLiteral("activeId"), mActiveSceneId}};
}

bool WorkspaceDocument::restoreSceneCollection(const QJsonObject &state, QString *error) {
  QHash<QString, QBitArray> masks;
  if (!verifyCollectionPointEdits(state, mRootPath, &masks, error)) return false;
  applySceneCollection(state, masks);
  return true;
}

void WorkspaceDocument::applySceneCollection(const QJsonObject &state,
                                             const QHash<QString, QBitArray> &masks) {
  mSceneObjects.clear();
  mActiveSceneId.clear();
  QJsonObject origins;
  QSet<QString> ids;
  for (const auto &value : state.value(QStringLiteral("objects")).toArray()) {
    const QJsonObject item = value.toObject();
    SceneObject object;
    object.path = resolvePortablePath(item.value(QStringLiteral("path")).toString());
    if (object.path.isEmpty()) continue;
    object.id = item.value(QStringLiteral("id")).toString();
    if (object.id.isEmpty() || ids.contains(object.id)) {
      object.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }
    ids.insert(object.id);
    object.translation = sceneTranslationFromJson(item.value(QStringLiteral("transform")));
    object.rotation = sceneRotationFromJson(item.value(QStringLiteral("transform")));
    object.scale = sceneScaleFromJson(item.value(QStringLiteral("transform")));
    object.vertexCount = item.value(QStringLiteral("vertexCount")).toInteger();
    // Projects predating display controls show all source objects.
    object.visible = item.value(QStringLiteral("visible")).toBool(true);
    object.pointEditKey = item.value(QStringLiteral("pointEditKey")).toString();
    object.savedDeletion = masks.value(object.id);
    const auto station=item.value(QStringLiteral("e57Station")).toObject();
    if(station.value("schema").toString()==QStringLiteral("gsw.e57_station/1")){
      object.e57Station=station;
      object.intensityView=item.value(QStringLiteral("intensityView")).toBool()&&station.value("hasIntensity").toBool();
    }
    const auto text=item.value(QStringLiteral("textCloud")).toObject();
    if(object.e57Station.isEmpty()&&text.value("schema").toString()==QStringLiteral("gsw.text_points/1")){
      object.textCloud=text;object.intensityView=item.value(QStringLiteral("intensityView")).toBool()&&object.hasPointIntensity();
    }
    const auto las=item.value(QStringLiteral("lasCloud")).toObject();
    if(object.e57Station.isEmpty()&&object.textCloud.isEmpty()&&las.value("schema").toString()==QStringLiteral("gsw.las_points/1")){
      object.lasCloud=las;object.intensityView=item.value(QStringLiteral("intensityView")).toBool()&&object.hasPointIntensity();
    }
    if (item.contains("glbImport") && object.e57Station.isEmpty() && object.textCloud.isEmpty() &&
        object.lasCloud.isEmpty() && object.path.endsWith(".ply", Qt::CaseInsensitive)) {
      const auto origin = glbImport::validated(item.value("glbImport").toObject());
      if (!origin.isEmpty()) origins.insert(object.id, origin);
    }
    mSceneObjects.append(object);
  }
  setProperty(glbImport::Layers, origins);
  if (mSceneObjects.isEmpty() && !mScenePath.isEmpty() && state.isEmpty()) {
    mSceneObjects.append({QUuid::createUuid().toString(QUuid::WithoutBraces),
                          mScenePath, mSceneTranslation, mSceneRotation, mSceneScale,
                          mSceneMetadata.vertexCount});
  }
  const QString requestedId = state.value(QStringLiteral("activeId")).toString();
  if (!mSceneObjects.isEmpty()) {
    const auto found = std::find_if(mSceneObjects.cbegin(), mSceneObjects.cend(),
        [&](const SceneObject &object) { return object.id == requestedId; });
    const auto &active = found == mSceneObjects.cend() ? mSceneObjects.constFirst() : *found;
    mActiveSceneId = active.id;
    mScenePath = active.path;
    mSceneTranslation = active.translation;
    mSceneRotation = active.rotation;
    mSceneScale = active.scale;
    mSceneMetadata = inspectPly(active.path);
  } else {
    mScenePath.clear();
    mSceneMetadata = {};
    mSceneTranslation = {};
    mSceneRotation = {};
    mSceneScale = {1, 1, 1};
  }
}

bool WorkspaceDocument::activateSceneObject(const QString &id) {
  if (id == mActiveSceneId) return true;
  storeActiveScene();
  const auto found = std::find_if(mSceneObjects.cbegin(), mSceneObjects.cend(),
      [&](const SceneObject &object) { return object.id == id; });
  if (found == mSceneObjects.cend()) return false;
  mActiveSceneId = found->id;
  mScenePath = found->path;
  mSceneTranslation = found->translation;
  mSceneRotation = found->rotation;
  mSceneScale = found->scale;
  mSceneMetadata = inspectPly(mScenePath);
  setModified(true);
  emit changed();
  return true;
}

bool WorkspaceDocument::removeSceneObjects(const QStringList &ids, QString *error) {
  if (ids.isEmpty()) return true;
  const auto objects = sceneObjects();
  for (const QString &id : ids)
    if (std::none_of(objects.cbegin(), objects.cend(), [&](const SceneObject &object) { return object.id == id; }))
      return false;
  QJsonObject state = sceneCollectionJson();
  QJsonArray remaining;
  for (const auto &value : state.value(QStringLiteral("objects")).toArray())
    if (!ids.contains(value.toObject().value(QStringLiteral("id")).toString())) remaining.append(value);
  state.insert(QStringLiteral("objects"), remaining);
  // A retained layer may have lost access to its saved point edits since opening.
  if (!restoreSceneCollection(state, error)) return false;
  setModified(true);
  emit changed();
  return true;
}

bool WorkspaceDocument::setSceneObjectVisibility(const QStringList &ids,
                                                const bool visible) {
  // Batch hide/reveal policy adapted from Blender object_edit.cc at
  // 8cb6b388974a817afedf1317ce26f0c75aa5f181 (object_hide_view_set_exec /
  // object_hide_view_clear_exec). Copyright 2001-2002 NaN Holding BV;
  // SPDX-License-Identifier: GPL-2.0-or-later. See THIRD_PARTY_LICENSES.md.
  auto updated = sceneObjects();
  for (const auto &id : ids) {
    if (std::none_of(updated.cbegin(), updated.cend(),
                     [&](const auto &object) { return object.id == id; })) return false;
  }
  bool anyChanged = false;
  for (auto &object : updated) {
    if (!ids.contains(object.id) || object.visible == visible) continue;
    object.visible = visible;
    anyChanged = true;
  }
  if (!anyChanged) return true;
  mSceneObjects = std::move(updated);
  setModified(true);
  emit changed();
  return true;
}

bool WorkspaceDocument::isolateSceneObjects(const QStringList &ids) {
  auto updated = sceneObjects();
  for (const auto &id : ids) {
    if (std::none_of(updated.cbegin(), updated.cend(),
                     [&](const auto &object) { return object.id == id; })) return false;
  }
  bool anyChanged = false;
  for (auto &object : updated) {
    const bool visible = ids.contains(object.id);
    if (object.visible == visible) continue;
    object.visible = visible;
    anyChanged = true;
  }
  if (!anyChanged) return true;
  mSceneObjects = std::move(updated);
  setModified(true);
  emit changed();
  return true;
}

static void bindStation(SceneObject &object, const QJsonObject &station) {
  object.e57Station = station;
  object.intensityView = station.value("hasIntensity").toBool() && !station.value("hasRgb").toBool();
}

bool WorkspaceDocument::addScenePath(const QString &path, QString *errorMessage,
                                     const bool activateNew) {
  return adoptPly(preparePly(path, errorMessage), true, activateNew, errorMessage);
}

bool WorkspaceDocument::adoptE57Stations(const QList<E57Layer> &layers,bool append,bool activateNew,QString *error) {
  if(!hasProject()||layers.isEmpty())return false;
  // Validate all generated sources before touching the document or notifying a
  // viewport. A cancelled/failed import publishes neither rows nor edit state.
  QList<SceneObject> additions; PlyMetadata firstMetadata;
  for(const auto &layer:layers) {
    const auto metadata=inspectPly(layer.path,error);
    if(!metadata.valid||!relativePathInside(mRootPath,layer.path)||
       metadata.vertexCount!=layer.station.value("pointCount").toInteger()||
       layer.station.value("schema").toString()!=QStringLiteral("gsw.e57_station/1")){
      if(error&&error->isEmpty())*error=QCoreApplication::translate("Workbench","无法验证 E57 扫描站工作文件；工程未修改。");
      return false;
    }
    if(additions.isEmpty())firstMetadata=metadata;
    SceneObject object{QUuid::createUuid().toString(QUuid::WithoutBraces),normalizedAbsolutePath(layer.path),{},{},{1,1,1},metadata.vertexCount};
    bindStation(object, layer.station);
    additions.append(std::move(object));
  }
  publishImportedLayers(additions,firstMetadata,append,activateNew);return true;
}

bool WorkspaceDocument::adoptPtxStations(const QList<ptx::Layer> &layers,bool append,bool activateNew,QString *error) {
  if (!hasProject() || layers.isEmpty() || layers.size()>4096) return false;
  QList<SceneObject> additions;
  PlyMetadata first;
  QSet<QString> files;
  const auto source=layers.first().metadata.value("ptxSource").toObject();
  const auto root=QFileInfo(mRootPath).canonicalFilePath();
  for (const auto &layer:layers) {
    const auto &m=layer.metadata;
    const auto origin=m.value("ptxSource").toObject();
    const QFileInfo f(layer.path);
    const auto path=f.canonicalFilePath();
    // A mix-up between two scans with the same vertex count must also fail.
    const QByteArray expected="ply\nformat binary_little_endian 1.0\ncomment unit m\ncomment gsw_ptx_source "+
        QJsonDocument(origin).toJson(QJsonDocument::Compact).toBase64()+'\n';
    QFile input(path);
    const bool matches=!f.isSymLink() && f.isFile() && relativePathInside(root,path) && !files.contains(path) &&
        input.open(QIODevice::ReadOnly) && input.read(expected.size())==expected;
    const auto meta=matches?inspectPlyForImport(path,error):PlyMetadata{};
    if (!meta.valid || meta.looksLikeMesh() || meta.looksLikeGaussianSplat() ||
        meta.vertexCount<=0 || meta.vertexCount!=m.value("pointCount").toInteger() ||
        meta.vertexCount!=origin.value("sourcePointCount").toInteger() ||
        m.value("schema")!="gsw.text_points/1" || origin.value("schema")!="gsw.ptx_source/1" ||
        origin.value("sourceKey")!=source.value("sourceKey") || origin.value("sourceSha256")!=source.value("sourceSha256") ||
        origin.value("index").toInt()!=additions.size()+1) {
      if (error && error->isEmpty()) *error=QCoreApplication::translate("Workbench","无法验证文本点云工作文件；工程未修改。");
      return false;
    }
    if (additions.isEmpty()) first=meta;
    files.insert(path);
    SceneObject object{QUuid::createUuid().toString(QUuid::WithoutBraces),normalizedAbsolutePath(layer.path),{},{},{1,1,1},meta.vertexCount};
    object.textCloud=m;
    object.intensityView=!m.value("hasRgb").toBool();
    additions.append(std::move(object));
  }
  // Exactly one document update for the file, including active-layer replacement.
  publishImportedLayers(additions,first,append,activateNew);
  return true;
}

bool WorkspaceDocument::adoptTextPointCloud(const QString &path,const QJsonObject &attributes,
                                           bool append,bool activateNew,QString *error){
  if(!hasProject()||!relativePathInside(mRootPath,path)||attributes.value("schema").toString()!=QStringLiteral("gsw.text_points/1"))
    return false;
  const auto meta=inspectPly(path,error);
  if(!meta.valid||meta.vertexCount!=attributes.value("pointCount").toInteger()){
    if(error&&error->isEmpty())*error=QCoreApplication::translate("Workbench","无法验证文本点云工作文件；工程未修改。");
    return false;
  }
  SceneObject object{QUuid::createUuid().toString(QUuid::WithoutBraces),normalizedAbsolutePath(path),{},{},{1,1,1},meta.vertexCount};
  object.textCloud=attributes;object.intensityView=object.hasPointIntensity()&&!attributes.value("hasRgb").toBool();
  publishImportedLayers({object},meta,append,activateNew);return true;
}

bool WorkspaceDocument::adoptLasPointCloud(const QString &path,const QJsonObject &attributes,bool append,bool activateNew,QString *error){
  const QFileInfo ply(path),snapshot(ply.dir().filePath(QStringLiteral("source.lasblob")));
  if(!hasProject()||!relativePathInside(mRootPath,path)||attributes.value("schema").toString()!=QStringLiteral("gsw.las_points/1")||
      !snapshot.isFile()||snapshot.isSymLink()||snapshot.isJunction())return false;
  const auto meta=inspectPly(path,error);
  if (!meta.valid || meta.vertexCount != attributes.value("pointCount").toInteger()) {
    if (error && error->isEmpty()) {
      *error = QCoreApplication::translate("Workbench", "无法校验 LAS/LAZ 工作点云，工程未修改。");
    }
    return false;
  }
  SceneObject object{QUuid::createUuid().toString(QUuid::WithoutBraces),normalizedAbsolutePath(path),{},{},{1,1,1},meta.vertexCount};
  object.lasCloud=attributes;object.intensityView=!attributes.value("hasRgb").toBool();
  publishImportedLayers({object},meta,append,activateNew);return true;
}
bool WorkspaceDocument::appendSourceCrop(const QString &parentId,QList<SceneObject> layers,bool activateNew,
                                          QString *error,const QList<QVector3D> &tileTranslations){
  if(!hasProject()||parentId!=activeSceneId()||layers.isEmpty()||layers.size()>4096)return false;
  const auto objects=sceneObjects();const auto parent=std::find_if(objects.cbegin(),objects.cend(),[&](const auto &s){return s.id==parentId;});
  if(parent==objects.cend())return false;
  if(tileTranslations.isEmpty()){
    if(parent->rotation!=QQuaternion()||parent->scale!=QVector3D(1,1,1))return false;
  }else if(tileTranslations.size()!=layers.size())return false;
  PlyMetadata first;QSet<QString> files;
  for(auto &obj:layers){
    QFileInfo f(obj.path);
    if(!relativePathInside(mRootPath,obj.path)||!f.isFile()||f.isSymLink()||f.isJunction()||files.contains(f.canonicalFilePath()))return false;
    // Check every tile before publishing any member of the group.
    const auto meta=inspectPlyForImport(obj.path,error);
    if(!meta.valid||meta.looksLikeMesh()||meta.looksLikeGaussianSplat()||meta.vertexCount<=0||obj.vertexCount!=meta.vertexCount)return false;
    if(!obj.lasCloud.isEmpty()){const QFileInfo snap(f.dir().filePath(QStringLiteral("source.lasblob")));
      if(f.fileName()!="points.ply"||!f.dir().dirName().startsWith("las-points-")||!snap.isFile()||snap.isSymLink()||snap.isJunction()||
         obj.lasCloud["schema"]!="gsw.las_points/1"||obj.lasCloud["pointCount"].toInteger()!=meta.vertexCount)return false;}
    if(files.isEmpty())first=meta;
    obj.path=normalizedAbsolutePath(obj.path);obj.id=QUuid::createUuid().toString(QUuid::WithoutBraces);
    obj.translation=tileTranslations.isEmpty()?parent->translation:tileTranslations.at(files.size());
    if(!finiteVector(obj.translation))return false;
    obj.rotation=parent->rotation;obj.scale=parent->scale;
    obj.visible=files.isEmpty();obj.savedDeletion.clear();obj.pointEditKey.clear();files.insert(f.canonicalFilePath());
  }
  // One notification for the complete validated group. A failed late tile does not publish earlier tiles.
  publishImportedLayers(layers,first,true,activateNew);return true;
}
void WorkspaceDocument::publishImportedLayers(const QList<SceneObject> &additions,const PlyMetadata &firstMetadata,
                                             bool append,bool activateNew){
  auto next=sceneObjects();
  qsizetype pos=next.size();
  if (!append) glbImport::forget(*this, mActiveSceneId);
  if(!append)for(qsizetype i=0;i<next.size();++i)if(next[i].id==mActiveSceneId){pos=i;next.removeAt(i);break;}
  for(const auto &object:additions)next.insert(pos++,object);
  if(!append||activateNew||mActiveSceneId.isEmpty()){
    const auto &active=additions.constFirst();mActiveSceneId=active.id;mScenePath=active.path;
    mSceneMetadata=firstMetadata;mSceneTranslation=active.translation;mSceneRotation=active.rotation;mSceneScale=active.scale;
  }
  mSceneObjects=std::move(next);setModified(true);emit changed();
}

bool WorkspaceDocument::setPointIntensityView(const QString &id,bool enabled) {
  for(auto &o:mSceneObjects)if(o.id==id && o.hasPointIntensity()) {
    if(o.intensityView!=enabled){o.intensityView=enabled;setModified(true);emit changed();}
    return true;
  }
  return false;
}

bool WorkspaceDocument::setSceneObjectTransforms(const QList<SceneObject> &objects,
                                                 QString *errorMessage) {
  if (!hasProject()) {
    assignError(errorMessage, QCoreApplication::translate("Workbench", "No project is open."));
    return false;
  }
  auto updated = sceneObjects();
  QSet<QString> seen;
  for (const auto &change : objects) {
    auto found = std::find_if(updated.begin(), updated.end(),
        [&](const auto &object) { return object.id == change.id; });
    // A replacement may reuse the slot ID. Reject stale snapshots atomically.
    if (found == updated.end() || seen.contains(change.id) || !pathsEqual(found->path, change.path) ||
        !std::isfinite(change.translation.x()) || !std::isfinite(change.translation.y()) ||
        !std::isfinite(change.translation.z()) ||
        !std::isfinite(change.rotation.scalar()) || !std::isfinite(change.rotation.x()) ||
        !std::isfinite(change.rotation.y()) || !std::isfinite(change.rotation.z()) ||
        change.rotation.lengthSquared() < 1.0e-12F ||
        !std::isfinite(change.scale.x()) || !std::isfinite(change.scale.y()) ||
        !std::isfinite(change.scale.z()) || std::abs(change.scale.x()) < 1.0e-4F ||
        std::abs(change.scale.y()) < 1.0e-4F || std::abs(change.scale.z()) < 1.0e-4F ||
        std::abs(change.scale.x()) > 1.0e4F || std::abs(change.scale.y()) > 1.0e4F ||
        std::abs(change.scale.z()) > 1.0e4F) {
      assignError(errorMessage, QCoreApplication::translate("Workbench", "Invalid object or transform in group operation."));
      return false;
    }
    seen.insert(change.id);
    found->translation = change.translation;
    found->rotation = normalizedRotation(change.rotation);
    found->scale = change.scale;
  }
  if (objects.isEmpty()) return true;
  mSceneObjects = updated;
  for (const auto &object : updated) {
    if (object.id != mActiveSceneId) continue;
    mSceneTranslation = object.translation;
    mSceneRotation = object.rotation;
    mSceneScale = object.scale;
  }
  setModified(true);
  emit changed();
  return true;
}

bool WorkspaceDocument::publishGeneratedScene(const QString &path,
                                               const QString &resultSceneId,
                                               QString *errorMessage) {
  if (resultSceneId.isEmpty()) {
    assignError(errorMessage, QCoreApplication::translate("Workbench", "Invalid object or transform in group operation."));
    return false;
  }
  const PlyMetadata metadata = inspectPlyForImport(path, errorMessage);
  if (!metadata.valid) return false;
  storeActiveScene();
  auto found = std::find_if(mSceneObjects.begin(), mSceneObjects.end(),
      [&](const SceneObject &object) { return object.id == resultSceneId; });
  if (found == mSceneObjects.end()) {
    mSceneObjects.append({resultSceneId, normalizedAbsolutePath(path), {}, {},
                          {1, 1, 1}, metadata.vertexCount});
    found = std::prev(mSceneObjects.end());
  } else {
    if(!pathsEqual(found->path,path)){
      found->e57Station={};found->textCloud={};found->lasCloud={};found->intensityView=false;
      found->pointEditKey.clear();found->savedDeletion={};
    }
    found->path = normalizedAbsolutePath(path);
    found->vertexCount = metadata.vertexCount;
  }
  glbImport::forget(*this, resultSceneId);
  mActiveSceneId = resultSceneId;
  mScenePath = found->path;
  mSceneTranslation = found->translation;
  mSceneRotation = found->rotation;
  mSceneScale = found->scale;
  mSceneMetadata = metadata;
  setModified(true);
  emit changed();
  return true;
}

bool WorkspaceDocument::setScenePath(const QString &path,
                                     QString *errorMessage) {
  return adoptPly(preparePly(path, errorMessage), false, true, errorMessage);
}

WorkspaceDocument::PreparedPly WorkspaceDocument::preparePly(
    const QString &path, QString *error, const std::function<void()> &poll) {
  PreparedPly source;
  const QFileInfo info(path);
  source.path = normalizedAbsolutePath(path);
  source.canonicalPath = info.canonicalFilePath();
  source.modified = info.lastModified().toMSecsSinceEpoch();
  source.metadata = readPlyMetadata(path, error, PlyCheck::Import, &source.station, poll);
  return source;
}

bool WorkspaceDocument::adoptPly(const PreparedPly &source, bool append, bool activateNew,
                                 QString *error, const std::function<bool()> &beforeReplace) {
  if (!source.valid()) return false;
  const auto &metadata = source.metadata;
  const auto &station = source.station;
  const auto &normalizedPath = source.path;
  const QFileInfo current(normalizedPath);
  if (!current.isReadable() || current.size() != metadata.fileSize ||
      current.canonicalFilePath() != source.canonicalPath ||
      current.lastModified().toMSecsSinceEpoch() != source.modified) {
    assignError(error, QCoreApplication::translate("Workbench", "读取期间 PLY 文件发生变化，请重新导入。"));
    return false;
  }
  if (append) {
    storeActiveScene();
    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    mSceneObjects.append({id, normalizedPath, {}, {}, {1, 1, 1}, metadata.vertexCount});
    bindStation(mSceneObjects.last(), station);
    glbImport::bind(*this, id, normalizedPath);
    if (activateNew || mActiveSceneId.isEmpty()) {
      mActiveSceneId = id;
      mScenePath = normalizedPath;
      mSceneTranslation = {};
      mSceneRotation = {};
      mSceneScale = {1, 1, 1};
      mSceneMetadata = metadata;
    }
    setModified(true);
    emit changed();
    return true;
  }
  if (beforeReplace && !beforeReplace()) {
    assignError(error, QCoreApplication::translate("Workbench", "请先等待当前任务或导入操作结束，再拖入文件。"));
    return false;
  }
  if (mScenePath.isEmpty() || !pathsEqual(mScenePath, normalizedPath)) {
    glbImport::forget(*this, mActiveSceneId);
    for(auto &o:mSceneObjects)if(o.id==mActiveSceneId){
      bindStation(o, station);
      o.textCloud={};o.lasCloud={};
      o.pointEditKey.clear();o.savedDeletion={};
      break;
    }
    mSceneTranslation = {};
    mSceneRotation = {};
    mSceneScale = QVector3D(1.0F, 1.0F, 1.0F);
  }
  mScenePath = normalizedPath;
  mSceneMetadata = metadata;
  if (mActiveSceneId.isEmpty()) {
    mActiveSceneId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    mSceneObjects.append({mActiveSceneId, mScenePath});
    bindStation(mSceneObjects.last(), station);
  }
  glbImport::bind(*this, mActiveSceneId, mScenePath);
  storeActiveScene();
  setModified(true);
  emit changed();
  return true;
}

bool WorkspaceDocument::setSceneTranslation(const QVector3D &translation,
                                             QString *errorMessage) {
  return setSceneTransform(translation, mSceneRotation, mSceneScale,
                           errorMessage);
}

bool WorkspaceDocument::setSceneTransform(const QVector3D &translation,
                                           const QQuaternion &rotation,
                                           QString *errorMessage) {
  return setSceneTransform(translation, rotation, mSceneScale, errorMessage);
}

bool WorkspaceDocument::setSceneTransform(const QVector3D &translation,
                                           const QQuaternion &rotation,
                                           const QVector3D &scale,
                                           QString *errorMessage) {
  if (!hasProject()) {
    assignError(errorMessage, QCoreApplication::translate("Workbench", "No project is open."));
    return false;
  }
  if (!finiteVector(translation)) {
    assignError(errorMessage, QCoreApplication::translate("Workbench", "Scene translation must be finite."));
    return false;
  }
  if (!finiteQuaternion(rotation)) {
    assignError(errorMessage, QCoreApplication::translate("Workbench", "Scene rotation must be a finite quaternion."));
    return false;
  }
  if (!finiteVector(scale) || std::abs(scale.x()) < 1.0e-4F ||
      std::abs(scale.y()) < 1.0e-4F || std::abs(scale.z()) < 1.0e-4F) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Scene scale must contain finite, non-zero values."));
    return false;
  }
  const QQuaternion normalized = normalizedRotation(rotation);
  const QVector3D normalizedSceneScale = normalizedScale(scale);
  if (sameSceneTransform(mSceneTranslation, mSceneRotation, mSceneScale,
                         translation, normalized, normalizedSceneScale)) {
    return true;
  }
  mSceneTranslation = translation;
  mSceneRotation = normalized;
  mSceneScale = normalizedSceneScale;
  setModified(true);
  emit changed();
  return true;
}

bool WorkspaceDocument::clearImportedData(
    const ImportCleanupOptions &options, ImportCleanupResult *result,
    QString *errorMessage) {
  if (result != nullptr) {
    *result = {};
  }
  if (!hasProject()) {
    assignError(errorMessage, QCoreApplication::translate("Workbench", "No project is open."));
    return false;
  }
  if (hasPendingDataMigration()) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Finish the pending project data migration before "
                   "cleaning imported data."));
    return false;
  }

  const bool clearDataset = options.clearDataset && !mDatasetPath.isEmpty();
  const bool clearScene = options.clearScene && !mScenePath.isEmpty();
  if (!clearDataset && !clearScene) {
    assignError(errorMessage, QCoreApplication::translate("Workbench", "There is no selected imported data to clear."));
    return false;
  }

  const bool managedDataset = clearDataset && isDatasetManaged();
  for (const auto &object : sceneObjects()) {
    if (managedDataset && relativePathInside(mDatasetPath, object.path) &&
        !(clearScene && object.id == mActiveSceneId)) {
      assignError(errorMessage, QCoreApplication::translate("Workbench", "Another scene is stored in this dataset. Remove its association first."));
      return false;
    }
  }
  if (managedDataset && !clearScene && !mScenePath.isEmpty() &&
      relativePathInside(mDatasetPath, mScenePath)) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "The current scene is stored inside the managed dataset. "
                   "Clear the scene association as well, or move the scene "
                   "outside the dataset first."));
    return false;
  }

  const QString previousDatasetPath = mDatasetPath;
  const auto previousCameraDatasetInfo = mCameraDatasetInfo;
  const QString previousScenePath = mScenePath;
  const auto previousCollection = sceneCollectionJson();
  const qint64 previousImageCount = mImageCount;
  const PlyMetadata previousSceneMetadata = mSceneMetadata;
  const QVector3D previousSceneTranslation = mSceneTranslation;
  const QQuaternion previousSceneRotation = mSceneRotation;
  const QVector3D previousSceneScale = mSceneScale;
  const bool previousModified = mModified;
  QString stagedDatasetPath;
  QString stagingRoot;

  if (managedDataset && QFileInfo(mDatasetPath).exists()) {
    const QFileInfo projectRootInfo(mRootPath);
    stagingRoot =
        QDir(projectRootInfo.absolutePath())
            .filePath(QStringLiteral(".%1.gsw-cleanup-%2")
                          .arg(projectRootInfo.fileName(),
                               QUuid::createUuid().toString(
                                   QUuid::WithoutBraces)));
    if (!QDir().mkpath(stagingRoot)) {
      assignError(errorMessage,
                  QCoreApplication::translate("Workbench", "Unable to prepare the managed dataset cleanup area: %1")
                      .arg(stagingRoot));
      return false;
    }
    stagedDatasetPath =
        QDir(stagingRoot)
            .filePath(QStringLiteral("%1-%2")
                          .arg(QUuid::createUuid().toString(
                                   QUuid::WithoutBraces),
                               QFileInfo(mDatasetPath).fileName()));
    if (!QDir().rename(mDatasetPath, stagedDatasetPath)) {
      QDir().rmdir(stagingRoot);
      assignError(errorMessage,
                  QCoreApplication::translate("Workbench", "Unable to stage the managed dataset for cleanup: %1")
                      .arg(mDatasetPath));
      return false;
    }
  }

  if (clearDataset) {
    mDatasetPath.clear();
    mCameraDatasetInfo = {};
    mImageCount = 0;
  }
  if (clearScene) {
    storeActiveScene();
    mSceneObjects.removeIf([&](const SceneObject &object) { return object.id == mActiveSceneId; });
    mActiveSceneId.clear();
    mScenePath.clear();
    mSceneMetadata = {};
    mSceneTranslation = {};
    mSceneRotation = {};
    mSceneScale = QVector3D(1.0F, 1.0F, 1.0F);
  }

  if (clearScene) restoreSceneCollection(sceneCollectionJson());
  QString saveError;
  bool committed = true;
  if (!mProjectFilePath.isEmpty()) {
    committed = saveManifest({}, &saveError);
  } else {
    setModified(true);
    emit changed();
  }
  if (!committed) {
    mDatasetPath = previousDatasetPath;
    mCameraDatasetInfo = previousCameraDatasetInfo;
    mScenePath = previousScenePath;
    mImageCount = previousImageCount;
    mSceneMetadata = previousSceneMetadata;
    mSceneTranslation = previousSceneTranslation;
    mSceneRotation = previousSceneRotation;
    mSceneScale = previousSceneScale;
    restoreSceneCollection(previousCollection);
    setModified(previousModified);
    bool restored = true;
    if (!stagedDatasetPath.isEmpty()) {
      restored = QDir().rename(stagedDatasetPath, previousDatasetPath);
      if (restored) {
        QDir().rmdir(stagingRoot);
      }
    }
    emit changed();
    assignError(
        errorMessage,
        restored
            ? QCoreApplication::translate("Workbench", "Unable to save the cleaned project state: %1").arg(saveError)
            : QCoreApplication::translate("Workbench", "Unable to save the cleaned project state, and the managed "
                 "dataset could not be restored from %1: %2")
                  .arg(stagedDatasetPath, saveError));
    return false;
  }

  bool managedDatasetRemoved = false;
  QString cleanupPendingPath;
  if (!stagedDatasetPath.isEmpty()) {
    if (QDir(stagedDatasetPath).removeRecursively()) {
      managedDatasetRemoved = true;
      QDir().rmdir(stagingRoot);
    } else {
      cleanupPendingPath = stagedDatasetPath;
    }
  }

  if (result != nullptr) {
    result->datasetCleared = clearDataset;
    result->sceneCleared = clearScene;
    result->managedDatasetRemoved = managedDatasetRemoved;
    result->previousDatasetPath = previousDatasetPath;
    result->previousScenePath = previousScenePath;
    result->cleanupPendingPath = cleanupPendingPath;
  }
  return true;
}

bool WorkspaceDocument::clearReconstructionData(
    ReconstructionCleanupResult *result, QString *errorMessage) {
  if (result != nullptr) {
    *result = {};
  }
  if (!hasProject()) {
    assignError(errorMessage, QCoreApplication::translate("Workbench", "No project is open."));
    return false;
  }
  if (hasPendingDataMigration()) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Finish the pending project data migration before "
                   "cleaning reconstruction data."));
    return false;
  }
  if (mDatasetPath.isEmpty()) {
    assignError(errorMessage, QCoreApplication::translate("Workbench", "No dataset is attached."));
    return false;
  }
  if (!isDatasetManaged()) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Reconstruction data belongs to an external linked "
                   "dataset and will not be modified."));
    return false;
  }

  const QStringList artifacts = reconstructionArtifactPaths(mDatasetPath);
  if (artifacts.isEmpty()) {
    assignError(errorMessage, QCoreApplication::translate("Workbench", "No managed reconstruction data was found."));
    return false;
  }

  const QFileInfo projectRootInfo(mRootPath);
  const QString stagingRoot =
      QDir(projectRootInfo.absolutePath())
          .filePath(QStringLiteral(".%1.gsw-reconstruction-cleanup-%2")
                        .arg(projectRootInfo.fileName(),
                             QUuid::createUuid().toString(
                                 QUuid::WithoutBraces)));
  if (!QDir().mkpath(stagingRoot)) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to prepare the reconstruction cleanup area: %1")
                    .arg(stagingRoot));
    return false;
  }

  QList<QPair<QString, QString>> stagedArtifacts;
  for (const QString &artifact : artifacts) {
    const QString stagedPath =
        QDir(stagingRoot).filePath(QFileInfo(artifact).fileName());
    if (!QDir().rename(artifact, stagedPath)) {
      bool restored = true;
      for (auto iterator = stagedArtifacts.crbegin();
           iterator != stagedArtifacts.crend(); ++iterator) {
        restored = QDir().rename(iterator->second, iterator->first) && restored;
      }
      if (restored) {
        QDir().rmdir(stagingRoot);
      }
      assignError(
          errorMessage,
          restored
              ? QCoreApplication::translate("Workbench", "Unable to stage reconstruction data for cleanup: %1")
                    .arg(artifact)
              : QCoreApplication::translate("Workbench", "Unable to stage reconstruction data for cleanup, and "
                   "some files could not be restored from: %1")
                    .arg(stagingRoot));
      return false;
    }
    stagedArtifacts.append(qMakePair(artifact, stagedPath));
  }

  QString cleanupPendingPath;
  if (!QDir(stagingRoot).removeRecursively()) {
    cleanupPendingPath = stagingRoot;
  }
  if (result != nullptr) {
    result->removedPaths = artifacts;
    result->cleanupPendingPath = cleanupPendingPath;
  }
  emit changed();
  return true;
}

// Only restore a Workbench station whose annotation agrees with the PLY header.
// The pose describes the original scan. Neither pose nor unit is applied here.
static bool matchesStation(const QJsonObject &s, const PlyMetadata &ply,
                           const QHash<QString, QString> &types) {
  const auto count = ply.vertexCount;
  const auto valid = s.value("validIntensityCount").toInteger(-1);
  const auto frame = s.value("pointFrame").toString();
  if (ply.format != "binary_little_endian" || ply.looksLikeMesh() || ply.looksLikeGaussianSplat() ||
      types.size() != ply.properties.size() || count <= 0 || s.value("schema") != "gsw.e57_station/1" ||
      s.value("sourceFile").toString().isEmpty() || s.value("index").toInt() < 1 ||
      s.value("index").toInt() > 4096 || (frame != "file" && frame != "scene") ||
      s.value("pointCount").toInteger() != count || s.value("sourcePointCount").toInteger() < count ||
      !s.value("hasRgb").isBool() || !s.value("hasIntensity").isBool() ||
      valid < 0 || valid > count || (!s.value("hasIntensity").toBool() && valid != 0) ||
      !s.value("poseProvided").isBool()) return false;
  const auto numbers = [](const QJsonArray &a, int n) {
    return a.size() == n && std::all_of(a.begin(), a.end(), [](const QJsonValue &v) {
      return v.isDouble() && std::isfinite(v.toDouble());
    });
  };
  const auto rotation = s.value("rotationWxyz").toArray();
  if (!numbers(s.value("translationMetres").toArray(), 3) || !numbers(rotation, 4)) return false;
  double norm = 0;
  for (const auto &v : rotation) norm += v.toDouble() * v.toDouble();
  if (std::abs(norm - 1.) > 1.e-5) return false;
  const auto range = s.value("intensityRange").toArray();
  if ((valid || s.contains("intensityRange")) &&
      (!numbers(range, 2) || range[0].toDouble() > range[1].toDouble())) return false;

  const auto field = [&](const char *key, const char *type, bool present = true) {
    return present ? types.value(QLatin1String(key)) == QLatin1String(type) : !types.contains(QLatin1String(key));
  };
  const bool rgb = s.value("hasRgb").toBool(), intensity = s.value("hasIntensity").toBool();
  return field("x", "double") && field("y", "double") && field("z", "double") &&
      field("red", "uchar", rgb) && field("green", "uchar", rgb) && field("blue", "uchar", rgb) &&
      field("e57_color_red", "double", rgb) && field("e57_color_green", "double", rgb) &&
      field("e57_color_blue", "double", rgb) && field("e57_color_valid", "uchar", rgb) &&
      field("intensity", "double", intensity) && field("e57_intensity_valid", "uchar", intensity) &&
      field("gsw_e57_intensity_code", "uchar", intensity);
}

static PlyMetadata readPlyMetadata(const QString &filePath, QString *errorMessage,
                                   const PlyCheck check, QJsonObject *station,
                                   const std::function<void()> &poll) {
  PlyMetadata metadata;
  if (filePath.isEmpty()) {
    return metadata;
  }

  QFile file(filePath);
  const QFileInfo info(filePath);
  metadata.fileSize = info.size();
  if (!file.open(QIODevice::ReadOnly)) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to open PLY file: %1").arg(file.errorString()));
    return metadata;
  }

  constexpr qint64 kMaximumHeaderBytes = 1024 * 1024;
  qint64 consumed = 0;
  bool firstLine = true;
  bool foundEndHeader = false;
  bool readingVertexProperties = false;
  qint64 minimumVertexBytes = 0;
  ply::Payload payload;
  QJsonObject annotation;
  QHash<QString, QString> types;
  bool sawStation = false;

  while (!file.atEnd() && consumed < kMaximumHeaderBytes) {
    const QByteArray rawLine = file.readLine();
    consumed += rawLine.size();
    const QString line = QString::fromLatin1(rawLine).trimmed();

    if (firstLine) {
      firstLine = false;
      if (line != QStringLiteral("ply")) {
        assignError(errorMessage, QCoreApplication::translate("Workbench", "The selected file is not a PLY file."));
        return metadata;
      }
      continue;
    }

    if (check != PlyCheck::Header) payload.observe(line);
    static const QByteArray stationPrefix = "comment gsw_e57_station ";
    if (station && rawLine.startsWith(stationPrefix)) {
      const auto encoded = rawLine.mid(stationPrefix.size()).trimmed();
      if (sawStation || encoded.size() > 65536) annotation = {};
      else annotation = QJsonDocument::fromJson(QByteArray::fromBase64(
          encoded, QByteArray::AbortOnBase64DecodingErrors)).object();
      sawStation = true;
    } else if (line.startsWith(QStringLiteral("format "))) {
      metadata.format = line.section(QLatin1Char(' '), 1, 1);
    } else if (line.startsWith(QStringLiteral("element "))) {
      const QStringList parts =
          line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
      readingVertexProperties =
          parts.size() >= 3 && parts.at(1) == QStringLiteral("vertex");
      if (readingVertexProperties) {
        minimumVertexBytes = 0;
        bool ok = false;
        const qint64 count = parts.at(2).toLongLong(&ok);
        if (ok) {
          metadata.vertexCount = count;
        }
      } else if (parts.size() >= 3 &&
                 parts.at(1).compare(QStringLiteral("face"),
                                     Qt::CaseInsensitive) == 0) {
        bool ok = false;
        const qint64 count = parts.at(2).toLongLong(&ok);
        if (ok) {
          metadata.faceCount = count;
        }
      }
    } else if (readingVertexProperties &&
               line.startsWith(QStringLiteral("property "))) {
      if (check == PlyCheck::Import && metadata.format != QStringLiteral("ascii")) {
        const auto fields = line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (fields.size() >= 3)
          minimumVertexBytes += ply::scalarBytes(fields.at(1));
        if (!annotation.isEmpty() && fields.size() == 3) types.insert(fields[2], fields[1]);
      }
      const QString propertyName = line.section(QLatin1Char(' '), -1);
      if (!propertyName.isEmpty()) {
        metadata.properties.append(propertyName);
      }
    } else if (line == QStringLiteral("end_header")) {
      foundEndHeader = true;
      break;
    }
  }

  if (!foundEndHeader || metadata.format.isEmpty()) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "The PLY header is incomplete or unsupported."));
    return metadata;
  }
  if (metadata.format != QStringLiteral("ascii") &&
      metadata.format != QStringLiteral("binary_little_endian") &&
      metadata.format != QStringLiteral("binary_big_endian")) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unsupported PLY format: %1").arg(metadata.format));
    return metadata;
  }
  // Reject a provably incomplete vertex block before addScenePath or
  // setScenePath mutates any object. Divide to avoid count * stride overflow.
  // Keep the specific binary vertex diagnostic before checking other records.
  if (metadata.format != QStringLiteral("ascii") && minimumVertexBytes > 0 &&
      metadata.vertexCount > 0 && !file.isSequential()) {
    const qint64 remaining = file.size() - file.pos();
    if (remaining < 0 || metadata.vertexCount > remaining / minimumVertexBytes) {
      assignError(errorMessage, QCoreApplication::translate(
          "Workbench", "Unexpected end of binary PLY data."));
      return metadata;
    }
  }
  if (check != PlyCheck::Header && !payload.complete(file, poll)) {
    assignError(errorMessage, check == PlyCheck::WorkingCopy ? ply::incompleteMessage() :
        QCoreApplication::translate("Workbench", "PLY 文件不完整或无法读取。请检查源文件后重试。"));
    return metadata;
  }
  if (station && !annotation.isEmpty() && matchesStation(annotation, metadata, types))
    *station = annotation;
  metadata.valid = true;
  return metadata;
}

PlyMetadata WorkspaceDocument::inspectPly(const QString &filePath,
                                          QString *errorMessage) {
  return readPlyMetadata(filePath, errorMessage, PlyCheck::Header);
}

PlyMetadata WorkspaceDocument::inspectPlyForImport(const QString &filePath,
                                                   QString *errorMessage) {
  return readPlyMetadata(filePath, errorMessage, PlyCheck::Import);
}

qint64 WorkspaceDocument::countDatasetImages(const QString &directoryPath) {
  if (directoryPath.isEmpty() || !QFileInfo(directoryPath).isDir()) {
    return 0;
  }

  const QDir datasetRoot(directoryPath);
  QFile canonical(datasetRoot.filePath(QStringLiteral("camera_dataset.json")));
  if (canonical.exists()) {
    // The canonical manifest is the authoritative view list. Do not scan a
    // neighbouring images directory and silently count unrelated/test files as
    // another training source. Full hashes and split admission stay in Python.
    if (QFileInfo(canonical).isSymLink() || canonical.size() > 128 * 1024 * 1024 || !canonical.open(QIODevice::ReadOnly)) return 0;
    const auto manifest = QJsonDocument::fromJson(canonical.readAll()).object();
    if (manifest.value(QStringLiteral("schema")).toString() != QStringLiteral("gsw.camera_dataset/1")) return 0;
    QSet<QString> seen;
    qint64 count = 0;
    for (const auto &entry : manifest.value(QStringLiteral("views")).toArray()) {
      const auto view = entry.toObject();
      const QString relative = view.value(QStringLiteral("image_path")).toString();
      const QString path = QDir::cleanPath(datasetRoot.filePath(relative));
      const QFileInfo info(path);
      if (relative.isEmpty() || QDir::isAbsolutePath(relative) || !relativePathInside(directoryPath, path) ||
          !info.isFile() || info.isSymLink() ||
          !relativePathInside(QFileInfo(directoryPath).canonicalFilePath(), info.canonicalFilePath()) || seen.contains(path)) continue;
      seen.insert(path);
      ++count;
    }
    return count;
  }
  for (const QString &standardDirectory :
       {QStringLiteral("input"), QStringLiteral("images")}) {
    const QString candidate = datasetRoot.filePath(standardDirectory);
    if (QFileInfo(candidate).isDir()) {
      const qint64 count = countImageFiles(candidate);
      if (count > 0) {
        return count;
      }
    }
  }

  return countImageFiles(directoryPath);
}

QString
WorkspaceDocument::projectDataRootForFile(const QString &projectFilePath) {
  if (projectFilePath.isEmpty()) {
    return {};
  }
  const QFileInfo info(normalizedAbsolutePath(projectFilePath));
  return QDir::cleanPath(QDir(info.absolutePath())
                             .filePath(projectStem(info.absoluteFilePath()) +
                                       QStringLiteral(".files")));
}

void WorkspaceDocument::setModified(const bool modified) {
  if (mModified == modified) {
    return;
  }
  mModified = modified;
  emit modifiedChanged(mModified);
}

QString
WorkspaceDocument::resolvePortablePath(const QString &storedPath) const {
  if (storedPath.isEmpty() || QDir::isAbsolutePath(storedPath)) {
    return storedPath;
  }
  return QDir::cleanPath(QDir(mRootPath).absoluteFilePath(storedPath));
}

} // namespace gsw
