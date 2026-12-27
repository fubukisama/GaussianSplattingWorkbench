#pragma once

#include "NativeViewport.h"
#include "ProcessSupervisor.h"
#include "RecoveryStore.h"
#include "TrainingOutputLocator.h"
#include "GenerationHistoryStore.h"
#include "WorkspaceDocument.h"
#include "WorkspaceDropPlan.h"

#include <QMainWindow>
#include <QHash>
#include <QPointer>
#include <QSharedPointer>
#include <QSize>
#include <QStringList>

#include <functional>
#include <memory>
#include <optional>

class QAction;
class QActionGroup;
class QCloseEvent;
class QDialog;
class QDockWidget;
class QFileSystemWatcher;
class QFrame;
class QKeyEvent;
class QLabel;
class QListWidget;
class QMenu;
class QMoveEvent;
class QPlainTextEdit;
class QProcess;
class QPushButton;
class QResizeEvent;
class QSpinBox;
class QTableWidget;
class QTabWidget;
class QTimer;
class QThreadPool;
class QToolBar;
class QToolButton;
class QTreeWidget;

namespace gsw {

class TrainingMonitorWidget;
class TaskRecord;
class ResourceBudgetDialog;
class QualityComparisonDialog;
class ScaleConstraintsDialog;
class TrainingBatchDialog;
class InitializationDialog;

class MainWindow final : public QMainWindow {
  Q_OBJECT

public:
  using PhotoLocationOpener = std::function<bool(const QString &)>;
  explicit MainWindow(QWidget *parent = nullptr, PhotoLocationOpener photoLocationOpener = {});
  ~MainWindow() override;
  bool openProjectFile(const QString &filePath);
  bool importSceneFile(const QString &filePath);
  void offerStartupRecovery();

protected:
  bool eventFilter(QObject *watched, QEvent *event) override;
  void keyPressEvent(QKeyEvent *event) override;
  void closeEvent(QCloseEvent *event) override;
  void moveEvent(QMoveEvent *event) override;
  void resizeEvent(QResizeEvent *event) override;

private:
  enum class SceneImportMode { Ask, Append };
  bool importSceneFile(const QString &filePath, SceneImportMode mode, bool forceTextMapping=false);
  void chooseTextPointColumns();
  bool importTextPointFile(const QString &path,bool append,bool forceMapping);
  bool importLasFile(const QString &path,bool append);
  bool importE57File(const QString &filePath, bool append);
  QString e57StationDetails(const QJsonObject &station) const;
  bool mHandlingFileDrop = false;
  bool mPointImportActive = false;
  QString workspaceDropRejection(const WorkspaceDropPlan &plan, bool blocked) const;
  void refreshWorkspaceDropFeedback();
  void showWorkspaceDropSummary(int completed, int total);
  QFrame *mWorkspaceDropCard = nullptr;
  QLabel *mWorkspaceDropTitle = nullptr;
  QLabel *mWorkspaceDropDetail = nullptr;
  WorkspaceDropPlan mWorkspaceDropPreview;
  QString mWorkspaceDropSummary;
  int mWorkspaceDropCompleted = 0;
  int mWorkspaceDropTotal = 0;
  friend bool runListInteractionSmokeTest(MainWindow &window);
  friend bool runTrainingResumeSmokeTest(MainWindow &window);
  friend bool runMeshGenerationSmokeTest(MainWindow &window);
  friend bool runProcessingCompletionSmokeTest(MainWindow &window);
  friend bool runTaskActionsSmokeTest(MainWindow &window);
  friend bool runGenerationHistorySmokeTest(MainWindow &window);
  friend bool runTrainingBatchLifecycleSmokeTest(MainWindow &window);
  struct PendingDatasetImport {
    QString taskName;
    QString datasetPath;
    QString projectRoot;
    QString configurationPath;
    QString python;
    QString workerScript;
    QString workingDirectory;
    QString recoveryTask;
    QString cameraImportError;
  };

  struct PendingTraining {
    QString taskName;
    QString projectRoot;
    QString datasetPath;
    QString outputDirectory;
    QString backend;
    int expectedIterations = 0;
    QString resultSceneId;
    ActiveTrainingJob previousRecovery;
    bool launched = false;
    QString historyId;
    TrainingObservationAdmission observation;
    QString photoCameraDatasetIdentity;
  };

  struct PendingReconstruction {
    QString taskName;
    QString projectRoot;
    QString datasetPath;
  };

  struct PendingMesh {
    QString taskName;
    QString projectRoot;
    QString outputDirectory;
    QString previewPath;
    QString historyId;
  };
  struct PendingTrainingBatch {
    QString taskName;
    QString projectRoot;
    QString planPath;
    QString planSha256;
  };

