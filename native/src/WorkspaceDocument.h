#pragma once

#include "SceneObject.h"
#include "ScenePointEdits.h"
#include "PortableProject.h"
#include "RecoveryStore.h"
#include <QJsonArray>
#include <QJsonObject>

#include <QByteArray>
#include <QHash>
#include <QObject>
#include <QQuaternion>
#include <QString>
#include <QStringList>
#include <QVector3D>
#include <functional>
#include <utility>

namespace gsw {
struct E57Layer;
namespace ptx { struct Layer; }

struct PlyMetadata {
  bool valid = false;
  QString format;
  qint64 vertexCount = 0;
  qint64 faceCount = 0;
  qint64 fileSize = 0;
  QStringList properties;

  [[nodiscard]] bool looksLikeGaussianSplat() const;
  [[nodiscard]] bool looksLikeMesh() const { return faceCount > 0; }
};

struct ImportCleanupOptions {
  bool clearDataset = true;
  bool clearScene = false;
};

struct ImportCleanupResult {
  bool datasetCleared = false;
  bool sceneCleared = false;
  bool managedDatasetRemoved = false;
  QString previousDatasetPath;
  QString previousScenePath;
  QString cleanupPendingPath;
};

struct ReconstructionCleanupResult {
  QStringList removedPaths;
  QString cleanupPendingPath;
};

class WorkspaceDocument final : public QObject {
  Q_OBJECT

public:
  explicit WorkspaceDocument(QObject *parent = nullptr);

  [[nodiscard]] bool hasProject() const;
  [[nodiscard]] bool isUntitled() const;
  [[nodiscard]] bool isModified() const;
  [[nodiscard]] QString projectName() const;
  [[nodiscard]] QString rootPath() const;
  [[nodiscard]] QString projectFilePath() const;
  // Some older releases named a JSON manifest ".gsw". Ordinary Save keeps
  // that already-published document working; explicit Save As is conversion.
  [[nodiscard]] bool keepsLegacyGswOnSave() const;
  [[nodiscard]] const std::optional<RecoveryWorkspace> &packageSession() const { return mPackageSession; }
  [[nodiscard]] bool ownsPackageSession(const RecoveryWorkspace &s) const {
    return mPackageLease && mPackageSession && s.sessionId==mPackageSession->sessionId && s.rootPath==mPackageSession->rootPath;
  }
  [[nodiscard]] QString workingManifestPath() const;
  void setPackageProgress(portable::Progress progress) { mPackageProgress=std::move(progress); }
  bool restorePackageSession(const RecoveryWorkspace &session, QString *errorMessage = nullptr);
  bool reloadWorkingState(QString *errorMessage = nullptr);
  bool restorePackageSnapshot(const QByteArray &snapshot, QString *errorMessage = nullptr);
  [[nodiscard]] QString datasetPath() const;
  [[nodiscard]] QString cameraDatasetPath() const;
  [[nodiscard]] QString cameraDatasetIdentity() const;
  [[nodiscard]] QString cameraPosePolicy() const;
  [[nodiscard]] QJsonObject cameraDatasetInfo() const;
  // Presentation-only project data. An absent optional field stays absent;
  // valid partial objects are retained without silently writing defaults.
  [[nodiscard]] QJsonObject viewportGridSettings() const;
  bool setViewportGridSettings(const QJsonObject &settings,
                                QString *errorMessage = nullptr);
  // Paths are portable workspace-relative directories; availability is
  // evaluated when read and never replaces the durable source records.
  [[nodiscard]] QJsonArray workflowArtifacts() const;
  bool addWorkflowArtifact(const QString &kind, const QString &path,
                           QString *errorMessage = nullptr);
  [[nodiscard]] QString scenePath() const;
  [[nodiscard]] QVector3D sceneTranslation() const;
  [[nodiscard]] QQuaternion sceneRotation() const;
  [[nodiscard]] QVector3D sceneScale() const;
  [[nodiscard]] qint64 imageCount() const;
  [[nodiscard]] PlyMetadata sceneMetadata() const;
  [[nodiscard]] QList<SceneObject> sceneObjects() const;
  [[nodiscard]] QString activeSceneId() const { return mActiveSceneId; }
  [[nodiscard]] QJsonObject sceneCollectionJson(const QString &rootPath = {}) const;
  bool restoreSceneCollection(const QJsonObject &state, QString *error = nullptr);
  bool saveWithScenePointEdits(const QList<ScenePointEditSnapshot> &snapshots,
                               const std::function<bool()> &write, QString *error = nullptr);
  [[nodiscard]] bool hasSavedPointEdits() const;
  // A selector for the published package, never a path or an instruction to save.
  [[nodiscard]] QString savedTextLayerReference(const QString &viewId, const QString &source,
                                                const QBitArray &deleted) const;
  bool addScenePath(const QString &path, QString *errorMessage = nullptr,
                    bool activateNew = true);
  bool adoptE57Stations(const QList<E57Layer> &layers, bool append, bool activateNew,
                        QString *errorMessage = nullptr);
  bool adoptPtxStations(const QList<ptx::Layer> &layers, bool append, bool activateNew,
                        QString *errorMessage = nullptr);
  bool adoptTextPointCloud(const QString &path, const QJsonObject &attributes, bool append,
                          bool activateNew, QString *errorMessage=nullptr);
  bool adoptLasPointCloud(const QString &path,const QJsonObject &attributes,bool append,bool activateNew,QString *errorMessage=nullptr);
  // Source-unit translations by tile. A rotated or scaled parent requires
  // explicit translations because every new layer has a different pivot.
  bool appendSourceCrop(const QString &parentId, QList<SceneObject> layers, bool activateNew,
                        QString *errorMessage, const QList<QVector3D> &tileTranslations = {});
  bool setPointIntensityView(const QString &id, bool enabled);
  // A generation result owns a stable object slot, independent of selection.
  bool publishGeneratedScene(const QString &path, const QString &resultSceneId,
                             QString *errorMessage = nullptr);
  bool activateSceneObject(const QString &id);
  bool removeSceneObjects(const QStringList &ids, QString *error = nullptr);
  bool setSceneObjectVisibility(const QStringList &ids, bool visible);
  bool isolateSceneObjects(const QStringList &ids);
  bool setSceneObjectTransforms(const QList<SceneObject> &objects,
                                QString *errorMessage = nullptr);
  [[nodiscard]] bool hasPendingDataMigration() const;
  [[nodiscard]] bool isDatasetManaged() const;
  [[nodiscard]] bool hasManagedReconstructionData() const;

