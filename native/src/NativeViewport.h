#pragma once

#include "ReferenceAxisGeometry.h"

#include "CameraTrajectory.h"
#include "CameraPhotoIO.h"
#include "FrameRateCounter.h"
#include "GaussianDepthSorter.h"
#include "GaussianGpuBuffer.h"
#include "ModelInteraction.h"
#include "NavigationGizmo.h"
#include "PlyPointCloudLoader.h"
#include "SceneEditModel.h"
#include "ScreenSpaceSelection.h"
#include "TrainingGpuPreviewBuffer.h"
#include "TransformGizmo.h"
#include "SceneObject.h"
#include "ScenePointEdits.h"
#include "ModelExport.h"
#include "ModelCollectionExport.h"
#include "ResourceBudget.h"
#include "ViewportGridSettings.h"
#include "UiPaintObservation.h"
#include "UiOverlayRaster.h"
#include <memory>

#include <QImage>
#include <QColor>
#include <QJsonObject>
#include <QLineF>
#include <QElapsedTimer>
#include <QFont>
#include <QMatrix4x4>
#include <QOpenGLBuffer>
#include <QOpenGLExtraFunctions>
#include <QOpenGLVertexArrayObject>
#include <QOpenGLWidget>
#include <QPoint>
#include <QPointF>
#include <QPolygonF>
#include <QTransform>
#include <QPointer>
#include <QQuaternion>
#include <QRectF>
#include <QSet>
#include <QString>
#include <QVector2D>
#include <QVector3D>

#include <array>
#include <atomic>
#include <optional>

class QMouseEvent;
class QPainter;
class QOpenGLShaderProgram;
class QEnterEvent;
class QEvent;
class QKeyEvent;
class QWheelEvent;
class QTimer;
class QShowEvent;
class QHideEvent;
class QLabel;
class QToolButton;
class QFileSystemWatcher;