  void createActions();
  void createMenus();
  void createToolBars();
  void createProjectDock();
  void createInspectorDock();
  void createCameraPhotoDock();
  void addCalibratedPhotoMenu(QMenu *cameraMenu);
  void stopCameraPhotoCallbacks();
  void refreshCameraPhotoBinding(bool newTrajectory = false);
  void rebuildCameraPhotoList();
  void inspectCameraPhoto(qsizetype index, bool original);
  void revealCameraPhotoLocation();
  void refreshCameraPhotoCaption();
  void createTaskDock();
  void createEditHistoryDock();
  void updateEditHistory(bool interactive);
  void showEditHistoryFeedback(qsizetype from, qsizetype to);
  void createStatusBar();
  void connectServices();
  void restoreWindowState();
  void updateEffectiveWindowMinimum();
  void fitOversizedWindowToScreen();
  bool mScreenFitPending = false;
  void saveWindowState();
  void resetDockLayout();
  void updateDockMetrics();
  void scheduleDockAdaptation();
  void adaptDefaultDocks(int previousScalePercent = 0);
  void applyUiScale(int scalePercent, bool persist);
  void refreshThemePresentation();
  void refreshAutomaticTheme();
  void setAutomaticUiScale(bool automatic, bool persist);
  void refreshAutomaticUiScale();
  void scheduleAutomaticUiScale();
  void updateScaleStatus();
  void applyWindowResolution(const QSize &requestedSize);
  void fitWindowToScreen();
  void updateActionAvailability();
  void updateEditActions();
  void updateEditStatus();

  bool confirmDiscardChanges(bool exiting = false);
  bool confirmDiscardSceneEdits(bool exiting = false);
  bool resolveSceneEdits(bool exiting, bool &discard);
  bool confirmExit();
  bool beginUntitledProject(const QString &displayName,
                            QString *errorMessage = nullptr);
  bool checkpointCurrentRecovery(QString *failure = nullptr);
  void snapshotCurrentProject();
  bool discardCurrentRecovery(QString *errorMessage = nullptr);
  bool completeCurrentRecovery(const QString &managedProjectRoot,
                               QString *errorMessage = nullptr);
  void showRecoveryCenter(bool startupPrompt);
  void showSnapshotHistory();
  void configureExternalBackup();
  void startExternalBackup(bool interactive);
  void showExternalBackups();
  bool restoreRecoveryWorkspace(const RecoveryWorkspace &workspace);
  bool ensureProjectForDataAction(const QString &actionName);
  bool saveProject(bool forceChoosePath = false);
  bool openProjectFileImpl(const QString &filePath, const RecoveryWorkspace *recovery);
  bool mPackageIoBusy = false;
  bool finalizePendingProjectSave(QString *errorMessage = nullptr);
  bool exportCroppedScene();
  void openSourceCloudCrop();
  bool canCropSourceCloud() const;
  bool exportModel();
  bool exportCoordinateReport();
  bool ensureProjectRecoveryReady();
  bool recoverDatasetImport(const PendingDatasetImport &pending,
                            QString *errorMessage = nullptr,
                            bool *committed = nullptr,
                            QStringList *committedPaths = nullptr);
  bool recoverInterruptedProjectImports(QString *errorMessage = nullptr);
  bool recoverInterruptedTraining(QString *errorMessage = nullptr);
  void newProject();
  void importDataset();
  void importDatasetDirectory();
  void importCameraDataset();
  void importDatasetSources(const QStringList &sourcePaths,
                            const QJsonObject &cameraInput = {});
  void attachExistingDataset();
  void importScene();
  void clearDatasetImport();
  void clearReconstructionImport();
  void clearSceneImport();
  void clearTaskHistory();
  void removeSelectedTaskRecords();
  void beginTaskRecord(const QString &taskName, const QString &workingDirectory);
  void updateTaskRecordActions();
  QSharedPointer<TaskRecord> taskRecordForRow(int row) const;
  void showSelectedTaskDetails();
  void openSelectedTaskFolder();
  void copySelectedTaskSummaries();
  void exportCurrentLogs();
  void remapTaskOutputDirectories(const QString &oldRoot, const QString &newRoot);
  void runEnvironmentCheck();
  void startReconstruction();
  void startTraining();
  void startMeshGeneration();
  void pauseTraining();
  void resumeTraining();
  void resumeTrainingJob(const ActiveTrainingJob &active, const QString &historyId = {});
  void showGenerationHistory();
  void showExistingTraining();
  void showQualityComparison();
  void showScaleConstraints(bool modelSource = false);
  void showInitialization();
  bool adoptInitializationVersion(const QString &path, const QJsonObject &summary,
                                  const QString &inputIdentity, const QString &projectRoot);
  void showTrainingBatch();
  void startTrainingBatch(const QString &planPath, bool resume);
  void observeTrainingBatch(const QString &planPath);
  void resumeGenerationExperiment(const QString &id);
  bool retainGenerationExperiment(const GenerationExperiment &experiment);
  void updateGenerationExperiment(const QString &projectRoot, const QString &id,
                                  const QString &status, const QString &resultPath = {},
                                  const QString &resultSceneId = {}, const QJsonObject &outcome = {});
  void updateTrainingActions();
  void updateWorkspaceUi();
  void retranslateUi();
  void updateTaskLabels();
  void refreshRendererStatus();
  void showViewportDetails();
  void showViewportGridSettings();
  void applyWorkspaceGridSettings();
  void rebuildProjectTree();
  void syncProjectTreeSelection();
  void syncProjectTreeVisibility();
  void updateSceneVisibilityActions();
  QStringList selectedSceneTreeIds() const;
  void setSceneVisibility(const QStringList &ids, bool visible);
  void isolateSceneTreeSelection();
  void updateInspector();
  [[nodiscard]] QVector3D workspaceTranslationForViewport() const;
  [[nodiscard]] QVector3D viewportTranslationForWorkspace(
      const QVector3D &translation) const;
  void appendLog(const QString &text);
  void appendTaskEvent(const QString &text);
  void showError(const QString &title, const QString &message);

