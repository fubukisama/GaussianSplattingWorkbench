#include <QCoreApplication>
#include "RecoveryStore.h"
#include "SnapshotPlyIdentity.h"
#include <QCryptographicHash>
#ifdef GSW_SNAPSHOT_OPENSSL
#include <openssl/evp.h>
#include <cstddef>
#include <memory>
#endif
#include <QHash>
#include "CatalogPathGuard.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTemporaryFile>
#include <QLockFile>
#include <QUuid>

#include <algorithm>
#include <cmath>
#ifdef Q_OS_WIN
#include <io.h>
#elif defined(Q_OS_UNIX)
#include <unistd.h>
#endif

namespace gsw {
namespace {

constexpr auto kRecoveryStatePath = ".gsw/recovery-state.json";
constexpr auto kProjectHistoryPath = ".gsw/history";
bool packageSessionInUse(const QString &root) {
  // Outside the private tree: never serialized inside a movable project.
  const QString path=root+QStringLiteral(".in-use.lock");
  const QFileInfo file(path);
  if(file.isSymLink()||file.isJunction())return true;
  if(!file.exists())return false;
  QLockFile check(path);check.setStaleLockTime(0);return !check.tryLock(0);
}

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

QString optionalAbsolutePath(const QString &path) {
  return path.isEmpty() ? QString() : normalizedAbsolutePath(path);
}

QJsonArray translationJson(const QVector3D &translation) {
  return {translation.x(), translation.y(), translation.z()};
}

QVector3D translationFromJson(const QJsonValue &value) {
  const QJsonArray translation = value.toArray();
  if (translation.size() != 3) {
    return {};
  }
  return QVector3D(static_cast<float>(translation.at(0).toDouble()),
                   static_cast<float>(translation.at(1).toDouble()),
                   static_cast<float>(translation.at(2).toDouble()));
}

QJsonArray scaleJson(const QVector3D &scale) {
  QVector3D normalized = scale;
  for (int component = 0; component < 3; ++component) {
    if (!std::isfinite(normalized[component]) ||
        std::abs(normalized[component]) < 1.0e-4F) {
      return {1.0, 1.0, 1.0};
    }
    normalized[component] =
        std::clamp(normalized[component], -1.0e4F, 1.0e4F);
  }
  return {normalized.x(), normalized.y(), normalized.z()};
}

QVector3D scaleFromJson(const QJsonValue &value) {
  const QJsonArray scale = value.toArray();
  if (scale.size() != 3) {
    return QVector3D(1.0F, 1.0F, 1.0F);
  }
  const QJsonArray normalized = scaleJson(
      QVector3D(static_cast<float>(scale.at(0).toDouble()),
                static_cast<float>(scale.at(1).toDouble()),
                static_cast<float>(scale.at(2).toDouble())));
  return QVector3D(static_cast<float>(normalized.at(0).toDouble()),
                   static_cast<float>(normalized.at(1).toDouble()),
                   static_cast<float>(normalized.at(2).toDouble()));
}

QJsonArray rotationJson(const QQuaternion &rotation) {
  QQuaternion normalized = rotation;
  if (!std::isfinite(normalized.scalar()) || !std::isfinite(normalized.x()) ||
      !std::isfinite(normalized.y()) || !std::isfinite(normalized.z()) ||
      normalized.lengthSquared() <= 1.0e-12F) {
    normalized = {};
  } else {
    normalized.normalize();
  }
  if (normalized.scalar() < 0.0F) {
    normalized = QQuaternion(-normalized.scalar(), -normalized.x(),
                             -normalized.y(), -normalized.z());
  }
  return {normalized.scalar(), normalized.x(), normalized.y(), normalized.z()};
}

QQuaternion rotationFromJson(const QJsonValue &value) {
  const QJsonArray rotation = value.toArray();
  if (rotation.size() != 4) {
    return {};
  }
  QQuaternion parsed(static_cast<float>(rotation.at(0).toDouble()),
                      static_cast<float>(rotation.at(1).toDouble()),
                      static_cast<float>(rotation.at(2).toDouble()),
                      static_cast<float>(rotation.at(3).toDouble()));
  if (!std::isfinite(parsed.scalar()) || !std::isfinite(parsed.x()) ||
      !std::isfinite(parsed.y()) || !std::isfinite(parsed.z()) ||
      parsed.lengthSquared() <= 1.0e-12F) {
    return {};
  }
  parsed.normalize();
  return parsed;
}

std::optional<RecoveryWorkspace>
readRecoveryWorkspace(const QString &workspaceRoot, QString *errorMessage) {
  QFile stateFile(
      QDir(workspaceRoot).filePath(QString::fromLatin1(kRecoveryStatePath)));
  if (!stateFile.open(QIODevice::ReadOnly)) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to open recovery state: %1")
                    .arg(stateFile.errorString()));
    return std::nullopt;
  }