  bool create(const QString &rootPath, QString *errorMessage = nullptr);
  bool createUntitled(const QString &workingRoot,
                      const QString &displayName = {},
                      QString *errorMessage = nullptr);
  bool load(const QString &filePath, QString *errorMessage = nullptr);
  bool save(const QString &filePath = {}, QString *errorMessage = nullptr);
  bool saveManifest(const QString &filePath = {},
                    QString *errorMessage = nullptr);
  bool finalizeDataMigration(QString *errorMessage = nullptr);
  [[nodiscard]] QByteArray recoveryManifestJson() const;
  bool setDatasetPath(const QString &path, QString *errorMessage = nullptr);
  // Adopt only a freshly created known-camera version whose worker-bound
  // manifest, cached summary and current initializer bytes still agree.
  bool setVerifiedCameraDatasetPath(const QString &path, const QJsonObject &expectedSummary,
                                   QString *errorMessage = nullptr);
  bool setScenePath(const QString &path, QString *errorMessage = nullptr);
  bool setSceneTranslation(const QVector3D &translation,
                           QString *errorMessage = nullptr);
  bool setSceneTransform(const QVector3D &translation,
                         const QQuaternion &rotation,
                         QString *errorMessage = nullptr);
  bool setSceneTransform(const QVector3D &translation,
                         const QQuaternion &rotation,
                         const QVector3D &scale,
                         QString *errorMessage = nullptr);
  bool clearImportedData(const ImportCleanupOptions &options,
                         ImportCleanupResult *result = nullptr,
                         QString *errorMessage = nullptr);
  bool clearReconstructionData(ReconstructionCleanupResult *result = nullptr,
                               QString *errorMessage = nullptr);

  static PlyMetadata inspectPly(const QString &filePath,
                                QString *errorMessage = nullptr);
  // Check the record layout once before asking to discard edits. Preparing
  // reads only the source file and can run on a worker thread.
  class PreparedPly {
    friend class WorkspaceDocument;
    QString path, canonicalPath;
    qint64 modified = 0;
    PlyMetadata metadata;
    QJsonObject station;
  public:
    [[nodiscard]] bool valid() const { return metadata.valid; }
  };
  static PreparedPly preparePly(const QString &path, QString *error,
                                const std::function<void()> &poll = {});
  bool adoptPly(const PreparedPly &source, bool append, bool activateNew, QString *error,
                const std::function<bool()> &beforeReplace = {});
  static PlyMetadata inspectPlyForImport(const QString &filePath,
                                         QString *errorMessage = nullptr);
  static qint64 countDatasetImages(const QString &directoryPath);
  static QString projectDataRootForFile(const QString &projectFilePath);

signals:
  void changed();
  void modifiedChanged(bool modified);
  void viewportGridSettingsChanged();

private:
  void publishImportedLayers(const QList<SceneObject> &additions,const PlyMetadata &firstMetadata,
                             bool append,bool activateNew);
  bool applyManifest(const QJsonObject &state, const QString &filePath,
                     const std::optional<RecoveryWorkspace> &session, const QString &publicPath,
                     bool recovered, QString *error);
  bool savePackage(const QString &file, QString *error);
  bool stageScenePointEdits(const QList<ScenePointEditSnapshot> &snapshots, QString *error);
  void applySceneCollection(const QJsonObject &state, const QHash<QString, QBitArray> &masks);
  void setModified(bool modified);
  QString resolvePortablePath(const QString &storedPath) const;
  void storeActiveScene();

  QString mProjectName;
  QString mRootPath;
  QString mProjectFilePath;
  std::optional<RecoveryWorkspace> mPackageSession;
  std::shared_ptr<QLockFile> mPackageLease;
  QString mPackageRevision;
  portable::Progress mPackageProgress;
  QString mDatasetPath;
  QJsonObject mCameraDatasetInfo;
  QJsonObject mViewportGridSettings;
  bool mHasViewportGridSettings = false;
  QJsonArray mWorkflowArtifacts;
  QString mScenePath;
  QList<SceneObject> mSceneObjects;
  QString mActiveSceneId;
  QVector3D mSceneTranslation;
  QQuaternion mSceneRotation;
  QVector3D mSceneScale = QVector3D(1.0F, 1.0F, 1.0F);
  QString mPendingDataRoot;
  qint64 mImageCount = 0;
  PlyMetadata mSceneMetadata;
  bool mModified = false;
};

} // namespace gsw