  [[nodiscard]] QString findTrainingPython(const QString &repositoryRoot) const;
  [[nodiscard]] QString suggestedProjectFilePath() const;

  WorkspaceDocument mWorkspace;
  std::unique_ptr<RecoveryStore> mRecoveryStore;
  std::optional<RecoveryWorkspace> mCurrentRecovery;
  QList<RecoveryWorkspace> mStartupRecovery;
  ProcessSupervisor mProcessSupervisor;
  NativeViewport *mViewport = nullptr;
  QPointer<ResourceBudgetDialog> mResourceBudgetDialog;
  QPointer<QualityComparisonDialog> mQualityComparisonDialog;
  QPointer<ScaleConstraintsDialog> mScaleConstraintsDialog;
  QPointer<TrainingBatchDialog> mTrainingBatchDialog;
  QPointer<InitializationDialog> mInitializationDialog;
  QPointer<QDialog> mViewportDetailsDialog;
  bool mWorkspaceGridRefreshPending = false;
  QDockWidget *mProjectDock = nullptr;
  QDockWidget *mInspectorDock = nullptr;
  QDockWidget *mTaskDock = nullptr;
  QDockWidget *mEditHistoryDock = nullptr;
  QListWidget *mEditHistoryList = nullptr;
  QLabel *mEditHistoryPosition = nullptr;
  QList<NativeViewport::EditSummary> mShownHistory;
  qsizetype mShownHistoryPosition = -1;
  QString mShownHistoryLanguage;
  QString mEditHistoryFeedback;
  qsizetype mEditFeedbackOrigin = 0;
  // Last extent requested by the default layout. A missing dock is user-sized.
  QHash<QDockWidget *, int> mAdaptiveDockExtents;
  bool mDockAdaptationPending = false;
  QTreeWidget *mProjectTree = nullptr;
  QTabWidget *mTaskTabs = nullptr;
  QWidget *mTaskPage = nullptr;
  QWidget *mLogPage = nullptr;
  QTableWidget *mTaskTable = nullptr;
  QPlainTextEdit *mConsole = nullptr;
  QHash<quint64, QSharedPointer<TaskRecord>> mTaskRecords;
  quint64 mNextTaskRecordId = 1;
  QAction *mTaskDetailsAction = nullptr;
  QAction *mOpenTaskFolderAction = nullptr;
  QAction *mCopyTaskSummaryAction = nullptr;
  QAction *mFollowLogsAction = nullptr;
  QAction *mExportLogsAction = nullptr;
  TrainingMonitorWidget *mTrainingMonitor = nullptr;
  QToolBar *mRenderToolbar = nullptr;
  bool mToolbarReflowPending = false;
  QToolBar *mSelectionToolbar = nullptr;
  QToolBar *mEditToolbar = nullptr;
  QTimer *mUiAdaptTimer = nullptr;
  QTimer *mAutomaticThemeTimer = nullptr;
  QTimer *mRecoveryCheckpointTimer = nullptr;