  QJsonParseError parseError;
  const QJsonDocument document =
      QJsonDocument::fromJson(stateFile.readAll(), &parseError);
  if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Invalid recovery state: %1")
                    .arg(parseError.errorString()));
    return std::nullopt;
  }
  const QJsonObject root = document.object();
  if (root.value(QStringLiteral("schemaVersion")).toInt() != 1) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unsupported recovery state version."));
    return std::nullopt;
  }

  RecoveryWorkspace workspace;
  workspace.sessionId = root.value(QStringLiteral("sessionId")).toString();
  workspace.displayName = root.value(QStringLiteral("displayName")).toString();
  workspace.rootPath = normalizedAbsolutePath(workspaceRoot);
  workspace.projectFilePath = optionalAbsolutePath(
      root.value(QStringLiteral("projectFilePath")).toString());
  workspace.datasetPath =
      optionalAbsolutePath(root.value(QStringLiteral("datasetPath")).toString());
  workspace.scenePath =
      optionalAbsolutePath(root.value(QStringLiteral("scenePath")).toString());
  workspace.sceneCollection = root.value(QStringLiteral("sceneCollection")).toObject();
  workspace.viewportGrid = root.value(QStringLiteral("viewportGrid"));
  workspace.sceneTranslation =
      translationFromJson(root.value(QStringLiteral("sceneTranslation")));
  workspace.sceneRotation =
      rotationFromJson(root.value(QStringLiteral("sceneRotation")));
  workspace.sceneScale =
      scaleFromJson(root.value(QStringLiteral("sceneScale")));
  workspace.updatedUtc = QDateTime::fromString(
      root.value(QStringLiteral("updatedUtc")).toString(), Qt::ISODate);
  if (!workspace.isValid() || !workspace.updatedUtc.isValid()) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Recovery state is incomplete."));
    return std::nullopt;
  }
  return workspace;
}

std::optional<ProjectSnapshot>
readProjectSnapshot(const QString &snapshotPath, QJsonObject *project,
                    QString *errorMessage) {
  QFile snapshotFile(snapshotPath);
  if (!snapshotFile.open(QIODevice::ReadOnly)) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to open project snapshot: %1")
                    .arg(snapshotFile.errorString()));
    return std::nullopt;
  }
  QJsonParseError parseError;
  const QJsonDocument document =
      QJsonDocument::fromJson(snapshotFile.readAll(), &parseError);
  if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Invalid project snapshot: %1")
                    .arg(parseError.errorString()));
    return std::nullopt;
  }
  const QJsonObject root = document.object();
  if (root.value(QStringLiteral("schemaVersion")).toInt() != 1 ||
      !root.value(QStringLiteral("project")).isObject()) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unsupported project snapshot."));
    return std::nullopt;
  }
  ProjectSnapshot snapshot;
  snapshot.snapshotId =
      root.value(QStringLiteral("snapshotId")).toString();
  snapshot.snapshotPath = normalizedAbsolutePath(snapshotPath);
  snapshot.sourceProjectFilePath = optionalAbsolutePath(
      root.value(QStringLiteral("sourceProjectFilePath")).toString());
  snapshot.createdUtc = QDateTime::fromString(
      root.value(QStringLiteral("createdUtc")).toString(), Qt::ISODate);
  if (!snapshot.isValid()) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Project snapshot is incomplete."));
    return std::nullopt;
  }
  if (project != nullptr) {
    *project = root.value(QStringLiteral("project")).toObject();
  }
  return snapshot;
}

} // namespace