namespace gsw {

class RenderFrameDiagnostics;
enum class ReferenceGridPlane;
struct ReferenceGridScale;

// A task-owned observation outlives the worker while its scene is retained.
// It must never acquire a dataset from the currently selected reference model.
struct TrainingPreviewPhotoScope final {
  QString projectRoot;
  QString datasetPath;
  QString outputRoot;
  QString runId;
  QString cameraDatasetIdentity;
};

class NativeViewport final : public QOpenGLWidget,
                             protected QOpenGLExtraFunctions {
  Q_OBJECT
  friend bool runCoordinateSceneSmokeTest(NativeViewport &viewport);

public:
  enum class InteractionMode {
    Inspect,
    Move,
    Rotate,
    Scale,
    Select,
    Rectangle,
    Lasso,
    Brush,
    Crop
  };
  Q_ENUM(InteractionMode)

  enum class RenderMode { Points, Mesh, Gaussians };
  Q_ENUM(RenderMode)

  enum class ReferencePlaneMode { ModelBase, WorldZero };
  Q_ENUM(ReferencePlaneMode)

  explicit NativeViewport(QWidget *parent = nullptr);
  ~NativeViewport() override;
  [[nodiscard]] ResourceBudgetPolicy resourceBudgetPolicy() const;
  void setResourceBudgetPolicy(const ResourceBudgetPolicy &policy);
  [[nodiscard]] ResourceBudgetStatus resourceBudgetStatus() const;
  [[nodiscard]] GaussianMemory gaussianMemory() const;

  void setProjectLabel(const QString &label);
  void setScene(const QString &scenePath, qint64 gaussianCount);
  void beginProcessingPreview(const TrainingPreviewPhotoScope &photoScope = {});
  void setProcessingStage(const QString &stage, int iteration = -1, int total = -1,
                          int progress = -1);
  void finishProcessingPreview(bool succeeded, bool cancelled, bool paused = false);
  void clearProcessingPreview();
  // After a successful new/open/recovery transition and document sync only.
  void resetProjectSession();
  void setPreviewScene(const QString &path, qint64 count, const ObservationFileIntegrity &integrity = {});
  void setProcessingPreviewVisible(bool visible);
  void setProcessingPreviewPaused(bool paused);
  void setLichtFeldTrainingPreviewEnabled(bool enabled);
  [[nodiscard]] bool processingPreviewPaused() const { return mProcessingPreviewPaused; }
  [[nodiscard]] bool processingPreviewVisible() const { return mProcessingPreviewVisible; }
  [[nodiscard]] bool hasProcessingPreview() const { return mProcessingScene && mProcessingHasFrame; }
  [[nodiscard]] bool displayingProcessingPreview() const { return mScene == mProcessingScene; }
  [[nodiscard]] TrainingPreviewPhotoScope trainingPreviewPhotoScope() const;
  [[nodiscard]] QString processingPreviewLabel() const;
  [[nodiscard]] QString processingPreviewDetail() const;
  void setSceneObjects(const QList<SceneObject> &objects, const QString &activeId);
  bool activateSceneObject(const QString &id);
  bool setSceneSelection(const QStringList &ids, const QString &activeId = {});
  void selectAllModels();
  [[nodiscard]] QStringList selectedSceneIds() const;
  [[nodiscard]] qsizetype selectedModelCount() const { return mSelectedSceneIds.size(); }
  [[nodiscard]] QString activeSceneId() const {
    return mScene == mProcessingScene && mProcessingReferenceScene
        ? mProcessingReferenceScene->id : mScene->id;
  }
  [[nodiscard]] qsizetype sceneObjectCount() const { return mSceneStates.size(); }
  [[nodiscard]] bool sceneObjectVisible(const QString &id) const;
  [[nodiscard]] qsizetype visibleSceneObjectCount() const;
  void setShowCameras(bool enabled);
  void setShowCameraFrustums(bool enabled);
  void setShowCameraRecordOrder(bool enabled);
  void setShowCameraPhotos(bool enabled);
  void setShowCameraLabels(bool enabled);
  void setShowCalibratedPhoto(bool enabled);
  // Registered places the intact sensor plane in the scene. Only Surface
  // and Strict sample reconstruction depth; Whole is the fixed 2D viewer.
  enum class PhotoMode { Registered, Whole, Strict, Surface, Sheet, DepthOnly };
  void setPhotoMode(PhotoMode mode);
  enum class PhotoNavigation { Viewport, Object, Terrain, Upright };
  void setPhotoNavigation(PhotoNavigation mode);
  void setCalibratedPhotoInFront(bool enabled);
  void setCalibratedPhotoLocked(bool locked);
  void setCalibratedPhotoOpacity(int percent);
  [[nodiscard]] int calibratedPhotoOpacity() const { return mCalibratedPhotoOpacity; }
  void setCameraPhotoDataset(const QString &root, const QString &inputIdentity);
  void setCameraPhotoReview(const QJsonObject &report, const QString &taskCameraIdentity = {});
  [[nodiscard]] QString cameraInputDataIdentity() const;
  [[nodiscard]] QString cameraPhotoName(qsizetype index) const;
  [[nodiscard]] QString cameraPhotoViewId(qsizetype index) const;
  [[nodiscard]] CameraPhotoReference cameraPhotoReference(qsizetype index) const;
  [[nodiscard]] bool highlightCameraPhoto(qsizetype index);
  void setInteractionMode(InteractionMode mode);
  void setEditToolsLocked(bool locked);
  [[nodiscard]] bool editToolsLocked() const { return mEditToolsLocked; }
  void setShowObservationTrackball(bool visible);
  [[nodiscard]] bool observationTrackballVisible() const;
  void setTightSelectionBounds(bool enabled);
  void setZoomToCursorEnabled(bool enabled) { mZoomToCursorEnabled = enabled; }
  [[nodiscard]] bool zoomToCursorEnabled() const { return mZoomToCursorEnabled; }
  [[nodiscard]] bool centerObservationAt(const QPointF &position);
  void selectModel();
  [[nodiscard]] bool focusModel();
  void selectModelForMove();
  void selectModelForRotate();
  void selectModelForScale();
  void setModelGizmoMode(TransformGizmoMode mode);
  void setModelTransform(const QVector3D &translation,
                         const QQuaternion &rotation,
                         const QVector3D &scale =
                             QVector3D(1.0F, 1.0F, 1.0F));
  void setModelTranslation(const QVector3D &translation);
  void setRenderMode(RenderMode mode);
  void setReferencePlaneMode(ReferencePlaneMode mode);
  void setVisibleOnlySelection(bool enabled);
  void setBrushRadius(int pixels);
  void setAxisView(NavigationAxis axis);
  void resetCamera();
  void clearSelection();
  void invertSelection();
  void deleteSelection();
  void undoEdit();
  void redoEdit();
  enum class EditKind { DeletePoints, SavedDeletion, Move, Rotate, Scale };
  struct EditSummary {
    EditKind kind = EditKind::Move;
    QStringList models;
    qsizetype points = 0;
    bool available = false;
    bool operator==(const EditSummary &) const = default;
  };
  [[nodiscard]] QList<EditSummary> editHistory() const;
  [[nodiscard]] qsizetype editHistoryPosition() const { return mEditCursor; }
  bool goToEdit(qsizetype position);
  [[nodiscard]] bool hasInactiveSceneEdits() const;
  void setTrainingGpuPreviewDescriptor(
      const TrainingGpuPreviewDescriptor &descriptor);
  void stopTrainingGpuPreview();

  [[nodiscard]] bool saveCroppedScene(const QString &filePath,
                                      QString *errorMessage = nullptr);
  [[nodiscard]] ModelExportOptions modelExportOptions() const;
  [[nodiscard]] QList<ModelCollectionLayer> modelCollectionLayers() const;
  [[nodiscard]] QList<ScenePointEditSnapshot> projectPointEditSnapshots() const;
  void markProjectPointEditsSaved(const QList<SceneObject> &objects);
  [[nodiscard]] bool canOpenModelExport() const;
  [[nodiscard]] bool sourceHasGaussianAttributes() const { return mScene->mHasGaussianAttributes; }
  [[nodiscard]] bool sourceHasSurfelAttributes() const { return mScene->mHasSurfelAttributes; }
  [[nodiscard]] bool hasUnsavedSceneEdits() const;
  void discardSceneEdits();
  [[nodiscard]] bool hasEditableScene() const;
  [[nodiscard]] bool gaussianRenderingAvailable() const;
  [[nodiscard]] bool indexedGaussianRendering() const { return mScene->indexedGaussians; }
  [[nodiscard]] quint64 gaussianAttributeUploads() const { return mScene->gaussianGpu.attributeUploads(); }
  [[nodiscard]] quint64 gaussianOrderUploads() const { return mScene->gaussianGpu.orderUploads(); }
  [[nodiscard]] quint64 gaussianShUploads() const { return mScene->gaussianGpu.shUploads(); }
  [[nodiscard]] QVector<quint32> gaussianRenderedSourceIndices() const {
    return mScene->gaussianGpu.renderedSourceIndices(mScene->indexedGaussians);
  }
  [[nodiscard]] int maximumShDegree() const { return mMaximumShDegree; }
  [[nodiscard]] int sourceShDegree() const { return mScene->mSphericalHarmonics.degree; }
  [[nodiscard]] int effectiveShDegree() const;
  void setMaximumShDegree(int degree);
  [[nodiscard]] qsizetype renderedPointCount() const { return mScene->mRenderedPointCount; }
  [[nodiscard]] bool meshRenderingAvailable() const;
  [[nodiscard]] bool meshPagingSettled() const;
  [[nodiscard]] bool pointPagingSettled() const;
  // The last color pass, not requested/prefetched nodes. These are display
  // diagnostics, never candidate input for a source-record edit.
  [[nodiscard]] QSet<int> displayedPointPages() const {return mScene->mDisplayedPointPages;}
  [[nodiscard]] qint64 displayedPointSampleCount() const {
    if(!mScene->visible)return 0;
    qint64 n=mScene->mRenderedPointCount;for(int id:mScene->mDisplayedPointPages)
      if(id>=0&&id<mScene->mPointCache.nodes.size())n+=mScene->mPointCache.nodes[id].pointCount;
    return n;
  }
  [[nodiscard]] qsizetype residentPointCount() const {
    return mScene->mUploadedFullResolutionPointCount;
  }
  [[nodiscard]] qsizetype residentMeshTriangleCount() const {
    return mScene->mUploadedFullResolutionMeshTriangleCount;
  }
  [[nodiscard]] bool meshTextureAvailable() const {
    return mScene->mMeshTextureReady;
  }
  [[nodiscard]] bool camerasAvailable() const;
  [[nodiscard]] qsizetype cameraCount() const;
  [[nodiscard]] QString cameraTrajectoryError() const {
    return mScene->mCameraTrajectory.error();
  }
  [[nodiscard]] bool setSourceCameraView(qsizetype index);
  [[nodiscard]] bool setReconstructionReviewData(const QJsonObject &report);
  bool focusReviewRegion(const QJsonObject &region);
  [[nodiscard]] bool setReviewCameraView(const QString &rowId);
  void beginReviewNavigation();
  void restoreSourceCameraView();
  [[nodiscard]] float perspectiveFovDegrees() const { return mPerspectiveFovDegrees; }
  [[nodiscard]] RenderMode renderMode() const { return mScene->mRenderMode; }
  [[nodiscard]] ReferencePlaneMode referencePlaneMode() const {
    return mReferencePlaneMode;
  }
  [[nodiscard]] const SceneCoordinateInfo &sceneCoordinates() const {
    return mScene->mSceneCoordinates;
  }
  [[nodiscard]] QString scenePath() const { return mScene->mScenePath; }
  [[nodiscard]] std::array<qint64,2> loadedSourceRevision() const {return {mScene->metadataSourceSize,mScene->metadataSourceModified};}
  void previewSourceCrop(const std::array<double,3> &low,const std::array<double,3> &high,const std::array<int,3> &cells){
    mCropLow=low;mCropHigh=high;mCropCells=cells;mCropPreviewSource=scenePath();update();
  }
  void clearSourceCropPreview(){mCropPreviewSource.clear();update();}
  [[nodiscard]] QVector3D modelTranslation() const {
    return mScene->mModelTranslation;
  }
  [[nodiscard]] QQuaternion modelRotation() const { return mScene->mModelRotation; }
  [[nodiscard]] QVector3D modelScale() const { return mScene->mModelScale; }
  [[nodiscard]] TransformGizmoMode modelGizmoMode() const {
    return mTransformGizmoMode;
  }
  [[nodiscard]] bool modelGizmoOrientationLocked() const {
    if (mSelectedSceneIds.size() > 1) return mTransformGizmoMode == TransformGizmoMode::Scale;
    return transformOrientationLocked(mTransformGizmoMode);
  }
  [[nodiscard]] bool modelGizmoUsesLocalOrientation() const {
    if (mSelectedSceneIds.size() > 1) return mTransformGizmoLocal;
    return transformUsesLocalOrientation(mTransformGizmoMode,
                                         mTransformGizmoLocal);
  }
  [[nodiscard]] bool modelTransformActive() const {
    return mModelDragActive;
  }
  [[nodiscard]] bool modelSelected() const { return mModelSelected; }
  [[nodiscard]] QRectF selectionHintBounds() const;
  [[nodiscard]] quint64 renderedFrameSerial() const {
    return mRenderedFrameSerial;
  }
  // Explicit remote QA only; does not request frames or change presentation.
  void setUiPaintObservationEnabled(bool enabled) {
    mUiPaintObservation = {};
    mUiPaintObservation.enabled = enabled;
  }
  [[nodiscard]] const UiPaintObservation &uiPaintObservation() const {
    return mUiPaintObservation;
  }
  void setUiRasterTraceEnabled(bool enabled) {
    mUiRasterTraceEnabled = enabled;
    mNavigationCoverage.setTraceEnabled(enabled);
    mTransformCoverage.setTraceEnabled(enabled);
  }
  void setUiRasterGrayscaleTextProbe(bool enabled) {
    mNavigationCoverage.setGrayscaleTextProbe(enabled);
    mTransformCoverage.setGrayscaleTextProbe(enabled);
  }
  [[nodiscard]] QVector3D viewTarget() const { return mTarget; }
  [[nodiscard]] float viewDistance() const { return mDistance; }
  [[nodiscard]] OrbitAngles viewOrbitAngles() const {
    return {mYawDegrees, mPitchDegrees, mRollDegrees};
  }
  [[nodiscard]] bool orthographicProjection() const { return mOrthographic; }
  [[nodiscard]] bool selectableModelAvailable() const;
  [[nodiscard]] bool exportableModelAvailable() const;
  [[nodiscard]] bool visibleModelAvailable() const;
  [[nodiscard]] double referencePlaneElevation() const;
  [[nodiscard]] QString referencePlaneDescription() const;
  [[nodiscard]] SceneCoordinateInfo sceneReferenceCoordinates() const;
  [[nodiscard]] double sourceToSceneUnitScale() const;
  [[nodiscard]] QString viewportStatusText() const;
  [[nodiscard]] QString viewportPerformanceText() const;
  [[nodiscard]] QString viewportDetailsText() const;
  void setShowFrameRate(bool visible);
  [[nodiscard]] std::size_t presentedFrameIntervalCount() const {
    return mFrameRateCounter.sampleCount();
  }
  [[nodiscard]] ViewportGridSettings viewportGridSettings() const { return mViewportGridSettings; }
  bool setViewportGridSettings(const ViewportGridSettings &settings, QString *error = nullptr);
  bool validateViewportGridSettingsForDisplay(const ViewportGridSettings &settings,
                                             QString *error = nullptr) const;
  [[nodiscard]] QString sceneCoordinateSummary() const;
  [[nodiscard]] QString sceneCoordinateDetail() const;
  void refreshActiveSceneMetadata();
  [[nodiscard]] bool infiniteGridRenderingAvailable() const;
  [[nodiscard]] bool startupBaseRenderingAvailable() const;
  [[nodiscard]] TrainingGpuPreviewCapability
  trainingGpuPreviewCapability() const {
    return mTrainingGpuPreviewCapability;
  }
  [[nodiscard]] bool trainingGpuPreviewActive() const {
    return mTrainingGpuPreview.attached();
  }
  [[nodiscard]] static QVector3D referenceGridOrigin() {
    return QVector3D(0.0F, 0.0F, 0.0F);
  }

signals:
  void viewportPresentationChanged();
  void calibratedPhotoLockChanged(bool locked);
  void viewportDetailsRequested();
  void processingPreviewChanged();
  void processingPreviewPausedChanged(bool paused);
  void resourceBudgetStatusChanged();
  void sceneSelectionChanged(const QStringList &ids, const QString &activeId);
  void sceneTransformsCommitted(const QList<SceneObject> &objects);
  void activeSceneObjectChanged(const QString &id);
  void frameMetricsChanged(double framesPerSecond,
                           double averageFrameMilliseconds);
  void sceneLoadStarted(const QString &scenePath);
  void sceneLoaded(qint64 sourceVertexCount, qsizetype previewVertexCount,
                   qint64 sourceFaceCount, qsizetype previewTriangleCount);
  void sceneLoadFailed(const QString &scenePath, const QString &message);
  void editStateChanged(qsizetype selectedCount, qsizetype deletedCount,
                        bool canUndo, bool canRedo, bool sceneReady,
                        bool hasUnsavedChanges);
  void selectionBusyChanged(bool busy);
  void editHistoryNavigated(qsizetype from, qsizetype to);
  void gaussianRenderingAvailabilityChanged(bool available);
  void meshRenderingAvailabilityChanged(bool available);
  void renderModeChanged(gsw::NativeViewport::RenderMode mode);
  void sceneCoordinatesChanged();
  void sceneCoordinateRelationshipChanged();
  void referencePlaneModeChanged(
      gsw::NativeViewport::ReferencePlaneMode mode);
  void cameraTrajectoryChanged(qsizetype cameraCount,
                               qsizetype invalidCameraCount,
                               bool displayDecimated, const QString &sourcePath,
                               const QString &error);
  void cameraPhotoContextChanged();
  void overlayPhotoPresented(qsizetype index);
  void cameraCardActivated(qsizetype index, bool openPhoto);
  void trainingGpuPreviewStateChanged(bool active, const QString &mode,
                                      const QString &detail);
  void interactionModeChanged(gsw::NativeViewport::InteractionMode mode);
  void editToolsLockedChanged(bool locked);
  void modelInteractionStateChanged(bool available, bool selected,
                                    bool canUndo, bool canRedo,
                                    const QVector3D &translation,
                                    const QQuaternion &rotation,
                                    const QVector3D &scale);
  void modelTransformCommitted(const QVector3D &translation,
                               const QQuaternion &rotation,
                               const QVector3D &scale);

protected:
  void initializeGL() override;
  void resizeGL(int width, int height) override;
  void paintGL() override;
  void changeEvent(QEvent *event) override;
  bool eventFilter(QObject *watched, QEvent *event) override;
  void showEvent(QShowEvent *event) override;
  void hideEvent(QHideEvent *event) override;
  void enterEvent(QEnterEvent *event) override;
  void leaveEvent(QEvent *event) override;
  void mousePressEvent(QMouseEvent *event) override;
  void mouseDoubleClickEvent(QMouseEvent *event) override;
  void mouseMoveEvent(QMouseEvent *event) override;
  void mouseReleaseEvent(QMouseEvent *event) override;
  void wheelEvent(QWheelEvent *event) override;
  void keyPressEvent(QKeyEvent *event) override;
  void keyReleaseEvent(QKeyEvent *event) override;

private:
  friend bool runLiveTrainingSmokeTest(NativeViewport &viewport, const QString &configPath);
  [[nodiscard]] QVector<QVector3D> displayedBoundsCorners() const;
  [[nodiscard]] QVector<QVector3D> selectionBoundsCorners() const;
  [[nodiscard]] QVector3D selectionPivot() const;
  [[nodiscard]] QList<SceneObject> selectedTransforms() const;
  void applySceneTransforms(const QList<SceneObject> &objects, bool notify);
  void notifySceneSelection();
  void applyGroupTransform(const QVector3D &translation, const QQuaternion &rotation,
                           float factor);
  struct SceneState;
  struct EditCommand {
    EditSummary summary;
    QList<SceneObject> before;
    QList<SceneObject> after;
    std::weak_ptr<SceneState> layer;
    SceneEditModel::Deletion deletion;
  };
  QSet<QString> mSelectedSceneIds;
  QString mCropPreviewSource;
  std::array<double,3> mCropLow{},mCropHigh{};
  std::array<int,3> mCropCells{1,1,1};
  QList<SceneObject> mTransformDragBefore;
  QList<EditCommand> mEditHistory;
  qsizetype mEditCursor = 0;
  bool mApplyingHistory = false;
  QVector3D mGroupPivot;
  QVector3D mGroupPreviewPivot;
  float mGroupGizmoRadius = 1.0F;
  struct FullResolutionGpuChunk {
    int nodeId = -1;
    GLuint vertexArray = 0;
    GLuint buffer = 0;
    GLsizei pointCount = 0;
    qsizetype byteCount = 0;
    quint64 lastUsedFrame = 0;
    QVector3D boundsMinimum;
    QVector3D boundsMaximum;
  };

  struct FullResolutionMeshGpuChunk {
    int nodeId = -1;
    GLuint vertexArray = 0;
    GLuint vertexBuffer = 0;
    GLuint indexBuffer = 0;
    GLsizei indexCount = 0;
    qsizetype byteCount = 0;
    quint64 lastUsedFrame = 0;
    QVector3D boundsMinimum;
    QVector3D boundsMaximum;
  };

  struct PointCacheReadBatch final {
    int generation = 0;
    quint64 cacheEpoch = 0;
    QVector<int> nodeIds;
    QHash<int, std::shared_ptr<ResourceReservation>> reservations;
  };

  struct SceneState final {
    struct Bounds {
      QVector3D minimum;
      QVector3D maximum;
      [[nodiscard]] QVector3D center() const { return (minimum + maximum) * 0.5F; }
    };
    // Display/edit bounds only. mSceneCenter and mSceneCoordinates remain
    // the original transform, registration, grid and export reference.
    std::optional<Bounds> retainedBounds;
    std::optional<Bounds> tightOutline;
    void refreshRetainedBounds();
    [[nodiscard]] Bounds selectionOutline(bool tight);
    [[nodiscard]] bool emptyAfterTrim() const {
      return mEditModel.deletedCount() > 0 && !retainedBounds;
    }
    [[nodiscard]] Bounds localBounds() const;
    [[nodiscard]] float editRadius() const;
    QString id;
    bool visible = true;
    bool e57IntensityView = false;
    QVector3D sourceTranslation;
    bool buffersInitialized = false;
    bool processingGpuSuspended = false;
    bool processingMeshNeedsReload = false;
    QVector3D sortedForward;
    bool sortDirectionValid = false;
    GaussianDepthSorter depthSorter;
    GaussianGpuBuffer gaussianGpu;
    GaussianShData mSphericalHarmonics;
    bool indexedGaussians = false;
    QString mScenePath;
    QString mRequestedScenePath;
    QString mSceneLoadMessage;
    qint64 mGaussianCount = 0;
    qint64 mSourceVertexCount = 0;
    qint64 mSourceFaceCount = 0;
    qsizetype mPreviewPointCount = 0;
    qsizetype mPreviewTriangleCount = 0;
    qsizetype mRenderedPointCount = 0;
    qsizetype mFullResolutionPointCount = 0;
    qsizetype mUploadedFullResolutionPointCount = 0;
    qsizetype mFullResolutionMeshTriangleCount = 0;
    qsizetype mUploadedFullResolutionMeshTriangleCount = 0;
    qsizetype mDrawnFullResolutionMeshTriangleCount = 0;
    qsizetype mRenderedMeshIndexCount = 0;
    bool mSelectionBusy = false;
    bool mHasGaussianAttributes = false;
    bool mHasSurfelAttributes = false;
    QualityMipModelContract mQualityMip;
    bool mHasMesh = false;
    bool mPreviewOnlyScene = false;
    bool mProgressiveUploadActive = false;
    bool mFullResolutionPointClearPending = false;
    bool mFullResolutionMeshClearPending = false;
    int mSceneGeneration = 0;
    bool previewLoadBusy = false;
    bool previewLoadFailed = false;
    QString queuedPreviewPath;
    ObservationFileIntegrity queuedPreviewIntegrity;
    ObservationFileIntegrity requestedPreviewIntegrity;
    qint64 queuedPreviewCount = 0;
    qint64 requestedPreviewCount = 0;
    int mCameraTrajectoryGeneration = 0;
    int mPublishedCameraTrajectoryRevision = 0;
    int mOrbitRigRevision = -1;
    QVector3D mOrbitRigUp{0,0,1};
    TrainingPreviewPhotoScope trainingPreviewPhotoScope;
    int mMetadataGeneration = 0;
    qint64 metadataSourceSize = -1;
    qint64 metadataSourceModified = -1;
    RenderMode mRenderMode = RenderMode::Points;
    SceneCoordinateInfo mSceneCoordinates;
    // Transient point observations share a source frame, but not bounds or
    // necessarily the same numerical display shift. Never persist this datum.
    struct SparseGridAnchor {
      SceneCoordinate3D origin;
      SceneCoordinate3D minimum;
    };
    std::optional<SparseGridAnchor> sparseGridAnchor;
    QVector3D mSceneCenter = QVector3D(0.0F, 0.0F, 0.0F);
    QVector3D mModelTranslation = QVector3D(0.0F, 0.0F, 0.0F);
    QQuaternion mModelRotation;
    QVector3D mModelScale = QVector3D(1.0F, 1.0F, 1.0F);
    float mSceneRadius = 4.0F;
    QVector<PointPosition> mSourcePositions;
    QVector<PointCloudVertex> mPreviewVertices;
    QVector<PointCloudVertex> mPendingVertices;
    PointCloudCacheIndex mPointCache;
    QSet<int> mDesiredPointCacheNodes;
    QSet<int> mDisplayedPointPages;
    QHash<int, std::weak_ptr<const PointCacheReadBatch>> mPointCacheReadsInFlight;
    std::array<std::weak_ptr<const PointCacheReadBatch>, 2> mPointCacheReadLanes;
    quint64 mPointCacheReadEpoch = 0;
    [[nodiscard]] bool pointReadsActive() const {
      for (const auto &lane : mPointCacheReadLanes) {
        if (!lane.expired()) return true;
      }
      return false;
    }
    QSet<int> mPointCacheFailedNodes;
    QVector<PointCloudCachePage> mPendingPointCachePages;
    QVector<FullResolutionGpuChunk> mFullResolutionPointGpuChunks;
    qsizetype mPointCacheResidentBytes = 0;
    quint64 mPointCacheFrameSerial = 0;
    QString mPointCacheError;
    MeshCacheIndex mMeshCache;
    QSet<int> mDesiredMeshCacheNodes;
    // A retired read may finish after the same node ID has been requested again.
    QHash<int, std::weak_ptr<ResourceReservation>> mMeshCacheReadsInFlight;
    QSet<int> mMeshCacheFailedNodes;
    QVector<MeshCachePage> mPendingMeshCachePages;
    QVector<FullResolutionMeshGpuChunk> mFullResolutionMeshGpuChunks;
    qsizetype mMeshCacheResidentBytes = 0;
    quint64 mMeshCacheFrameSerial = 0;
    QString mMeshCacheError;
    QString mMeshTexturePath;
    QString mMeshTextureError;
    QImage mPendingMeshTexture;
    QSize mMeshTextureSize;
    bool mMeshHasTextureCoordinates = false;
    bool mMeshTextureUploadPending = false;
    bool mMeshTextureClearPending = false;
    bool mMeshTextureReady = false;
    GLuint mMeshTexture = 0;
    QVector<MeshVertex> mPendingMeshVertices;
    QVector<quint32> mPendingMeshIndices;
    CameraTrajectory mCameraTrajectory;
    CameraTrajectoryGeometry mCameraGeometry;
    SceneEditModel mEditModel;
    QString projectDeletionSource;
    QBitArray savedProjectDeletion;
    bool pointEditPreviewUnavailable = false;
    bool mPointUploadPending = false;
    bool mMeshUploadPending = false;
    QOpenGLBuffer mPointBuffer{QOpenGLBuffer::VertexBuffer};
    QOpenGLBuffer mMeshVertexBuffer{QOpenGLBuffer::VertexBuffer};
    QOpenGLBuffer mMeshIndexBuffer{QOpenGLBuffer::IndexBuffer};
    qint64 resourcePointGpuBytes = 0;
    qint64 resourceMeshGpuBytes = 0;
    qint64 resourceTextureGpuBytes = 0;
    qint64 resourceResidentRamPeakBytes = 0;
    qint64 resourceResidentGpuBytes = 0;
    bool resourceResidentStorageSupported = true;
    qint64 resourceRetryAfterMs = 0;
    bool resourceLoading = false;
    bool resourceNeedsReload = false;
    bool resourceForcePagedRetry = false;
    bool resourceResidentUploadFailed = false;
    std::shared_ptr<ResourceReservation> resourceLoadReservation;
    bool resourceUploadDeferred = false;
    QHash<int, std::shared_ptr<ResourceReservation>> resourceMeshPageReservations;
    QHash<int, std::shared_ptr<ResourceReservation>> resourcePointPageReservations;
    QOpenGLVertexArrayObject mPointVertexArray;
    QOpenGLVertexArrayObject mMeshVertexArray;
    QOpenGLVertexArrayObject mGaussianVertexArray;
    GaussianBufferBytes gaussianRequests;
  };

  using DepthOverlayVertex = ReferenceAxisVertex;

  struct StoredCameraView {
    QVector3D target;
    float yawDegrees = 0.0F;
    float pitchDegrees = 0.0F;
    float distance = 0.0F;
    bool orthographic = false;
    float rollDegrees = 0.0F;
    float fovDegrees = 46.0F;
    float focalAspectCorrection = 1.0F;
    NavigationAxis axisView = NavigationAxis::None;
    std::optional<std::array<double,7>> orbitLens;
  };
  enum class TransformConstraintKind { None, Axis, Plane };

  struct TransformConstraint final {
    TransformConstraintKind kind = TransformConstraintKind::None;
    int axis = -1;
    bool local = false;
  };

  [[nodiscard]] QVector3D cameraPosition() const;
  [[nodiscard]] QVector3D navigationEye() const;
  [[nodiscard]] QMatrix4x4 navigationView() const;
  [[nodiscard]] QMatrix4x4 navigationProjection() const;
  [[nodiscard]] QVector3D gridOrigin(ReferenceGridPlane plane) const;
  [[nodiscard]] QString formatViewportDistance(float localDistance) const;
  [[nodiscard]] bool pagedMeshAvailable() const;
  [[nodiscard]] QMatrix4x4 viewMatrix() const;
  [[nodiscard]] QMatrix4x4 projectionMatrix() const;
  [[nodiscard]] QMatrix4x4 viewProjectionMatrix() const;
  [[nodiscard]] QMatrix4x4 modelMatrix() const;
  [[nodiscard]] QJsonObject renderDiagnosticMetadata() const;
  void noteRenderDiagnosticDraw(const char *name, qint64 count);
  [[nodiscard]] std::array<QVector3D, 8>
  transformedModelBoundsCorners() const;
  [[nodiscard]] QVector3D transformedSceneCenter() const;
  [[nodiscard]] float transformedSceneRadius() const;
  [[nodiscard]] bool modelHitAt(const QPointF &position);
  [[nodiscard]] std::optional<bool>
  modelGeometryHitAt(const QPointF &position, float *hitDepth = nullptr,
                     QVector3D *hitWorldPosition = nullptr,
                     int *hitPixelDistanceSquared = nullptr);
  [[nodiscard]] std::optional<QVector3D> observationPointAt(const QPointF &position);
  [[nodiscard]] QString sceneObjectAt(const QPointF &position);
  [[nodiscard]] std::optional<QPointF>
  projectPoint(const QVector3D &point, const QMatrix4x4 &viewProjection) const;
  void reloadCameraTrajectory(const QString &scenePath, bool clearExisting);
  void rebuildCameraGeometry();
  void startSceneLoad(const QString &scenePath, bool continuous = false,
                      bool preserveView = false, bool forcePaged = false,
                      std::shared_ptr<ResourceReservation> reservation = {});
  void loadContinuousScene(const QString &path, qint64 count, const ObservationFileIntegrity &integrity = {});
  [[nodiscard]] QMatrix4x4 trainingPreviewCoordinateTransform() const;
  void startSelection(const ScreenSelectionRequest &request,
                      SelectionOperation operation);
  void finishSelectionGesture(Qt::KeyboardModifiers modifiers);
  void rebuildRenderedVertices();
  void updateFrameRefreshPolicy();
  [[nodiscard]] bool hasPendingFrameUploads() const;
  [[nodiscard]] bool frameTimingBurstActive() const;
  [[nodiscard]] bool presentationCanBeSampled() const;
  [[nodiscard]] bool liveFrameRefreshAllowed() const;
  [[nodiscard]] QString frameRatePresentationText(bool includeInterval) const;
  void refreshViewportPresentation();
  void pausePresentationMetrics();
  void resetPresentationMetrics();
  void monitorRefreshWindow();
  void notifyEditState();
  void uploadPendingPointCloud();
  void updatePointCacheSelection(const QMatrix4x4 &viewProjection);
  void requestMissingPointCachePages();
  void uploadPendingPointCachePages();
  void evictPointCacheUntilFits(qsizetype requiredBytes);
  void releaseFullResolutionPointCloud();
  void updateMeshCacheSelection(const QMatrix4x4 &viewProjection);
  void requestMissingMeshCachePages();
  void uploadPendingMeshCachePages();
  void evictMeshCacheUntilFits(qsizetype requiredBytes);
  void releaseFullResolutionMesh();
  void releaseMeshTexture();
  void uploadPendingMeshTexture();
  void uploadPendingMesh();
  void synchronizeGaussianRenderingAvailability(bool previousAvailability);
  void applyPendingTrainingGpuPreview();
  enum class PhotoDepthPass { None = 0, Surface, Occluder, WeakSeed, WeakSupport };
  void drawPointCloud(const QMatrix4x4 &viewProjection, PhotoDepthPass pass, float pixelRatio);
  void drawMesh(const QMatrix4x4 &viewProjection, PhotoDepthPass pass);
  void drawTrainingPointCloud(const QMatrix4x4 &viewProjection, PhotoDepthPass pass, float pixelRatio);
  void drawGaussianCloud(const QMatrix4x4 &view, const QMatrix4x4 &projection,
                        PhotoDepthPass pass, const QSize &raster, bool orthographic, GLuint exterior);
  enum class TrainingProjection { Native, Waiting, Surfel, FullMip, Unsupported, LichtFeld };
  [[nodiscard]] TrainingProjection trainingProjection(const QMatrix4x4 &projection, bool ipc) const;
  [[nodiscard]] QString trainingProjectionDetail() const;
  [[nodiscard]] QOpenGLShaderProgram *lichtFeldTrainingProgram();
  void releaseLichtFeldTrainingProgram();
  void drawInfiniteGrid(const QMatrix4x4 &viewProjection);
  void drawDepthAwareModelBounds(const QMatrix4x4 &modelViewProjection);
  struct ProjectedCameraCard final {
    qsizetype index;
    QPolygonF plane;
    QPointF center;
    float depth;
    QTransform imageToScreen;
  };
  struct ProjectedCameraLabel final {
    qsizetype index;
    QRectF box;
    QLineF leader;
    QString text;
  };
  [[nodiscard]] QList<ProjectedCameraCard> projectCameraCards(
      const QMatrix4x4 &viewProjection) const;
  [[nodiscard]] QList<ProjectedCameraLabel> placeCameraLabels(
      const QList<ProjectedCameraCard> &cards) const;
  [[nodiscard]] qsizetype cameraCardAt(const QPointF &position) const;
  [[nodiscard]] bool cameraPhotoContextMatches() const;
  struct CalibratedPhoto {
    CameraPhotoReference reference;
    std::array<double, 7> intrinsics;
    QString imageName;
    friend bool operator==(const CalibratedPhoto &, const CalibratedPhoto &) = default;
  };
  [[nodiscard]] static std::optional<CalibratedPhoto> calibratedPhoto(
      const CameraPose &pose, const CameraPhotoReference &reference);
  void replaceCameraPhotoReferences(QHash<qsizetype, CameraPhotoReference> references,
      QHash<qsizetype, CalibratedPhoto> calibrated);
  void scheduleCalibratedPhoto();
  void updateCalibratedPhoto();
  void readCalibratedPhoto();
  void invalidateCalibratedPhoto();
  [[nodiscard]] QString calibratedPhotoKey(qsizetype index) const;
  [[nodiscard]] bool calibratedPhotoReady() const;
  [[nodiscard]] bool calibratedPhotoTransformSupported() const;
  struct PhotoProjectionFrame {
    QMatrix4x4 captureView;
    QMatrix4x4 captureProjection;
    QMatrix4x4 inverseViewProjection;
    // Image placement never supplies the scene's view or projection.
    QRect wholePhoto;
    QMatrix4x4 screenToImage;
    QPolygonF outline;
    bool hasDepth = false;
    QSize captureRaster;
    bool sameOpticalCenter = false;
    bool fitToSurface = false;
    // Only the explicit opaque foreground has a photo-only display fallback.
    bool opaqueCover = false;
    // Optional display-only field. Never a source of depth for picking,
    // calibration, geometry extraction or measurements.
    float contextDepth = 0.F;
    QMatrix4x4 rayOrigin, rayDirection;
  };
  struct PhotoCompositor;
  struct PhotoOverlayGpu;
  [[nodiscard]] std::optional<PhotoProjectionFrame> calibratedPhotoFrame(
      qsizetype index, const QMatrix4x4 &view, const QMatrix4x4 &projection, const QSize &raster) const;
  bool registerCapture(qsizetype index, PhotoProjectionFrame &frame, const QMatrix4x4 &view,
                       const QMatrix4x4 &projection, const QSize &raster) const;
  [[nodiscard]] std::optional<float> captureSubjectDistance(qsizetype index) const;
  void beginPhotoReveal();
  [[nodiscard]] bool fittedPhotoMode() const {
    return mPhotoMode == PhotoMode::Registered || mPhotoMode == PhotoMode::DepthOnly;
  }
  [[nodiscard]] bool scenePhotoActive() const {
    return fittedPhotoMode() || photoUsesPlane();
  }
  [[nodiscard]] bool photoUsesPlane() const {
    return mPhotoMode == PhotoMode::Sheet || mPhotoMode == PhotoMode::Surface;
  }
  [[nodiscard]] bool hasPhotoOrbitRig() const;
  [[nodiscard]] bool uprightPhotoOrbit() const;
  [[nodiscard]] bool registeredNavigationActive() const;
  void orbitRegisteredPhoto(QPointF delta);
  bool prepareCalibratedPhotoTexture(bool opaqueCover);
  bool renderCalibratedPhotoDepth(const PhotoProjectionFrame &frame,
      const QMatrix4x4 &view, const QMatrix4x4 &projection,
      const QList<std::shared_ptr<SceneState>> &prepared, const QSize &raster);
  enum class PhotoPass { Regular, Exterior, Bounded };
  [[nodiscard]] GLuint photoExteriorMask(const PhotoProjectionFrame &frame, const QSize &raster);
  bool drawCalibratedPhoto(const PhotoProjectionFrame &frame, const QSize &raster,
                           PhotoPass pass);
  void releaseCalibratedPhotoLayers();
  void releaseCalibratedPhotoGl();
  [[nodiscard]] QString calibratedPhotoStatusText() const;
  void queueCameraThumbnails(const QList<ProjectedCameraCard> &cards);
  void readNextCameraThumbnail();
  void drawCameraTrajectory(QPainter &painter,
                            const QMatrix4x4 &viewProjection);
  void drawSelectionGesture(QPainter &painter);
  void drawModelSelection(QPainter &painter,
                          const QMatrix4x4 &modelViewProjection);
  [[nodiscard]] QString selectionHintText() const;
  struct SelectionHintLayout {
    QRectF bounds;
    QString text;
    QFont font;
  };
  [[nodiscard]] SelectionHintLayout selectionHintLayout() const;
  void drawModelTransformGizmo(QPainter &painter);
  void drawTransformToolStrip(QPainter &painter);
  void drawOverlay(QPainter &painter);
  void drawAxisGizmo(QPainter &painter);
  void drawObservationTrackball(QPainter &painter);
  [[nodiscard]] float observationTrackballRadius() const;
  [[nodiscard]] int observationTrackballAxisAt(const QPointF &position, QPointF *tangent = nullptr) const;
  void beginObservationRotation(const QPointF &position, bool pickAxis);
  void updateObservationRotation(const QPointF &position);
  [[nodiscard]] NavigationGizmoLayout navigationGizmo() const;
  void updateNavigationGizmoHover(const QPointF &position);
  void updateNavigationGizmoInteraction(const QPoint &current);
  void finishNavigationGizmoInteraction();
  void orbitCamera(const QPoint &delta);
  [[nodiscard]] bool prepareCameraOrbit();
  void panCamera(const QPoint &delta);
  void zoomCamera(float factor, const QPointF &cursor);
  void toggleCameraView();
  void leaveCameraView();
  void beginModelTransform(InteractionMode mode, bool trackball = false);
  void updateModelTransform(const QPointF &position,
                            Qt::KeyboardModifiers modifiers);
  void finishModelTransform(bool commit);
  void applyTransformConstraint(int axis, bool plane);
  void updateTransformNumericInput(int key, const QString &text);
  [[nodiscard]] QVector3D transformConstraintAxis() const;
  [[nodiscard]] QString transformConstraintLabel() const;
  [[nodiscard]] QString transformStatusText() const;
  [[nodiscard]] float transformSnapStep(bool fine) const;
  [[nodiscard]] float modelGizmoWorldRadius() const;
  [[nodiscard]] QPointF currentPointerPosition() const;
  [[nodiscard]] TransformGizmoLayout modelTransformGizmo() const;
  [[nodiscard]] TransformToolStripLayout transformToolStrip() const;
  void updateTransformGizmoHover(const QPointF &position);
  void beginTransformGizmoDrag(const TransformGizmoHandle &handle,
                               const QPointF &position,
                               Qt::KeyboardModifiers modifiers);
  void toggleTransformGizmoOrientation();
  void activateTransformToolAt(int toolIndex);
  [[nodiscard]] QString
  transformGizmoHandleDescription(const TransformGizmoHandle &handle) const;
  void commitModelTransform(InteractionMode operation);
  void resetModelTransformHistory();
  void notifyModelInteractionState();
  [[nodiscard]] bool canReplayEdit(qsizetype index) const;
  void recordEdit(EditCommand command);
  void recordDeletion(SceneEditModel::Deletion deletion);
  void forgetPointEdits(const SceneState *layer);
  void removeEdit(qsizetype index);
  [[nodiscard]] QString editObjectLabel(const QString &id, const QString &path) const;

  std::shared_ptr<SceneState> mScene = std::make_shared<SceneState>();
  QList<std::shared_ptr<SceneState>> mSceneStates;
  std::shared_ptr<SceneState> mProcessingScene;
  std::shared_ptr<SceneState> mProcessingReferenceScene;
  std::optional<StoredCameraView> mProcessingReferenceView;
  std::optional<StoredCameraView> mProcessingPreviewView;
  QImage mProcessingReferenceImage;
  bool mCapturingProcessingReferenceImage = false;
  bool mProcessingReferenceCaptureQueued = false;
  quint64 mRenderedFrameSerial = 0;
  quint64 mPresentedFrameSerial = 0;
  UiPaintObservation mUiPaintObservation;
  UiOverlayRaster mNavigationCoverage;
  UiOverlayRaster mTransformCoverage;
  bool mUiRasterTraceEnabled = false;
  QSet<QString> mProcessingReferenceSelection;
  bool mProcessingReferenceSelected = false;
  bool mProcessingPreviewVisible = false;
  bool mProcessingPreviewPaused = false;
  QImage mProcessingPausedImage;
  bool mProcessingPreviewResumePending = false;
  QString mPausedPreviewCandidatePath;
  qint64 mPausedPreviewCandidateCount = 0;
  ObservationFileIntegrity mPausedPreviewCandidateIntegrity;
  std::optional<TrainingGpuPreviewDescriptor> mLatestTrainingGpuPreviewDescriptor;
  [[nodiscard]] QList<std::shared_ptr<SceneState>> displayedSceneStates() const;
  [[nodiscard]] bool trainingGpuPreviewForScene() const;
  [[nodiscard]] StoredCameraView currentProcessingView() const;
  void restoreProcessingView(const StoredCameraView &view);
  void suspendProcessingReferenceGpu();
  void restoreProcessingReferenceGpu();
  void prepareProcessingReferenceImage();
  void discardProcessingScene();
  QMatrix4x4 mLayerDisplayTransform;
  QMatrix4x4 mCollectionProjection;
  bool mRenderingInactiveScene = false;
  void initializeSceneBuffers();
  void releaseSceneBuffers();
  [[nodiscard]] bool prepareSceneGeometry(const QMatrix4x4 &view,
                                          const QMatrix4x4 &projection);
  void drawPreparedSceneGeometry(const QMatrix4x4 &view, const QMatrix4x4 &projection,
      PhotoDepthPass pass, const QSize &raster, bool orthographic, GLuint exterior = 0);
  [[nodiscard]] QMatrix4x4 sceneDisplayTransform(const SceneState &from,
                                               const SceneState &to) const;
  void mapViewToScene(const QMatrix4x4 &mapping);
  [[nodiscard]] const SceneState &coordinateReferenceScene() const;
  [[nodiscard]] ModelExportOptions exportOptionsFor(const SceneState &state) const;
  [[nodiscard]] bool exportableSource(const SceneState &state) const;
  [[nodiscard]] bool collectionSourceReady(const SceneState &state) const;
  [[nodiscard]] double sourceToReferenceUnitScale(const SceneState &state) const;
  [[nodiscard]] ReferenceGridScale sceneGridScale() const;
  [[nodiscard]] std::optional<std::array<float, 8>> displayGridSteps(const ViewportGridSettings &settings) const;
  [[nodiscard]] double referenceCoordinateToLocalLength() const;
  [[nodiscard]] QString formatReferenceLength(double value) const;
  [[nodiscard]] bool collectionReferenceBounds(QVector3D &minimum,
                                              QVector3D &maximum) const;
  void publishActiveSceneState();
  void refreshResourceBudgets();
  void updateManagedResourceUsage();
  void rebalanceResourceResidency();
  qsizetype sharedPageGpuBudget() const;
  void trimHiddenPageCaches(qsizetype requiredBytes);
  void finishResourceUpload();
  void deferHiddenResourceUpload();
  [[nodiscard]] bool admitDeferredResourceUpload();
  void discardResidentMeshStorage();
  std::shared_ptr<ResourceBudgetController> mResources;
  QTimer *mResourceBudgetTimer = nullptr;
  QElapsedTimer mResourceClock;
  bool mResourceRebalancing = false;
  QString mProjectLabel;
  bool mProcessingActive = false;
  bool mProcessingPreviewPresent = false;
  bool mProcessingHasFrame = false;
  QString mProcessingStage;
  int mProcessingIteration = -1;
  int mProcessingTotal = -1;
  int mProcessingProgress = -1;
  InteractionMode mMode = InteractionMode::Inspect;
  QPoint mLastMousePosition;
  Qt::MouseButtons mPressedButtons = Qt::NoButton;
  bool mBlankClickPending = false;
  QPointF mSelectionStart;
  QPointF mSelectionCurrent;
  QPolygonF mSelectionPath;
  QPointF mBrushCursorPosition;
  qreal mBrushRadius = 32.0;
  bool mSelectionGestureActive = false;
  bool mModelSelected = false;
  bool mTightSelectionBounds = false;
  bool mEditToolsLocked = false;
  bool mShowObservationTrackball = true;
  bool mObservationDragActive = false;
  bool mObservationDragMoved = false;
  int mObservationDragAxis = -1;
  QPointF mObservationDragStart;
  QPointF mObservationAxisTangent;
  OrbitAngles mObservationDragAngles;
  float mObservationDragRadius = 1.0F;
  quint64 mSelectionRequestEpoch = 0;
  bool mModelDragActive = false;
  bool mBrushCursorVisible = false;
  bool mVisibleOnlySelection = true;
  bool mCameraManipulated = false;
  bool mTemporaryOrbitActive = false;
  bool mNavigationInteractionActive = false;
  bool mNavigationDragging = false;
  bool mOrthographic = false;
  NavigationAxis mAxisView = NavigationAxis::None;
  int mMaximumShDegree = -1; // automatic = use the source degree
  bool mCameraViewActive = false;
  QString mLocatedPhotoKey;
  bool mReconstructionReviewOnly = false;
  bool mReviewSupportColors = false;
  bool mReviewCameraAuthorized = false;
  bool mShowCameras = false;
  bool mShowCameraFrustums = false;
  bool mShowCameraRecordOrder = false;
  bool mShowCameraPhotos = false;
  bool mShowCameraLabels = false;
  bool mShowCalibratedPhoto = false;
  PhotoMode mPhotoMode = PhotoMode::Registered;
  PhotoNavigation mPhotoNavigation = PhotoNavigation::Viewport;
  struct RegisteredPhotoFootprint {
    QPolygonF photo;
    qsizetype index;
    double zoom;
  };
  std::optional<RegisteredPhotoFootprint> mPhotoFootprint;
  qint64 mPhotoRevealUntilMs = 0;
  bool mCalibratedPhotoInFront = true;
  bool mCalibratedPhotoLocked = false;
  bool mCalibratedPhotoNavigationQueued = false;
  bool mCalibratedPhotoReadBusy = false;
  bool mCalibratedPhotoKeyUnavailable = false;
  int mCalibratedPhotoOpacity = 100;
  QRectF mFrontPhotoBounds; // Last displayed free-view image, in logical pixels.
  qsizetype mCalibratedPhotoIndex = -1;
  QString mCalibratedPhotoRequestedKey;
  // Last view used to choose an image, never a view to apply or restore.
  QMatrix4x4 mCalibratedPhotoSelectionModel;
  std::optional<QMatrix4x4> mCalibratedPhotoSelectionView;
  QHash<qsizetype, CalibratedPhoto> mCalibratedPhotos;
  CameraPhotoRead mCalibratedPhotoRead;
  std::unique_ptr<PhotoCompositor> mPhotoCompositor;
  std::unique_ptr<PhotoOverlayGpu> mPhotoOverlayGpu;
  QMetaObject::Connection mPhotoContextDestruction;
  bool mCalibratedPhotoProjectionUnavailable = false;
  bool mPresentingLocatedPhoto = false;
  std::optional<bool> mCalibratedPhotoHasCoverage;
  // The displayed index and decoded pixels always belong to the same photo.
  // Navigation may change the next request before the worker completes.
  qsizetype mRequestedPhotoIndex = -1;
  QFileSystemWatcher *mCalibratedPhotoFile = nullptr;
  std::shared_ptr<std::atomic<quint64>> mCalibratedPhotoEpoch =
      std::make_shared<std::atomic<quint64>>(0);
  bool mCameraThumbPumpQueued = false;
  bool mCameraThumbBusy = false;
  qsizetype mHighlightedCameraPhoto = -1;
  qsizetype mCameraCardPress = -1;
  double mCameraSizeWheelRemainder = 0.;
  QPointF mCameraCardPressPosition;
  std::weak_ptr<SceneState> mCameraPhotoScene;
  int mCameraPhotoTrajectoryGeneration = -1;
  QHash<qsizetype, CameraPhotoReference> mCameraPhotoReferences;
  QHash<qsizetype, CameraPhotoRead> mCameraThumbnails;
  QList<qsizetype> mWantedCameraThumbnails;
  std::shared_ptr<std::atomic<quint64>> mCameraPhotoEpoch =
      std::make_shared<std::atomic<quint64>>(0);
  QFileSystemWatcher *mCameraPhotoFiles = nullptr;
  bool mGaussianShaderReady = false;
  bool mMeshShaderReady = false;
  bool mGridShaderReady = false;
  bool mDepthOverlayShaderReady = false;
  bool mModelPickShaderReady = false;
  bool mInteractionLodActive = false;
  ReferencePlaneMode mReferencePlaneMode = ReferencePlaneMode::ModelBase;
  ModelTransform mModelDragStartTransform;
  QVector3D mModelDragStartIntersection = QVector3D(0.0F, 0.0F, 0.0F);
  QVector3D mModelDragPlaneNormal = QVector3D(0.0F, 0.0F, 1.0F);
  QPointF mModelTransformStartPosition;
  QPointF mModelTransformCurrentPosition;
  QPointF mModelTransformScreenCenter;
  QPointF mPointerPosition;
  float mModelRotationRadiusPixels = 96.0F;
  bool mTrackballRotation = false;
  bool mTransformGizmoDragActive = false;
  bool mTransformGizmoLocal = false;
  TransformGizmoMode mTransformGizmoMode = TransformGizmoMode::Move;
  TransformGizmoHandle mTransformGizmoHover;
  TransformGizmoHandle mTransformGizmoPress;
  int mTransformToolHover = -1;
  TransformConstraint mTransformConstraint;
  QString mTransformNumericInput;
  Qt::KeyboardModifiers mTransformModifiers = Qt::NoModifier;
  QVector3D mTarget = QVector3D(0.0F, 0.0F, 0.0F);
  float mYawDegrees = 42.0F;
  float mPitchDegrees = 24.0F;
  float mRollDegrees = 0.0F;
  OrbitAngles mSnapStartAngles;
  OrbitAngles mSnapTargetAngles;
  QElapsedTimer mViewSnapClock;
  float mDistance = 12.0F;
  float mPerspectiveFovDegrees = 46.0F;
  float mFocalAspectCorrection = 1.0F;
  std::optional<std::array<double,7>> mSourceCameraIntrinsics;
  std::optional<std::array<double,7>> mOrbitLens;
  std::optional<std::array<double,2>> mSourceCameraClipping;
  NavigationGizmoHit mNavigationHover;
  NavigationGizmoHit mNavigationPress;
  QPoint mNavigationPressPosition;
  std::optional<StoredCameraView> mStoredCameraView;
  std::optional<StoredCameraView> mReviewOriginalView;
  qsizetype mPointCacheGpuBudgetBytes = 1024LL * 1024LL * 1024LL;
  qsizetype mMeshCacheGpuBudgetBytes = 1024LL * 1024LL * 1024LL;
  QOpenGLShaderProgram *mPointProgram = nullptr;
  QOpenGLShaderProgram *mMeshProgram = nullptr;
  QOpenGLShaderProgram *mGaussianProgram = nullptr;
  std::unique_ptr<QOpenGLShaderProgram> mLichtFeldTrainingProgram;
  QByteArray mGaussianVertexBody;
  QByteArray mGaussianFragmentSource;
  QMetaObject::Connection mLichtFeldContextDestruction;
  bool mLichtFeldTrainingPreviewEnabled = false;
  bool mLichtFeldTrainingProgramFailed = false;
  QOpenGLShaderProgram *mGridProgram = nullptr;
  QOpenGLShaderProgram *mDepthOverlayProgram = nullptr;
  QOpenGLShaderProgram *mModelPickProgram = nullptr;
  QOpenGLBuffer mDepthOverlayBuffer{QOpenGLBuffer::VertexBuffer};
  QOpenGLVertexArrayObject mGridVertexArray;
  QOpenGLVertexArrayObject mDepthOverlayVertexArray;
  TrainingGpuPreviewBuffer mTrainingGpuPreview;
  TrainingGpuPreviewCapability mTrainingGpuPreviewCapability;
  std::optional<TrainingGpuPreviewDescriptor>
      mPendingTrainingGpuPreviewDescriptor;
  bool mTrainingGpuPreviewStopPending = false;
  bool mTrainingGpuPreviewCameraFramed = false;
  QString mTrainingGpuPreviewError;
  QTimer *mTrainingGpuPreviewTimer = nullptr;
  QTimer *mFrameRefreshTimer = nullptr;
  QPointer<QWidget> mRefreshPolicyWindow;
  QTimer *mViewSnapTimer = nullptr;
  bool mZoomToCursorEnabled = true;
  FrameRateCounter mFrameRateCounter;
  QTimer *mPresentationIdleTimer = nullptr;
  QTimer *mLiveFrameRefreshTimer = nullptr;
  QLabel *mViewportStatusLabel = nullptr;
  QToolButton *mViewportDetailsButton = nullptr;
  bool mPresentationIdle = true;
  bool mPresentationWaiting = false;
  bool mShowFrameRate = true;
  QColor mPresentationInk;
  ViewportGridSettings mViewportGridSettings;
  std::unique_ptr<RenderFrameDiagnostics> mRenderDiagnostics;
  QString mRenderDiagnosticActiveId;
};

} // namespace gsw