  QLabel *mProjectNameValue = nullptr;
  QLabel *mProjectRootValue = nullptr;
  QLabel *mDatasetValue = nullptr;
  QLabel *mDatasetNameValue = nullptr;
  QLabel *mImageCountValue = nullptr;
  QLabel *mCameraDatasetInfoValue = nullptr;
  QLabel *mSceneValue = nullptr;
  QLabel *mGaussianCountValue = nullptr;
  QLabel *mPlyFormatValue = nullptr;
  QLabel *mCameraCountValue = nullptr;
  QLabel *mCoordinateSystemValue = nullptr;
  QLabel *mSceneCoordinateRelationValue = nullptr;
  QLabel *mSceneUnitValue = nullptr;
  QLabel *mSceneCenterValue = nullptr;
  QLabel *mSceneSizeValue = nullptr;
  QLabel *mSceneBoundsValue = nullptr;
  QLabel *mDisplayShiftValue = nullptr;
  QLabel *mReferencePlaneValue = nullptr;
  QLabel *mSceneTransformValue = nullptr;
  QLabel *mProjectStatus = nullptr;
  QLabel *mRendererStatus = nullptr;
  QLabel *mEditStatus = nullptr;
  QLabel *mScaleStatus = nullptr;
  enum class RendererStatusPhase { Normal, Loading, Failed };
  RendererStatusPhase mRendererStatusPhase = RendererStatusPhase::Normal;
  qsizetype mRendererPreviewPrimitiveCount = -1;
  bool mRendererShowGpuNotice = false;

  QAction *mNewProjectAction = nullptr;
  QAction *mOpenProjectAction = nullptr;
  QAction *mSaveAction = nullptr;
  QAction *mSaveAsAction = nullptr;
  QAction *mRecoveryCenterAction = nullptr;
  QAction *mSnapshotHistoryAction = nullptr;
  QAction *mConfigureBackupAction = nullptr;
  QAction *mExternalBackupsAction = nullptr;
  QAction *mImportDatasetAction = nullptr;
  QAction *mImportDatasetDirectoryAction = nullptr;
  QAction *mImportCameraDatasetAction = nullptr;
  QAction *mAttachDatasetAction = nullptr;
  QAction *mImportSceneAction = nullptr;
  QAction *mImportTextColumnsAction = nullptr;
  QAction *mClearDatasetAction = nullptr;
  QAction *mClearReconstructionAction = nullptr;
  QAction *mClearSceneAction = nullptr;
  QAction *mClearTasksAction = nullptr;
  QAction *mReconstructAction = nullptr;
  QAction *mTrainAction = nullptr;
  QAction *mGenerateMeshAction = nullptr;
  QAction *mPauseTrainingAction = nullptr;
  QAction *mResumeTrainingAction = nullptr;
  QAction *mGenerationHistoryAction = nullptr;
  QAction *mExistingTrainingAction = nullptr;
  bool mPauseRequested = false;
  QAction *mStopAction = nullptr;
  QAction *mGaussianRenderAction = nullptr;
  QAction *mMeshRenderAction = nullptr;
  QAction *mPointRenderAction = nullptr;
  QAction *mShowCamerasAction = nullptr;
  QAction *mShowCameraPhotosAction = nullptr;
  QAction *mShowCameraLabelsAction = nullptr;
  QAction *mShowCalibratedPhotoAction = nullptr;
  QAction *mShowCameraFrustumsAction = nullptr;
  QAction *mShowCameraOrderAction = nullptr;
  QDockWidget *mCameraPhotoDock = nullptr;
  QObject *mCameraPhotoCallbacks = nullptr;
  QListWidget *mCameraPhotosList = nullptr;
  QLabel *mCameraPhotoCaption = nullptr;
  QLabel *mCameraPhotoImage = nullptr;
  QPushButton *mCameraViewOriginal = nullptr;
  QToolButton *mCameraPhotoLocation = nullptr;
  QPushButton *mCameraLocatePose = nullptr;
  QThreadPool *mCameraPhotoReadPool = nullptr;
  QFileSystemWatcher *mCameraPhotoOriginalWatcher = nullptr;
  QProcess *mCameraPhotoInspection = nullptr;
  QString mCameraPhotoLookupKey;
  QJsonObject mCameraPhotoTaskReport;
  qsizetype mCameraPhotoSelected = -1;
  CameraPhotoStatus mCameraPhotoStatus = CameraPhotoStatus::Unlinked;
  bool mCameraPhotoPending = false;
  bool mCameraPhotoLocationFailed = false;
  bool mCameraPhotoLegacy = false;
  bool mCameraPhotoTaskOriginals = false;
  std::shared_ptr<std::atomic<quint64>> mCameraPhotoViewEpoch =
      std::make_shared<std::atomic<quint64>>(0);
  PhotoLocationOpener mPhotoLocationOpener;
  QAction *mTaskPreviewAction = nullptr;
  QAction *mPausePreviewAction = nullptr;
  QAction *mInspectAction = nullptr;
  QAction *mLockEditToolsAction = nullptr;
  QAction *mObservationTrackballAction = nullptr;
  QAction *mFindModelAction = nullptr;
  QAction *mShowSelectedModelsAction = nullptr;
  QAction *mHideSelectedModelsAction = nullptr;
  QAction *mIsolateSelectedModelsAction = nullptr;
  QAction *mShowAllModelsAction = nullptr;
  QAction *mE57IntensityAction = nullptr;
  QAction *mTextIntensityAction = nullptr;
  QAction *mMoveModelAction = nullptr;
  QAction *mRotateModelAction = nullptr;
  QAction *mScaleModelAction = nullptr;
  QAction *mRectangleAction = nullptr;
  QAction *mLassoAction = nullptr;
  QAction *mBrushAction = nullptr;
  QAction *mVisibleOnlyAction = nullptr;
  QAction *mClearSelectionAction = nullptr;
  QAction *mInvertSelectionAction = nullptr;
  QAction *mDeleteSelectionAction = nullptr;
  QAction *mUndoEditAction = nullptr;
  QAction *mRedoEditAction = nullptr;
  QAction *mExportCropAction = nullptr;
  QAction *mSourceCloudCropAction = nullptr;
  QAction *mExportModelAction = nullptr;
  QAction *mExportCoordinateReportAction = nullptr;
  QAction *mReloadModelMetadataAction = nullptr;
  QAction *mViewportGridSettingsAction = nullptr;
  QAction *mViewportDetailsAction = nullptr;
  QAction *mModelBasePlaneAction = nullptr;
  QAction *mWorldZeroPlaneAction = nullptr;
  QAction *mAutoScaleAction = nullptr;
  QActionGroup *mEditModeActionGroup = nullptr;
  QActionGroup *mRenderModeActionGroup = nullptr;
  QActionGroup *mScaleActionGroup = nullptr;
  QActionGroup *mReferencePlaneActionGroup = nullptr;
  QSpinBox *mBrushRadiusSpin = nullptr;