namespace snapshotPly {
namespace {

// Array position and ID survive portableHistory() path rebasing. Only resolve
// paths already in the scene. A digest record never grants another file read.
struct Reference {
  qsizetype index;
  QString id;
  QString path;
};

QList<Reference> references(const QJsonObject &state) {
  const auto objects = state.value("sceneCollection").toObject().value("objects").toArray();
  QList<Reference> result;
  const auto append = [&result](qsizetype index, const QString &id, const QString &path) {
    if (path.endsWith(QStringLiteral(".ply"), Qt::CaseInsensitive))
      result.append(Reference{index, id, path});
  };
  if (objects.isEmpty()) append(-1, {}, state.value("scenePath").toString());
  for (qsizetype i = 0; i < objects.size(); ++i) {
    const auto layer = objects.at(i).toObject();
    append(i, layer.value("id").toString(), layer.value("path").toString());
  }
  return result;
}

// portableHistory() uses this exact marker for external models that were
// never included in the package. It has no .ply suffix, even for a PLY.
// Check before the legacy/no-digest path and never follow an old source.
QString unavailableModelNotice(const QJsonObject &state) {
  static const QRegularExpression marker(QStringLiteral("\\Aunavailable-history/[0-9a-f]{24}\\z"));
  const auto missing = [](const QJsonValue &path) { return marker.match(path.toString()).hasMatch(); };
  bool unavailable = missing(state.value("scenePath"));
  const auto layers = state.value("sceneCollection").toObject().value("objects").toArray();
  for (const auto &layer : layers) {
    if (missing(layer.toObject().value("path"))) {
      unavailable = true;
      break;
    }
  }
  if (!unavailable) return {};
  return QCoreApplication::translate("Workbench", "此快照的模型未打包，无法恢复。请打开包含该模型的已保存工程。");
}

bool recordError(QString *error) {
  assignError(error, QCoreApplication::translate("Workbench", "快照中的 PLY 摘要记录无效或版本不受支持。"));
  return false;
}

// Keep Qt's existing streaming implementation by default. The opt-in provider
// must consume every byte, use the same SHA-256 algorithm and fail closed.
QByteArray workingPlyHash(QFile &input) {
#ifndef GSW_SNAPSHOT_OPENSSL
  QCryptographicHash hash(QCryptographicHash::Sha256);
  return hash.addData(&input) ? hash.result() : QByteArray{};
#else
  std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> hash(EVP_MD_CTX_new(), EVP_MD_CTX_free);
  if (!hash || EVP_DigestInit_ex(hash.get(), EVP_sha256(), nullptr) != 1) return {};
  QByteArray block(64 * 1024, Qt::Uninitialized);
  for (;;) {
    const qint64 count = input.read(block.data(), block.size());
    if (count < 0) return {};
    if (count == 0) break;
    if (EVP_DigestUpdate(hash.get(), block.constData(), static_cast<std::size_t>(count)) != 1)
      return {};
  }
  unsigned int length = 0;
  unsigned char result[EVP_MAX_MD_SIZE];
  if (EVP_DigestFinal_ex(hash.get(), result, &length) != 1 || length != 32) return {};
  return QByteArray(reinterpret_cast<const char *>(result), length);
#endif
}

// Hash a distinct working file once per operation. Never use size or timestamps
// as proof of content, or carry a digest cache from capture into verification.
bool process(const QJsonObject &state, const QString &root, QJsonArray *capture, QString *error) {
  const auto refs = references(state);
  const auto record = state.value(key).toObject();
  const auto expected = record.value("assets").toArray();
  if (!capture && (record.value("version") != 1 || refs.isEmpty() || expected.size() != refs.size()))
    return recordError(error);

  QHash<QString, QJsonObject> files;
  for (qsizetype i = 0; i < refs.size(); ++i) {
    const auto &ref = refs.at(i);
    const auto path = QDir::cleanPath(QDir(root).absoluteFilePath(ref.path));
    if (!files.contains(path)) {
      const QFileInfo before(path);
      const auto size = before.size();
      const auto modified = before.lastModified();
      QFile input(path);
      const QByteArray digest = before.isFile() && input.open(QIODevice::ReadOnly)
                                    ? workingPlyHash(input) : QByteArray();
      if (digest.size() != 32 || input.error() != QFileDevice::NoError || input.pos() != size ||
          QFileInfo(path).size() != size || QFileInfo(path).lastModified() != modified) {
        assignError(error, QCoreApplication::translate("Workbench", "无法完整读取快照的工作 PLY，或文件在读取时有变动：%1")
                               .arg(QDir::toNativeSeparators(path)));
        return false;
      }
      files.insert(path, {{"bytes", size}, {"sha256", QString::fromLatin1(digest.toHex())}});
    }
    auto entry = files.value(path);
    entry.insert("index", static_cast<qint64>(ref.index));
    entry.insert("layerId", ref.id);
    if (capture) {
      capture->append(entry);
    } else if (expected.at(i).toObject() != entry) {
      assignError(error, QCoreApplication::translate("Workbench", "工作 PLY 与快照记录不符，已停止恢复：%1")
                             .arg(QDir::toNativeSeparators(path)));
      return false;
    }
  }
  return true;
}
} // namespace

bool capture(QJsonObject &state, const QString &root, QString *error) {
  if (state.contains(key)) return recordError(error);
  QJsonArray assets;
  if (!process(state, root, &assets, error)) return false;
  if (!assets.isEmpty())
    state.insert(key, QJsonObject{{"version", 1}, {"assets", assets}});
  return true;
}

bool verify(const QJsonObject &state, const QString &root, QString *error) {
  const auto unavailable = unavailableModelNotice(state);
  if (!unavailable.isEmpty()) {
    assignError(error, unavailable);
    return false;
  }
  return !state.contains(key) || process(state, root, nullptr, error);
}

QString notice(const QJsonObject &state, bool *unpackagedModel) {
  const auto unavailable = unavailableModelNotice(state);
  if (unpackagedModel) *unpackagedModel = !unavailable.isEmpty();
  if (!unavailable.isEmpty()) return unavailable;
  if (state.contains(key))
    return QCoreApplication::translate("Workbench", "恢复前将核对所选快照的工作 PLY 摘要。");
  if (!references(state).isEmpty())
    return QCoreApplication::translate("Workbench", "此快照没有 PLY 摘要，无法确认文件内容是否与当时一致。");
  return {};
}
} // namespace snapshotPly


RecoveryStore::RecoveryStore(QString workspaceBase)
    : mWorkspaceBase(normalizedAbsolutePath(workspaceBase)) {}

std::optional<RecoveryWorkspace>
RecoveryStore::beginWorkspace(const QString &displayName,
                              QString *errorMessage) const {
  if (!QDir().mkpath(mWorkspaceBase)) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to create recovery workspace base: %1")
                    .arg(mWorkspaceBase));
    return std::nullopt;
  }

  RecoveryWorkspace workspace;
  workspace.sessionId =
      QUuid::createUuid().toString(QUuid::WithoutBraces);
  workspace.displayName =
      displayName.trimmed().isEmpty() ? QCoreApplication::translate("Workbench", "Untitled Project")
                                      : displayName.trimmed();
  workspace.rootPath =
      QDir(mWorkspaceBase)
          .filePath(QStringLiteral("Untitled-%1").arg(workspace.sessionId));
  workspace.updatedUtc = QDateTime::currentDateTimeUtc();
  if (!QDir().mkpath(workspace.rootPath) ||
      !checkpoint(workspace, errorMessage)) {
    QDir(workspace.rootPath).removeRecursively();
    return std::nullopt;
  }
  return workspace;
}

bool RecoveryStore::checkpoint(const RecoveryWorkspace &workspace,
                               QString *errorMessage) const {
  if (!workspace.isValid() ||
      !pathInside(mWorkspaceBase, workspace.rootPath) ||
      !QFileInfo(workspace.rootPath).isDir()) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Recovery workspace is outside the catalog."));
    return false;
  }

  const QString statePath =
      QDir(workspace.rootPath)
          .filePath(QString::fromLatin1(kRecoveryStatePath));
  if (!QDir().mkpath(QFileInfo(statePath).absolutePath())) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to create recovery state directory."));
    return false;
  }

  QJsonObject root;
  root.insert(QStringLiteral("schemaVersion"), 1);
  root.insert(QStringLiteral("sessionId"), workspace.sessionId);
  root.insert(QStringLiteral("displayName"), workspace.displayName);
  root.insert(QStringLiteral("projectFilePath"),
              optionalAbsolutePath(workspace.projectFilePath));
  root.insert(QStringLiteral("datasetPath"),
              optionalAbsolutePath(workspace.datasetPath));
  root.insert(QStringLiteral("scenePath"),
              optionalAbsolutePath(workspace.scenePath));
  root.insert(QStringLiteral("sceneTranslation"),
              translationJson(workspace.sceneTranslation));
  root.insert(QStringLiteral("sceneRotation"),
              rotationJson(workspace.sceneRotation));
  root.insert(QStringLiteral("sceneScale"), scaleJson(workspace.sceneScale));
  root.insert(QStringLiteral("sceneCollection"), workspace.sceneCollection);
  if (!workspace.viewportGrid.isUndefined()) {
    root.insert(QStringLiteral("viewportGrid"), workspace.viewportGrid);
  }
  root.insert(QStringLiteral("updatedUtc"),
              QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));

  QSaveFile stateFile(statePath);
  if (!stateFile.open(QIODevice::WriteOnly)) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to create recovery state: %1")
                    .arg(stateFile.errorString()));
    return false;
  }
  const QByteArray serialized =
      QJsonDocument(root).toJson(QJsonDocument::Indented);
  if (stateFile.write(serialized) != serialized.size()) {
    stateFile.cancelWriting();
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to write recovery state: %1")
                    .arg(stateFile.errorString()));
    return false;
  }
  if (!stateFile.commit()) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to commit recovery state: %1")
                    .arg(stateFile.errorString()));
    return false;
  }
  return true;
}