  int mUiScalePercent = 100;
  int mActiveTaskRow = -1;
  std::optional<PendingDatasetImport> mPendingDatasetImport;
  std::optional<PendingTraining> mPendingTraining;
  std::optional<PendingReconstruction> mPendingReconstruction;
  std::optional<PendingMesh> mPendingMesh;
  std::optional<PendingTrainingBatch> mPendingTrainingBatch;
  QString mResumeBatchPlan;
  bool mShowGeneratedMesh = false;
  QString mActiveWorkerState;
  std::optional<WorkerStatus> mLastWorkerStatus;
  qsizetype mSelectedPointCount = 0;
  qsizetype mDeletedPointCount = 0;
  qsizetype mCameraCount = 0;
  qsizetype mInvalidCameraCount = 0;
  bool mCameraDisplayDecimated = false;
  QString mCameraSourcePath;
  QString mCameraTrajectoryError;
  QString mLastCameraTrajectoryEventKey;
  QString mLiveTrainingPreviewPath;
  qint64 mLiveTrainingGaussianCount = 0;
  int mLastTrainingPreviewIteration = -1;
  ObservationFileIntegrity mLiveTrainingPreviewIntegrity;
  int mLastTrainingSparsePreviewIteration = -1;
  QString mLiveReconstructionPreviewPath;
  QString mLiveReconstructionDatasetPath;
  qint64 mLiveReconstructionPointCount = 0;
  int mLastReconstructionPreviewIteration = -1;
  bool mSceneReady = false;
  bool mModelReady = false;
  bool mModelSelected = false;
  bool mPreserveProjectTree = false;
  bool mPreserveSceneTreeSelection = false;
  bool mSelectionBusy = false;
  bool mClosePending = false;
  bool mExitConfirmed = false;
  bool mRecoveryBlocked = false;
  bool mDiscardRecoveryOnDestruction = false;
  bool mExternalBackupRunning = false;
  bool mSuppressSnapshots = false;
  bool mAutomaticUiScale = true;
  NativeViewport::RenderMode mRenderMode = NativeViewport::RenderMode::Points;
};

} // namespace gsw