QList<RecoveryWorkspace>
RecoveryStore::recoverableWorkspaces(QString *errorMessage) const {
  if (errorMessage != nullptr) {
    errorMessage->clear();
  }
  QList<RecoveryWorkspace> result;
  const QDir base(mWorkspaceBase);
  if (!base.exists()) {
    return result;
  }

  const QFileInfoList workspaces =
      base.entryInfoList({QStringLiteral("Untitled-*")},
                         QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks,
                         QDir::NoSort);
  QStringList invalidStates;
  for (const QFileInfo &workspaceInfo : workspaces) {
    if(packageSessionInUse(workspaceInfo.absoluteFilePath()))continue;
    QString readError;
    const std::optional<RecoveryWorkspace> workspace =
        readRecoveryWorkspace(workspaceInfo.absoluteFilePath(), &readError);
    if (workspace.has_value()) {
      result.append(*workspace);
    } else if (QFileInfo::exists(
                   QDir(workspaceInfo.absoluteFilePath())
                       .filePath(QString::fromLatin1(kRecoveryStatePath)))) {
      invalidStates.append(
          QStringLiteral("%1: %2").arg(workspaceInfo.fileName(), readError));
    }
  }
  std::sort(result.begin(), result.end(),
            [](const RecoveryWorkspace &left,
               const RecoveryWorkspace &right) {
              return left.updatedUtc > right.updatedUtc;
            });
  if (!invalidStates.isEmpty()) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Some recovery states are invalid:\n%1")
                    .arg(invalidStates.join(QLatin1Char('\n'))));
  }
  return result;
}

std::shared_ptr<QLockFile> RecoveryStore::lockPackageSession(const RecoveryWorkspace &workspace,QString *error) const {
  const auto existing=safeCatalogChild(mWorkspaceBase,workspace.rootPath)?readRecoveryWorkspace(workspace.rootPath,nullptr):std::nullopt;
  if(!existing||existing->sessionId!=workspace.sessionId){assignError(error,QCoreApplication::translate("Workbench","工程恢复工作区不匹配。"));return {};}
  auto result=std::make_shared<QLockFile>(workspace.rootPath+QStringLiteral(".in-use.lock"));result->setStaleLockTime(0);
  if(!result->tryLock(0)){assignError(error,QCoreApplication::translate("Workbench","此恢复工作区正在另一个窗口中使用。"));return {};}
  return result;
}

bool RecoveryStore::discardWorkspace(const RecoveryWorkspace &workspace,
                                     QString *errorMessage,bool ownsLiveSession) const {
  if (!workspace.isValid() ||
      !safeCatalogChild(mWorkspaceBase, workspace.rootPath)) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Refusing to discard a workspace outside the "
                               "recovery catalog."));
    return false;
  }
  if(!ownsLiveSession&&packageSessionInUse(workspace.rootPath)){
    assignError(errorMessage,QCoreApplication::translate("Workbench","此恢复工作区正在另一个窗口中使用。"));return false;
  }
  QString readError;
  const std::optional<RecoveryWorkspace> stored =
      readRecoveryWorkspace(workspace.rootPath, &readError);
  if (!stored.has_value() || stored->sessionId != workspace.sessionId) {
    assignError(errorMessage,
                readError.isEmpty()
                    ? QCoreApplication::translate("Workbench", "Recovery workspace identity mismatch.")
                    : readError);
    return false;
  }
  if (!QDir(workspace.rootPath).removeRecursively()) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to discard recovery workspace: %1")
                    .arg(workspace.rootPath));
    return false;
  }
  return true;
}

bool RecoveryStore::discardProjectSnapshot(const ProjectSnapshot &snapshot,
    const QString &projectDataRoot, QString *errorMessage) const {
  const QString historyRoot = QDir(projectDataRoot).filePath(QString::fromLatin1(kProjectHistoryPath));
  const bool insideHistory = safeCatalogChild(projectDataRoot, snapshot.snapshotPath) &&
                             safeCatalogChild(historyRoot, snapshot.snapshotPath);
  const auto stored = insideHistory
                          ? readProjectSnapshot(snapshot.snapshotPath, nullptr, errorMessage)
                          : std::nullopt;
  if (!stored ||
      stored->snapshotId != snapshot.snapshotId ||
      stored->sourceProjectFilePath != snapshot.sourceProjectFilePath) {
    assignError(errorMessage, QCoreApplication::translate("Workbench", "快照位置或标识不匹配，已拒绝删除。"));
    return false;
  }
  if (!QFile::remove(snapshot.snapshotPath)) {
    assignError(errorMessage, QCoreApplication::translate("Workbench", "无法删除快照文件：%1").arg(snapshot.snapshotPath));
    return false;
  }
  return true;
}

bool RecoveryStore::completeWorkspace(
    const RecoveryWorkspace &workspace, const QString &managedProjectRoot,
    QString *errorMessage) const {
  const QString managedRoot = normalizedAbsolutePath(managedProjectRoot);
  if (!QFileInfo(managedRoot).isDir() ||
      pathInside(workspace.rootPath, managedRoot)) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Managed project root is not independent from "
                               "the recovery workspace."));
    return false;
  }
  const QString copiedState =
      QDir(managedRoot).filePath(QString::fromLatin1(kRecoveryStatePath));
  if (QFileInfo::exists(copiedState) && !QFile::remove(copiedState)) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to remove copied recovery metadata: %1")
                    .arg(copiedState));
    return false;
  }
  return discardWorkspace(workspace, errorMessage);
}

std::optional<ProjectSnapshot> RecoveryStore::createProjectSnapshot(
    const QString &projectFilePath, const QString &projectDataRoot,
    const int maximumSnapshots, QString *errorMessage) const {
  QFile projectFile(projectFilePath);
  if (!projectFile.open(QIODevice::ReadOnly)) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to open project for snapshot: %1")
                    .arg(projectFile.errorString()));
    return std::nullopt;
  }
  return createProjectSnapshot(projectFile.readAll(), projectFilePath,
                               projectDataRoot, maximumSnapshots,
                               errorMessage);
}

std::optional<ProjectSnapshot> RecoveryStore::createProjectSnapshot(
    const QByteArray &projectStateJson,
    const QString &sourceProjectFilePath, const QString &projectDataRoot,
    const int maximumSnapshots, QString *errorMessage) const {
  if (maximumSnapshots < 1) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Snapshot retention must be at least one."));
    return std::nullopt;
  }
  QJsonParseError parseError;
  const QJsonDocument projectDocument =
      QJsonDocument::fromJson(projectStateJson, &parseError);
  if (parseError.error != QJsonParseError::NoError ||
      !projectDocument.isObject()) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to snapshot invalid project JSON: %1")
                    .arg(parseError.errorString()));
    return std::nullopt;
  }

  QString listError;
  QList<ProjectSnapshot> existing =
      projectSnapshots(projectDataRoot, &listError);
  if (!listError.isEmpty()) {
    assignError(errorMessage, listError);
    return std::nullopt;
  }
  if (!existing.isEmpty()) {
    QJsonObject latestProject;
    QString latestError;
    const std::optional<ProjectSnapshot> latest = readProjectSnapshot(
        existing.constFirst().snapshotPath, &latestProject, &latestError);
    QJsonObject currentProject = projectDocument.object();
    // An unchanged project reuses its original snapshot. In particular, never
    // create a retrospective identity for an older snapshot from today's PLY.
    latestProject.remove(snapshotPly::key);
    latestProject.remove(QStringLiteral("updatedUtc"));
    currentProject.remove(QStringLiteral("updatedUtc"));
    if (latest.has_value() && latestProject == currentProject) {
      return latest;
    }
  }
  auto captured = projectDocument.object();
  if (!snapshotPly::capture(captured, projectDataRoot, errorMessage)) return std::nullopt;
  QDateTime createdUtc = QDateTime::currentDateTimeUtc();
  if (!existing.isEmpty() &&
      createdUtc <= existing.constFirst().createdUtc) {
    createdUtc = existing.constFirst().createdUtc.addMSecs(1);
  }

  const QString snapshotId =
      QUuid::createUuid().toString(QUuid::WithoutBraces);
  const QString historyRoot =
      QDir(projectDataRoot)
          .filePath(QString::fromLatin1(kProjectHistoryPath));
  if (!QDir().mkpath(historyRoot) ||
      !safeCatalogChild(projectDataRoot, historyRoot)) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to create project history directory: "
                               "%1")
                    .arg(historyRoot));
    return std::nullopt;
  }
  const QString snapshotPath =
      QDir(historyRoot)
          .filePath(QStringLiteral("%1-%2.snapshot.json")
                        .arg(createdUtc.toString(
                                 QStringLiteral("yyyyMMdd-HHmmsszzz")),
                             snapshotId));
  const QJsonObject envelope{
      {QStringLiteral("schemaVersion"), 1},
      {QStringLiteral("snapshotId"), snapshotId},
      {QStringLiteral("createdUtc"),
       createdUtc.toString(Qt::ISODateWithMs)},
      {QStringLiteral("sourceProjectFilePath"),
       normalizedAbsolutePath(sourceProjectFilePath)},
      {QStringLiteral("project"), captured}};
  QSaveFile snapshotFile(snapshotPath);
  snapshotFile.setDirectWriteFallback(false);
  if (!snapshotFile.open(QIODevice::WriteOnly)) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to create project snapshot: %1")
                    .arg(snapshotFile.errorString()));
    return std::nullopt;
  }
  const QByteArray serialized =
      QJsonDocument(envelope).toJson(QJsonDocument::Indented);
  if (snapshotFile.write(serialized) != serialized.size()) {
    snapshotFile.cancelWriting();
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to write project snapshot: %1")
                    .arg(snapshotFile.errorString()));
    return std::nullopt;
  }
  if (!snapshotFile.commit()) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to commit project snapshot: %1")
                    .arg(snapshotFile.errorString()));
    return std::nullopt;
  }

  const ProjectSnapshot created{
      snapshotId, normalizedAbsolutePath(snapshotPath),
      normalizedAbsolutePath(sourceProjectFilePath), createdUtc};
  existing.prepend(created);
  std::sort(existing.begin(), existing.end(),
            [](const ProjectSnapshot &left, const ProjectSnapshot &right) {
              return left.createdUtc > right.createdUtc;
            });
  for (qsizetype index = maximumSnapshots; index < existing.size();
       ++index) {
    // Pruning is best effort, but requires the same path and identity
    // checks as deletion from the history dialog.
    discardProjectSnapshot(existing.at(index), projectDataRoot, nullptr);
  }
  return created;
}

QList<ProjectSnapshot>
RecoveryStore::projectSnapshots(const QString &projectDataRoot,
                                QString *errorMessage) const {
  if (errorMessage != nullptr) {
    errorMessage->clear();
  }
  QList<ProjectSnapshot> snapshots;
  const QDir history(
      QDir(projectDataRoot)
          .filePath(QString::fromLatin1(kProjectHistoryPath)));
  // Check both components even before history exists: mkpath must not
  // create a history directory through a redirected .gsw parent.
  const QFileInfo parent(QDir(projectDataRoot).filePath(QStringLiteral(".gsw")));
  const QFileInfo directory(history.path());
  for (const QFileInfo &node : {parent, directory}) {
    if (node.isSymLink() || node.isJunction() ||
        (node.exists() && !safeCatalogChild(projectDataRoot, node.filePath()))) {
      assignError(errorMessage,
                  QCoreApplication::translate("Workbench", "Project data contains an unsupported symbolic link: %1")
                      .arg(QDir::toNativeSeparators(node.filePath())));
      return snapshots;
    }
  }
  if (!history.exists()) {
    return snapshots;
  }
  QStringList invalidSnapshots;
  const QFileInfoList files = history.entryInfoList(
      {QStringLiteral("*.snapshot.json")}, QDir::Files | QDir::NoSymLinks,
      QDir::NoSort);
  for (const QFileInfo &file : files) {
    QString readError;
    const std::optional<ProjectSnapshot> snapshot =
        readProjectSnapshot(file.absoluteFilePath(), nullptr, &readError);
    if (snapshot.has_value()) {
      snapshots.append(*snapshot);
    } else {
      invalidSnapshots.append(
          QStringLiteral("%1: %2").arg(file.fileName(), readError));
    }
  }
  std::sort(snapshots.begin(), snapshots.end(),
            [](const ProjectSnapshot &left, const ProjectSnapshot &right) {
              return left.createdUtc > right.createdUtc;
            });
  if (!invalidSnapshots.isEmpty()) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Some project snapshots are invalid:\n%1")
                    .arg(invalidSnapshots.join(QLatin1Char('\n'))));
  }
  return snapshots;
}

bool RecoveryStore::restoreProjectSnapshot(
    const ProjectSnapshot &snapshot, const QString &targetProjectFilePath,
    QString *errorMessage) const {
  QJsonObject project;
  const std::optional<ProjectSnapshot> stored =
      readProjectSnapshot(snapshot.snapshotPath, &project, errorMessage);
  if (!stored.has_value() ||
      stored->snapshotId != snapshot.snapshotId) {
    if (stored.has_value()) {
      assignError(errorMessage,
                  QCoreApplication::translate("Workbench", "Project snapshot identity mismatch."));
    }
    return false;
  }
  const QString target = normalizedAbsolutePath(targetProjectFilePath);
  const auto root = project.value("rootPath").toString();
  const QDir directory = QFileInfo(target).dir();
  const QString dataRoot = root.isEmpty() ? directory.absolutePath() : directory.absoluteFilePath(root);
  if (!snapshotPly::verify(project, dataRoot, errorMessage)) return false;
  project.remove(snapshotPly::key);
  const auto occupied = [&] {
    const QFileInfo entry(target);
    if (!entry.exists() && !entry.isSymbolicLink() && !entry.isJunction()) return false;
    assignError(errorMessage, QCoreApplication::translate("Workbench", "恢复目标已存在，未覆盖文件：%1")
                                  .arg(QDir::toNativeSeparators(target)));
    return true;
  };
  if (occupied()) return false;
  if (!QDir().mkpath(QFileInfo(target).absolutePath())) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to create snapshot restore directory."));
    return false;
  }
  // Restore creates a new project. QSaveFile::commit would replace a file
  // created after the early check; publish a private sibling without overwrite.
  QTemporaryFile output(directory.filePath(QStringLiteral(".gsw-restore-XXXXXX")));
  if (!output.open()) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to create restored project: %1")
                    .arg(output.errorString()));
    return false;
  }
  const QByteArray serialized =
      QJsonDocument(project).toJson(QJsonDocument::Compact);
  if (output.write(serialized) != serialized.size() || !output.flush()) {
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to write restored project: %1")
                    .arg(output.errorString()));
    return false;
  }
  // Preserve QSaveFile's best-effort disk sync before publication.
#ifdef Q_OS_WIN
  if (const int fd = output.handle(); fd >= 0) (void)::_commit(fd);
#elif defined(Q_OS_UNIX)
  if (const int fd = output.handle(); fd >= 0) (void)::fsync(fd);
#endif
  if (!output.rename(target)) {
    if (occupied()) return false;
    assignError(errorMessage,
                QCoreApplication::translate("Workbench", "Unable to commit restored project: %1")
                    .arg(output.errorString()));
    return false;
  }
  output.setAutoRemove(false);
  return true;
}

QByteArray RecoveryStore::projectSnapshotJson(
    const ProjectSnapshot &snapshot, QString *errorMessage) const {
  QJsonObject project;
  const std::optional<ProjectSnapshot> stored =
      readProjectSnapshot(snapshot.snapshotPath, &project, errorMessage);
  if (!stored.has_value() ||
      stored->snapshotId != snapshot.snapshotId) {
    if (stored.has_value()) {
      assignError(errorMessage,
                  QCoreApplication::translate("Workbench", "Project snapshot identity mismatch."));
    }
    return {};
  }
  return QJsonDocument(project).toJson(QJsonDocument::Indented);
}

} // namespace gsw
