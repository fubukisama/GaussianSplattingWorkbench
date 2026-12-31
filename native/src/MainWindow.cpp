#include "MainWindow.h"
#include "SnapshotPlyIdentity.h"
#include "ModelImportDialog.h"
#include "MultiItemList.h"
#include "AdaptiveTableColumns.h"
#include "ManagedName.h"
#include "AppLanguage.h"
#include "NativeUpdateUi.h"
#include "NativeStartupHealth.h"

#include "AppTheme.h"
#include "BackendLocator.h"
#include "PythonProcessEnvironment.h"
#include "ColmapSupport.h"
#include "DatasetImportDialog.h"
#include "DatasetImportPlan.h"
#include "CameraDatasetInfo.h"
#include "DurableArtifactStore.h"
#include "ExternalBackupStore.h"
#include "ImportEnvironmentProbe.h"
#include "MediaProjectBootstrap.h"
#include "ModelExportDialog.h"
#include "MeshGenerationDialog.h"
#include "GeometryProductInfo.h"
#include "SceneCoordinates.h"
#include "SpzIO.h"
#include "GaussianGlb.h"
#include "GlbImportRecord.h"
#include <QTemporaryDir>
#include <memory>
#include "ReconstructionDialog.h"
#include "ResourceBudgetDialog.h"
#include "ResourceBudget.h"
#include "TrainingDialog.h"
#include "ReconstructionReviewDialog.h"
#include "TrainingRequestStore.h"
#include "ExistingTrainingDialog.h"
#include "RuntimeGuardDialog.h"
#include "QualityComparisonDialog.h"
#include "DepthPairDialog.h"
#include "ScaleConstraintsDialog.h"
#include "InitializationDialog.h"
#include "TrainingBatchDialog.h"
#include "WrappingCheckBox.h"
#include "TrainingEnvironmentProbe.h"
#include "TrainingMonitorWidget.h"
#include "TrainingOutputLocator.h"
#include "TrainingPauseController.h"
#include "GenerationHistoryStore.h"
#include "GenerationHistoryDialog.h"
#include "TaskRecord.h"
#include "TaskDetailsDialog.h"
#include "UntitledWorkspaceStorage.h"

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QClipboard>
#include <QColor>
#include <QCoreApplication>
#include <QCheckBox>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QEventLoop>
#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHash>
#include <QHeaderView>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QListWidget>
#include <QLocale>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPersistentModelIndex>
#include <QProcess>
#include <QProcessEnvironment>
#include <QProgressDialog>
#include <QSemaphore>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScopedValueRollback>
#include <QSettings>
#include <QSet>
#include <QScrollBar>
#include <QSpinBox>
#include <QStatusBar>
#include <QSignalBlocker>
#include <QStorageInfo>
#include <QTabWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTemporaryFile>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QTreeWidgetItemIterator>
#include <QUuid>
#include <QVBoxLayout>
#include <QUrl>
#include <QStyle>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <cmath>
#include <functional>
#include <atomic>
#include <utility>

namespace gsw {

namespace {
class ModelExportProgress final : public QProgressDialog {
public:
  using QProgressDialog::QProgressDialog;
  void beginCommit(ModelExportFormat format) {
    committing = true;
    setCancelButton(nullptr);
    if (format == ModelExportFormat::Glb)
      AppLanguage::bind(this, "labelText", AppLanguage::source("正在完成 GLB 写入，现已无法取消。"));
    else
      AppLanguage::bind(this, "labelText", AppLanguage::source("正在完成带贴图网格的写入，现已无法取消。"));
  }
  void reject() override {
    if (!committing) QProgressDialog::reject();
  }

protected:
  void closeEvent(QCloseEvent *event) override {
    if (committing) event->ignore();
    else QProgressDialog::closeEvent(event);
  }

private:
  bool committing = false;
};

class ProjectFileProgress final {
public:
  ProjectFileProgress(WorkspaceDocument &document,QWidget *parent,const QString &label)
      :doc(document),dialog(label,QCoreApplication::translate("Workbench","取消"),0,1000,parent){
    dialog.setWindowModality(Qt::ApplicationModal);dialog.setMinimumDuration(500);
    dialog.setAutoClose(false);dialog.setAutoReset(false);timer.start();dialog.setValue(0);
    doc.setPackageProgress([this](qint64 count,qint64 total){
      if(timer.elapsed()>=100){
        timer.restart();
        if(total>0){dialog.setRange(0,1000);dialog.setValue(int(std::clamp(double(count)/double(total),0.,1.)*1000));}
        else dialog.setRange(0,0);
        QCoreApplication::processEvents(QEventLoop::AllEvents,4);
      }
      return !dialog.wasCanceled();
    });
  }
  ~ProjectFileProgress(){doc.setPackageProgress({});}
private:
  WorkspaceDocument &doc; QProgressDialog dialog; QElapsedTimer timer;
};

QColor taskStateColor(const QString &state) {
  const auto theme = AppTheme::currentTheme();
  if (state == QStringLiteral("running"))
    return AppTheme::color(theme, UiColorRole::ActionInk);
  if (state == QStringLiteral("done"))
    return AppTheme::color(theme, UiColorRole::Success);
  if (state == QStringLiteral("cancelled") || state == QStringLiteral("paused"))
    return AppTheme::color(theme, UiColorRole::Warning);
  if (state == QStringLiteral("failed"))
    return AppTheme::color(theme, UiColorRole::Danger);
  return qApp->palette().color(QPalette::Text);
}

QString compactPath(const QString &path) {
  return path.isEmpty() ? QStringLiteral("-") : QDir::toNativeSeparators(path);
}

QString comparablePath(const QString &path) {
  const QFileInfo info(path);
  const QString canonical = info.canonicalFilePath();
  return QDir::cleanPath(canonical.isEmpty() ? info.absoluteFilePath()
                                             : canonical);
}

Qt::CaseSensitivity localPathCaseSensitivity() {
#ifdef Q_OS_WIN
  return Qt::CaseInsensitive;
#else
  return Qt::CaseSensitive;
#endif
}

bool pathsReferToSameLocation(const QString &left, const QString &right) {
  return comparablePath(left).compare(comparablePath(right),
                                      localPathCaseSensitivity()) == 0;
}

bool pathIsWithinDirectory(const QString &path, const QString &directory) {
  if (path.isEmpty() || directory.isEmpty()) {
    return false;
  }

  const QString root = comparablePath(directory);
  const QString candidate = comparablePath(path);
  const QString relative = QDir(root).relativeFilePath(candidate);
  return !relative.isEmpty() && relative != QStringLiteral("..") &&
         !relative.startsWith(QStringLiteral("../")) &&
         !relative.startsWith(QStringLiteral("..\\")) &&
         !QDir::isAbsolutePath(relative);
}

QString formatFileSize(const qint64 bytes) {
  if (bytes >= 1024LL * 1024LL * 1024LL) {
    return QStringLiteral("%1 GB").arg(
        static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
  }
  if (bytes >= 1024LL * 1024LL) {
    return QStringLiteral("%1 MB").arg(
        static_cast<double>(bytes) / (1024.0 * 1024.0), 0, 'f', 1);
  }
  return QStringLiteral("%1 KB").arg(std::max<qint64>(1, bytes / 1024));
}

QString safeFileName(QString value) {
  value.replace(QRegularExpression(QStringLiteral(R"([<>:"/\\|?*]+)")),
                QStringLiteral("_"));
  value = value.trimmed();
  return value.isEmpty() ? QStringLiteral("gaussian-scene") : value;
}

struct ResolvedTrainingPointCloud final {
  QString path;
  int iteration = 0;
  PlyMetadata metadata;
};

bool hasRecordedTrainingCoordinates(const ResolvedTrainingPointCloud &checkpoint,
                                    const QString &outputDirectory) {
  const QFileInfo info(checkpoint.path);
  return QFileInfo(info.dir().filePath(info.completeBaseName() + QStringLiteral(".camera-scale.json"))).exists() ||
      QFileInfo(QDir(outputDirectory).filePath(QStringLiteral("training-camera-contract.json"))).exists();
}

struct ExternalBackupTaskResult final {
  std::optional<ExternalBackupSnapshot> snapshot;
  QString error;
};

std::optional<ResolvedTrainingPointCloud>
resolveTrainingPointCloud(const QString &outputDirectory,
                          const std::optional<int> expectedIteration,
                          QString *errorMessage = nullptr) {
  const QString delivered=verifiedTrainingDeliveryPath(outputDirectory,expectedIteration.value_or(-1));
  if(!delivered.isEmpty()) {
    const auto metadata=WorkspaceDocument::inspectPly(delivered,errorMessage);
    if(metadata.valid && metadata.looksLikeGaussianSplat()) {
      QFile receipt(QDir(outputDirectory).filePath(QStringLiteral("model-delivery.json")));
      if(receipt.open(QIODevice::ReadOnly) && receipt.size()<=16*1024*1024)
        return ResolvedTrainingPointCloud{delivered,QJsonDocument::fromJson(receipt.readAll()).object()
            .value(QStringLiteral("iteration")).toInt(-1),metadata};
    }
  }
  const QDir pointCloudRoot(
      QDir(outputDirectory).filePath(QStringLiteral("point_cloud")));
  QList<int> iterations;
  if (expectedIteration.has_value()) {
    iterations.append(expectedIteration.value());
  } else if (pointCloudRoot.exists()) {
    static const QRegularExpression iterationPattern(
        QStringLiteral(R"(^iteration_(\d+)$)"));
    const QFileInfoList entries = pointCloudRoot.entryInfoList(
        QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    for (const QFileInfo &entry : entries) {
      const QRegularExpressionMatch match =
          iterationPattern.match(entry.fileName());
      if (!match.hasMatch()) {
        continue;
      }
      bool parsed = false;
      const int iteration = match.captured(1).toInt(&parsed);
      if (parsed) {
        iterations.append(iteration);
      }
    }
    std::sort(iterations.begin(), iterations.end(), std::greater<int>());
  }

  QString lastError;
  for (const int iteration : iterations) {
    const QString path = pointCloudRoot.filePath(
        QStringLiteral("iteration_%1/point_cloud.ply").arg(iteration));
    QString inspectionError;
    const PlyMetadata metadata =
        WorkspaceDocument::inspectPly(path, &inspectionError);
    if (metadata.valid && metadata.vertexCount > 0 && metadata.fileSize > 0 &&
        metadata.looksLikeGaussianSplat()) {
      return ResolvedTrainingPointCloud{QFileInfo(path).absoluteFilePath(),
                                        iteration, metadata};
    }
    lastError = inspectionError.isEmpty()
                    ? QCoreApplication::translate("Workbench", "PLY 缺少有效顶点或 3DGS 属性：%1")
                          .arg(QDir::toNativeSeparators(path))
                    : inspectionError;
  }

  if (errorMessage != nullptr) {
    if (!lastError.isEmpty()) {
      *errorMessage = lastError;
    } else if (expectedIteration.has_value()) {
      *errorMessage =
          QCoreApplication::translate("Workbench", "未找到第 %1 次迭代的 point_cloud.ply：%2")
              .arg(expectedIteration.value())
              .arg(QDir::toNativeSeparators(pointCloudRoot.absolutePath()));
    } else {
      *errorMessage =
          QCoreApplication::translate("Workbench", "尚未生成可用的 3DGS point_cloud.ply：%1")
              .arg(QDir::toNativeSeparators(pointCloudRoot.absolutePath()));
    }
  }
  return std::nullopt;
}

QString publishedTrainingCheckpointGroup(const QString &outputDirectory,
                                         const QString &resultSceneId) {
  // Display names and output basenames are not unique across experiments.
  // Object identity also survives project relocation and Save As.
  return safeFileName(QFileInfo(outputDirectory).fileName()) +
      QLatin1Char('-') + QString::fromLatin1(QCryptographicHash::hash(
          resultSceneId.toUtf8(), QCryptographicHash::Sha256).toHex().left(32));
}

std::optional<ResolvedTrainingPointCloud> publishDurableTrainingPointCloud(
    const ResolvedTrainingPointCloud &checkpoint, const QString &projectRoot,
    const QString &outputDirectory, const QString &resultSceneId,
    QString *errorMessage = nullptr) {
  const auto group = publishedTrainingCheckpointGroup(outputDirectory, resultSceneId);
  const auto coordinateMetadata=parsePlyCoordinateMetadata({},checkpoint.path,true);
  const bool restored=coordinateMetadata.provenance.value(QStringLiteral("schema"))==QStringLiteral("gsw.coordinate_export/1");
  const QString destination =
      QDir(projectRoot)
          .filePath(QStringLiteral(
                        ".gsw/checkpoints/training/%1/iteration_%2/"
                        "%3")
                        .arg(group)
                        .arg(checkpoint.iteration)
                        .arg(restored?QStringLiteral("point_cloud-metric-m.ply"):QStringLiteral("point_cloud.ply")));
  const QFileInfo checkpointInfo(checkpoint.path);
  const QString sourceScalePath = checkpointInfo.dir().filePath(
      checkpointInfo.completeBaseName() + QStringLiteral(".camera-scale.json"));
  const QFileInfo sourceScaleInfo(sourceScalePath);
  QString expectedPlySha;
  QString expectedScaleSha;
  QString cameraSource;
  QString cameraName;
  if (sourceScaleInfo.exists()) {
    QFile scaleFile(sourceScalePath);
    const bool readable = sourceScaleInfo.isFile() && !sourceScaleInfo.isSymLink() &&
        sourceScaleInfo.size() <= 16 * 1024 * 1024 && scaleFile.open(QIODevice::ReadOnly);
    const QByteArray scaleBytes = readable ? scaleFile.readAll() : QByteArray();
    const QJsonObject scale = QJsonDocument::fromJson(scaleBytes).object();
    expectedScaleSha = QString::fromLatin1(QCryptographicHash::hash(scaleBytes, QCryptographicHash::Sha256).toHex());
    expectedPlySha = scale.value(QStringLiteral("ply_sha256")).toString();
    QFile sourcePly(checkpoint.path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    const bool plyReadable = sourcePly.open(QIODevice::ReadOnly) && hash.addData(&sourcePly);
    const QString actualSha = plyReadable ? QString::fromLatin1(hash.result().toHex()) : QString();
    const QString schema=scale.value(QStringLiteral("schema")).toString();
    if ((schema != QStringLiteral("gsw.training_camera_contract/1") && schema!=QStringLiteral("gsw.coordinate_export/1")) ||
        !coordinateMetadata.validationError.isEmpty() ||
        expectedPlySha.size() != 64 || actualSha != expectedPlySha) {
      if (errorMessage) *errorMessage = QCoreApplication::translate("Workbench", "训练模型的尺度记录缺失、损坏或与 PLY 校验和不匹配；未发布该模型。");
      return std::nullopt;
    }
    if(restored) {
      const auto reference=scale.value(QStringLiteral("camera_reference")).toObject();
      cameraName=reference.value(QStringLiteral("path")).toString();
      cameraSource=checkpointInfo.dir().filePath(cameraName);
      QFile cameras(cameraSource);QCryptographicHash cameraHash(QCryptographicHash::Sha256);
      if(cameraName.isEmpty() || QFileInfo(cameraName).fileName()!=cameraName ||
          QFileInfo(cameraSource).isSymLink() || !cameras.open(QIODevice::ReadOnly) ||
          !cameraHash.addData(&cameras) || QString::fromLatin1(cameraHash.result().toHex())!=reference.value(QStringLiteral("sha256")).toString()) {
        if(errorMessage) *errorMessage=QCoreApplication::translate("Workbench", "训练模型的尺度记录缺失、损坏或与 PLY 校验和不匹配；未发布该模型。");
        return std::nullopt;
      }
    }
  } else if (QFileInfo(QDir(outputDirectory).filePath(QStringLiteral("training-camera-contract.json"))).exists()) {
    if (errorMessage) *errorMessage = QCoreApplication::translate("Workbench", "训练模型缺少对应的 camera-scale 记录；不会猜测或借用其他模型的尺度。");
    return std::nullopt;
  }
  // Camera calibration and backend identity belong to the protected result,
  // not only to the disposable training-output directory.
  for (const QString &name : {QStringLiteral("cameras.json"),
       QStringLiteral("training_backend.json"),
       QStringLiteral("reconstruction_quality.json")}) {
    if(restored && name==QStringLiteral("cameras.json")) continue;
    const QString source = QDir(outputDirectory).filePath(name);
    if (QFileInfo::exists(source) && !DurableArtifactStore::publish(source,
        QFileInfo(destination).absoluteDir().filePath(name), errorMessage).isValid())
      return std::nullopt;
  }
  if(!cameraSource.isEmpty() && !DurableArtifactStore::publish(cameraSource,
      QFileInfo(destination).absoluteDir().filePath(cameraName),errorMessage).isValid()) return std::nullopt;
  const DurableArtifact artifact = DurableArtifactStore::publish(
      checkpoint.path, destination, errorMessage);
  if (!artifact.isValid()) {
    return std::nullopt;
  }
  if (!expectedPlySha.isEmpty()) {
    if (artifact.sha256 != expectedPlySha) {
      if (errorMessage) *errorMessage = QCoreApplication::translate("Workbench", "训练模型在发布时发生变化，尺度记录不再匹配；未关联该模型。");
      return std::nullopt;
    }
    const QFileInfo durableInfo(destination);
    const QString durableScalePath = durableInfo.dir().filePath(
        durableInfo.completeBaseName() + QStringLiteral(".camera-scale.json"));
    const auto scaleArtifact = DurableArtifactStore::publish(sourceScalePath, durableScalePath, errorMessage);
    if (!scaleArtifact.isValid()) return std::nullopt;
    if (scaleArtifact.sha256 != expectedScaleSha) {
      if (errorMessage) *errorMessage = QCoreApplication::translate("Workbench", "训练模型在发布时发生变化，尺度记录不再匹配；未关联该模型。");
      return std::nullopt;
    }
    if (!DurableArtifactStore::verify(durableScalePath, errorMessage)) return std::nullopt;
  }
  return ResolvedTrainingPointCloud{artifact.path, checkpoint.iteration,
                                    checkpoint.metadata};
}

QString workerStageLabel(const QString &stage) {
  const QHash<QString, QString> labels = {
      {QStringLiteral("queued"), QCoreApplication::translate("Workbench", "排队")},
      {QStringLiteral("preparing"), QCoreApplication::translate("Workbench", "准备")},
      {QStringLiteral("archiving"), QCoreApplication::translate("Workbench", "归档原文件")},
      {QStringLiteral("copying_images"), QCoreApplication::translate("Workbench", "复制图像")},
      {QStringLiteral("extracting_frames"), QCoreApplication::translate("Workbench", "视频抽帧")},
      {QStringLiteral("masks"), QCoreApplication::translate("Workbench", "处理蒙版")},
      {QStringLiteral("finalizing"), QCoreApplication::translate("Workbench", "提交数据集")},
      {QStringLiteral("environment"), QCoreApplication::translate("Workbench", "检查环境")},
      {QStringLiteral("coordinate_export"), QCoreApplication::translate("Workbench", "恢复坐标与生成交付物")},
      {QStringLiteral("mesh_inputs"), QCoreApplication::translate("Workbench", "准备网格输入")},
      {QStringLiteral("mesh"), QCoreApplication::translate("Workbench", "生成网格")},
      {QStringLiteral("mesh_validation"), QCoreApplication::translate("Workbench", "校验网格")},
      {QStringLiteral("mesh_ready"), QCoreApplication::translate("Workbench", "网格已就绪")},
      {QStringLiteral("texture"), QCoreApplication::translate("Workbench", "烘焙照片纹理")},
      {QStringLiteral("texture_preview"), QCoreApplication::translate("Workbench", "准备材质预览")},
      {QStringLiteral("texture_ready"), QCoreApplication::translate("Workbench", "贴图网格已就绪")},
      {QStringLiteral("prepare"), QCoreApplication::translate("Workbench", "准备训练")},
      {QStringLiteral("colmap"), QCoreApplication::translate("Workbench", "COLMAP 重建")},
      {QStringLiteral("train"), QCoreApplication::translate("Workbench", "训练")},
      {QStringLiteral("batch_run"), QCoreApplication::translate("Workbench", "训练")},
      {QStringLiteral("batch_between_runs"), QCoreApplication::translate("Workbench", "已暂停")},
      {QStringLiteral("batch_optimizer_checkpoint"), QCoreApplication::translate("Workbench", "已暂停")},
      {QStringLiteral("batch_child_stopped"), QCoreApplication::translate("Workbench", "任务已结束")},
      {QStringLiteral("batch_completed"), QCoreApplication::translate("Workbench", "任务已结束")},
      {QStringLiteral("paused"), QCoreApplication::translate("Workbench", "已暂停")},
      {QStringLiteral("done"), QCoreApplication::translate("Workbench", "完成")},
      {QStringLiteral("failed"), QCoreApplication::translate("Workbench", "失败")},
      {QStringLiteral("cancelled"), QCoreApplication::translate("Workbench", "已取消")},
  };
  return labels.value(stage, stage);
}

bool twoDgsAvailable(const QString &repositoryRoot) {
  QStringList candidates;
  QDir volume(repositoryRoot);
  while (volume.cdUp()) {}
  const QString configured = qEnvironmentVariable("TWO_DGS_DIR");
  if (!configured.isEmpty()) {
    candidates.append(configured);
  } else {
    candidates.append(QDir(repositoryRoot).filePath(QStringLiteral("2dgs")));
    candidates.append(volume.filePath(
        QStringLiteral("Gaussian-Scene-Workbench-Runtime/2dgs")));
    candidates.append(
        QDir(QDir::homePath()).filePath(QStringLiteral("Documents/2dgs")));
  }
  // Match the worker's precedence, including an invalid explicit override:
  // never report a different fallback source as ready behind the user's back.
  for (const QString &candidate : candidates) {
    if (!QFileInfo::exists(QDir(candidate).filePath(QStringLiteral("train.py"))))
      continue;
    QString python = qEnvironmentVariable("TWO_DGS_PYTHON");
    if (python.isEmpty()) {
      python = QDir(candidate).filePath(QStringLiteral(".venv/Scripts/python.exe"));
      if (!QFileInfo::exists(python))
        python = volume.filePath(
            QStringLiteral("conda/envs/gsw_2dgs/python.exe"));
    }
    return QFileInfo::exists(python);
  }
  return false;
}

bool hasImportRecoveryArtifacts(const QString &datasetRoot) {
  const QDir directory(datasetRoot);
  if (!directory.exists()) {
    return false;
  }

  static const QRegularExpression artifactPattern(QStringLiteral(
      R"(^\..+\.(?:import-transaction\.json|import-.+|backup-.+)$)"));
  const QFileInfoList entries = directory.entryInfoList(
      QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
  return std::any_of(
      entries.cbegin(), entries.cend(), [](const QFileInfo &entry) {
        return artifactPattern.match(entry.fileName()).hasMatch();
      });
}

QString backendUnavailableMessage(const QString &repositoryRoot,
                                  const QString &workerScript,
                                  const QString &pythonPath) {
  const QString missing = QCoreApplication::translate("Workbench", "<未发现>");
  const QString applicationDirectory =
      QDir::toNativeSeparators(QCoreApplication::applicationDirPath());
  const QString backend = repositoryRoot.isEmpty()
                              ? missing
                              : QDir::toNativeSeparators(repositoryRoot);
  const QString worker = QFileInfo(workerScript).isFile()
                             ? QDir::toNativeSeparators(workerScript)
                             : missing;
  const QString python =
      pythonPath.isEmpty() ? missing : QDir::toNativeSeparators(pythonPath);

  QStringList checkedCandidates;
  const QStringList candidates =
      BackendLocator::gaussianPythonCandidates(repositoryRoot);
  constexpr qsizetype maximumDisplayedCandidates = 12;
  for (qsizetype index = 0;
       index < std::min(candidates.size(), maximumDisplayedCandidates);
       ++index) {
    checkedCandidates.append(
        QStringLiteral("  - %1").arg(candidates.at(index)));
  }
  if (candidates.size() > maximumDisplayedCandidates) {
    checkedCandidates.append(
        QCoreApplication::translate("Workbench", "  - …另有 %1 个候选路径")
            .arg(candidates.size() - maximumDisplayedCandidates));
  }

  return QCoreApplication::translate("Workbench", "未找到可用的原生计算后端或 gaussian_splatting Python 环境。\n\n"
             "应用目录：%1\n"
             "后端目录：%2\n"
             "Worker：%3\n"
             "Python：%4\n\n"
             "已检查的 Python 候选路径：\n%5\n\n"
             "请确认安装包目录完整；如使用自定义位置，可设置 "
             "GSW_BACKEND_ROOT 和 GAUSSIAN_SPLATTING_CONDA_PREFIX。")
      .arg(applicationDirectory, backend, worker, python,
           checkedCandidates.isEmpty()
               ? QCoreApplication::translate("Workbench", "  - <无候选路径>")
               : checkedCandidates.join(QLatin1Char('\n')));
}
} // namespace

void addWorkbenchDepthPairAction(QMenu *menu, QWidget *owner,
                                 std::function<QString()> currentProjectRoot) {
  addDepthPairAction(menu, owner, std::move(currentProjectRoot), pythonProcessEnvironment);
}

MainWindow::MainWindow(QWidget *parent, PhotoLocationOpener photoLocationOpener)
    : QMainWindow(parent), mWorkspace(this), mProcessSupervisor(this) {
  mPhotoLocationOpener = std::move(photoLocationOpener);
  const QStringList appArguments = qApp->arguments();
  mDiscardRecoveryOnDestruction =
      std::any_of(appArguments.cbegin(), appArguments.cend(),
                  [](const QString &argument) {
                    return argument.startsWith(QStringLiteral("--smoke-test"));
                  });
  mUiScalePercent = qApp->property("gswUiScalePercent").toInt();
  if (mUiScalePercent <= 0) {
    mUiScalePercent = 100;
  }
  mAutomaticUiScale = qApp->property("gswAutomaticUiScale").toBool();

  mUiAdaptTimer = new QTimer(this);
  mUiAdaptTimer->setSingleShot(true);
  mUiAdaptTimer->setInterval(160);
  connect(mUiAdaptTimer, &QTimer::timeout, this,
          &MainWindow::refreshAutomaticUiScale);

  mAutomaticThemeTimer = new QTimer(this);
  mAutomaticThemeTimer->setObjectName(QStringLiteral("automaticThemeTimer"));
  mAutomaticThemeTimer->setSingleShot(true);
  mAutomaticThemeTimer->setTimerType(Qt::PreciseTimer);
  connect(mAutomaticThemeTimer, &QTimer::timeout, this,
          &MainWindow::refreshAutomaticTheme);
  connect(qApp, &QGuiApplication::applicationStateChanged, this,
          [this](Qt::ApplicationState state) {
            if (state == Qt::ApplicationActive) refreshAutomaticTheme();
          });

  QString recoveryBaseError;
  const QString recoveryBase =
      defaultUntitledWorkspaceBase(&recoveryBaseError);
  if (!recoveryBase.isEmpty()) {
    mRecoveryStore = std::make_unique<RecoveryStore>(recoveryBase);
    QString scanError;
    mStartupRecovery = mRecoveryStore->recoverableWorkspaces(&scanError);
    if (!scanError.isEmpty()) {
      recoveryBaseError = scanError;
    }
  }

  setObjectName(QStringLiteral("mainWindow"));
  AppLanguage::bind(this, "windowTitle", AppLanguage::source("Native Preview"));
  setDockOptions(QMainWindow::AnimatedDocks | QMainWindow::AllowNestedDocks |
                 QMainWindow::AllowTabbedDocks);
  updateEffectiveWindowMinimum();

  mViewport = new NativeViewport(this);
  setCentralWidget(mViewport);
  // A launch is not a health claim. Acknowledge only the first actual composed
  // base viewport, without waiting for a model, changing focus, or starting work.
  connect(mViewport, &QOpenGLWidget::frameSwapped, this, [this] {
    if (property("gswStartupHealthReported").toBool() || !isVisible() ||
        !mViewport->isValid() || mViewport->renderedFrameSerial() == 0 ||
        !mViewport->startupBaseRenderingAvailable()) return;
    setProperty("gswStartupHealthReported", true);
    reportNativeStartupReady(quintptr(winId()), "main-window-base-viewport");
  });
  mViewport->setAcceptDrops(true);
  mViewport->installEventFilter(this);
  setAcceptDrops(true);
  installEventFilter(this);
  mWorkspaceDropCard = new QFrame(mViewport);
  mWorkspaceDropCard->setObjectName(QStringLiteral("workspaceDropCard"));
  mWorkspaceDropCard->setAttribute(Qt::WA_TransparentForMouseEvents);
  auto *dropLayout = new QVBoxLayout(mWorkspaceDropCard);
  dropLayout->setContentsMargins(16, 12, 16, 12);
  dropLayout->setSpacing(6);
  mWorkspaceDropTitle = new QLabel(mWorkspaceDropCard);
  mWorkspaceDropTitle->setObjectName(QStringLiteral("workspaceDropTitle"));
  mWorkspaceDropDetail = new QLabel(mWorkspaceDropCard);
  mWorkspaceDropDetail->setObjectName(QStringLiteral("workspaceDropDetail"));
  for (auto *label : {mWorkspaceDropTitle, mWorkspaceDropDetail}) {
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    dropLayout->addWidget(label);
  }
  mWorkspaceDropCard->hide();
  AppLanguage::bind(mWorkspaceDropCard, "accessibleName", AppLanguage::source("拖放导入"));
  AppLanguage::onChanged(this, [this] {
    if (mWorkspaceDropCard->isVisible()) refreshWorkspaceDropFeedback();
    if (!mWorkspaceDropSummary.isEmpty() && statusBar()->currentMessage() == mWorkspaceDropSummary)
      showWorkspaceDropSummary(mWorkspaceDropCompleted, mWorkspaceDropTotal);
  });
  connect(&mProcessSupervisor, &ProcessSupervisor::runningChanged, this, [this] {
    if (mWorkspaceDropCard->isVisible()) refreshWorkspaceDropFeedback();
  });
  {
    QSettings settings;
    ResourceBudgetPolicy policy;
    policy.mode = settings.value(QStringLiteral("view/resourceBudgetMode"), QStringLiteral("auto")).toString()
                          == QStringLiteral("manual")
        ? ResourceBudgetPolicy::Mode::Manual : ResourceBudgetPolicy::Mode::Automatic;
    policy.ramLimitMiB = settings.value(QStringLiteral("view/resourceRamLimitMiB"), policy.ramLimitMiB).toLongLong();
    policy.gpuLimitMiB = settings.value(QStringLiteral("view/resourceGpuLimitMiB"), policy.gpuLimitMiB).toLongLong();
    mViewport->setResourceBudgetPolicy(policy);
  }

  createActions();
  createProjectDock();
  createInspectorDock();
  createCameraPhotoDock();
  createTaskDock();
  createEditHistoryDock();
  createMenus();
  createToolBars();
  createStatusBar();
  connectServices();
  restoreWindowState();
  applyUiScale(mUiScalePercent, false);
  scheduleAutomaticUiScale();
  QString untitledError;
  const bool untitledReady =
      beginUntitledProject(QCoreApplication::translate("Workbench", "未命名工程"), &untitledError);
  updateWorkspaceUi();
  appendTaskEvent(QCoreApplication::translate("Workbench", "原生桌面预览版已启动。"));
  if (untitledReady) {
    appendTaskEvent(
        QCoreApplication::translate("Workbench", "已建立未命名工程；可先导入和处理，稍后再保存。"));
  } else {
    appendTaskEvent(
        QCoreApplication::translate("Workbench", "无法建立未命名工程：%1").arg(untitledError));
    QTimer::singleShot(0, this, [this, untitledError]() {
      showError(QCoreApplication::translate("Workbench", "无法准备临时工作区"), untitledError);
    });
  }
  if (!recoveryBaseError.isEmpty()) {
    appendTaskEvent(
        QCoreApplication::translate("Workbench", "恢复存储检查提示：%1").arg(recoveryBaseError));
  }

  mRecoveryCheckpointTimer = new QTimer(this);
  mRecoveryCheckpointTimer->setInterval(30000);
  connect(mRecoveryCheckpointTimer, &QTimer::timeout, this, [this]() {
    checkpointCurrentRecovery();
    snapshotCurrentProject();
  });
  mRecoveryCheckpointTimer->start();
  AppLanguage::onChanged(this, [this]() { retranslateUi(); });
  refreshAutomaticTheme();
}

MainWindow::~MainWindow() {
  stopCameraPhotoCallbacks();
  if (mCameraPhotoInspection) {
    auto *process = std::exchange(mCameraPhotoInspection, nullptr);
    process->disconnect(this);
    process->kill();
  }
  mProcessSupervisor.shutdown();
  if (mDiscardRecoveryOnDestruction) {
    discardCurrentRecovery();
  }
}

bool MainWindow::openProjectFile(const QString &filePath) {
  return openProjectFileImpl(filePath,nullptr);
}
bool MainWindow::openProjectFileImpl(const QString &filePath,const RecoveryWorkspace *recovery) {
  if(mPackageIoBusy)return false;
  if (mProcessSupervisor.isRunning()) {
    QMessageBox::information(
        this, QCoreApplication::translate("Workbench", "任务仍在运行"),
        QCoreApplication::translate("Workbench", "请先停止或等待当前任务结束，再切换工程。"));
    return false;
  }
  if (!confirmDiscardChanges()) {
    return false;
  }
  mSuppressSnapshots = true;
  QString error;
  bool loaded=false;
  {
    QScopedValueRollback<bool> guard(mPackageIoBusy,true);
    std::unique_ptr<ProjectFileProgress> progress;
    if(portable::isFile(filePath)&&!portable::legacyJson(filePath))progress=std::make_unique<ProjectFileProgress>(mWorkspace,this,
        QCoreApplication::translate("Workbench","正在校验并打开单文件工程…"));
    loaded=recovery?mWorkspace.restorePackageSession(*recovery,&error):mWorkspace.load(filePath,&error);
  }
  if (!loaded) {
    mSuppressSnapshots = false;
    showError(QCoreApplication::translate("Workbench", "无法打开工程"), error);
    return false;
  }
  mResumeBatchPlan.clear();
  mViewport->resetProjectSession();
  if (mCurrentRecovery.has_value() &&
      !pathsReferToSameLocation(mCurrentRecovery->rootPath,
                                mWorkspace.rootPath())) {
    QString discardError;
    if (!discardCurrentRecovery(&discardError)) {
      appendTaskEvent(
          QCoreApplication::translate("Workbench", "旧恢复工作区清理失败：%1").arg(discardError));
    }
  }
  if(mWorkspace.packageSession())mCurrentRecovery=mWorkspace.packageSession();
  mRecoveryBlocked = true;
  updateWorkspaceUi();
  statusBar()->showMessage(QCoreApplication::translate("Workbench", "正在检查未完成的导入事务…"));
  QApplication::setOverrideCursor(Qt::WaitCursor);
  const bool recovered = recoverInterruptedProjectImports(&error);
  QApplication::restoreOverrideCursor();
  statusBar()->clearMessage();
  if (!recovered) {
    updateWorkspaceUi();
    appendTaskEvent(QCoreApplication::translate("Workbench", "工程已打开，但未完成的导入事务恢复失败：%1")
                        .arg(error));
    showError(QCoreApplication::translate("Workbench", "无法恢复未完成的导入"),
              QCoreApplication::translate("Workbench", "工程已打开，但数据集导入事务尚未恢复。请勿手动修改 datasets "
                  "目录中的隐藏事务文件；修复后重新打开工程即可重试。\n\n%1")
                  .arg(error));
    mSuppressSnapshots = false;
    return false;
  }
  mRecoveryBlocked = false;
  if (mWorkspace.hasPendingDataMigration()) {
    statusBar()->showMessage(QCoreApplication::translate("Workbench", "正在完成上次中断的工程数据迁移…"));
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const bool migrated = finalizePendingProjectSave(&error);
    QApplication::restoreOverrideCursor();
    statusBar()->clearMessage();
    if (!migrated) {
      appendTaskEvent(
          QCoreApplication::translate("Workbench", "工程已打开，但待迁移数据尚未完成：%1").arg(error));
      showError(QCoreApplication::translate("Workbench", "工程数据迁移待恢复"),
                QCoreApplication::translate("Workbench", "工程清单已安全打开，当前数据仍保留在原工作区。"
                               "可修复目标位置后再次保存以重试迁移。\n\n%1")
                    .arg(error));
    }
  }

  if ((!mWorkspace.packageSession() || recovery) && mRecoveryStore != nullptr &&
      !mWorkspace.projectFilePath().isEmpty() &&
      !mWorkspace.hasPendingDataMigration()) {
    QString snapshotError;
    const QList<ProjectSnapshot> snapshots =
        mRecoveryStore->projectSnapshots(mWorkspace.rootPath(),
                                         &snapshotError);
    if (!snapshots.isEmpty()) {
      const ProjectSnapshot latest = snapshots.constFirst();
      const QByteArray snapshotJson =
          mRecoveryStore->projectSnapshotJson(latest, &snapshotError);
      const QJsonDocument snapshotDocument =
          QJsonDocument::fromJson(snapshotJson);
      const QJsonDocument currentDocument =
          QJsonDocument::fromJson(mWorkspace.recoveryManifestJson());
      if (snapshotDocument.isObject() && currentDocument.isObject()) {
        QJsonObject snapshotProject = snapshotDocument.object();
        QJsonObject currentProject = currentDocument.object();
        const QString plyNotice = snapshotPly::notice(snapshotProject);
        snapshotProject.remove(snapshotPly::key);
        snapshotProject.remove(QStringLiteral("updatedUtc"));
        currentProject.remove(QStringLiteral("updatedUtc"));
        const QString snapshotRoot =
            snapshotProject.value(QStringLiteral("rootPath")).toString();
        const bool sameManagedRoot =
            QDir::isAbsolutePath(snapshotRoot) &&
            pathsReferToSameLocation(snapshotRoot, mWorkspace.rootPath());
        if (sameManagedRoot && snapshotProject != currentProject) {
          const QMessageBox::StandardButton recoverSnapshot =
              QMessageBox::question(
                  this, QCoreApplication::translate("Workbench", "发现较新的自动恢复版本"),
                  QCoreApplication::translate("Workbench", "检测到异常退出前保存的工程状态，与当前工程文件不同。"
                      "是否将它恢复为一个新工程文件？\n\n快照时间：%1")
                      .arg(latest.createdUtc.toLocalTime().toString(
                          QStringLiteral("yyyy-MM-dd HH:mm:ss"))) +
                      (plyNotice.isEmpty() ? QString() : QStringLiteral("\n\n") + plyNotice),
                  QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
          if (recoverSnapshot == QMessageBox::Yes) {
            if(mWorkspace.packageSession()){
              if(!mWorkspace.restorePackageSnapshot(snapshotJson,&snapshotError))
                showError(QCoreApplication::translate("Workbench","无法恢复自动快照"),snapshotError);
            } else {
            const QFileInfo currentProjectFile(
                mWorkspace.projectFilePath());
            QString stem = currentProjectFile.fileName();
            const QString suffix = QStringLiteral(".gsw.json");
            if (stem.endsWith(suffix, Qt::CaseInsensitive)) {
              stem.chop(suffix.size());
            }
            const QString recoveredPath =
                QDir(currentProjectFile.absolutePath())
                    .filePath(
                        QStringLiteral("%1-autosave-recovered-%2.gsw.json")
                            .arg(stem,
                                 QDateTime::currentDateTime().toString(
                                     QStringLiteral("yyyyMMdd-HHmmss"))));
            if (mRecoveryStore->restoreProjectSnapshot(
                    latest, recoveredPath, &snapshotError) &&
                mWorkspace.load(recoveredPath, &snapshotError)) {
              mResumeBatchPlan.clear();
              mViewport->resetProjectSession();
              appendTaskEvent(
                  QCoreApplication::translate("Workbench", "已恢复异常退出前的自动快照：%1")
                      .arg(QDir::toNativeSeparators(recoveredPath)));
            } else {
              showError(QCoreApplication::translate("Workbench", "无法恢复自动快照"),
                        snapshotError);
            }
            }
          }
        }
      }
    }
    if (!snapshotError.isEmpty()) {
      appendTaskEvent(
          QCoreApplication::translate("Workbench", "自动快照检查提示：%1").arg(snapshotError));
    }
  }
  // Compare the saved project with autosaves before importing a recovered
  // training result. Our own recovery must not look like a newer crash edit.
  QString trainingRecoveryError;
  if (!recoverInterruptedTraining(&trainingRecoveryError)) {
    appendTaskEvent(
        QCoreApplication::translate("Workbench", "工程已打开，但未完成训练的检查点恢复失败：%1")
            .arg(trainingRecoveryError));
    QMessageBox::warning(
        this, QCoreApplication::translate("Workbench", "训练检查点恢复待处理"),
        QCoreApplication::translate("Workbench", "工程和训练输出仍保留在磁盘上，但未能自动关联最近的"
                       "完整检查点。\n\n%1")
            .arg(trainingRecoveryError));
  }
  mSuppressSnapshots = false;
  checkpointCurrentRecovery();
  snapshotCurrentProject();
  updateWorkspaceUi();
  appendTaskEvent(
      QCoreApplication::translate("Workbench", "已打开工程：%1").arg(QDir::toNativeSeparators(filePath)));
  return true;
}

void MainWindow::closeEvent(QCloseEvent *event) {
  if(mPackageIoBusy){event->ignore();return;}
  setNativeUpdateCloseAccepted(this, false);
  if (mClosePending) {
    if (mProcessSupervisor.isRunning()) {
      event->ignore();
      return;
    }
    mClosePending = false;
    statusBar()->clearMessage();
    if (!confirmDiscardChanges(true)) {
      mExitConfirmed = false;
      event->ignore();
      return;
    }
    saveWindowState();
    QString discardError;
    if (!discardCurrentRecovery(&discardError)) {
      appendTaskEvent(
          QCoreApplication::translate("Workbench", "退出时恢复工作区清理失败，将保留供下次恢复：%1")
              .arg(discardError));
    }
    mProcessSupervisor.shutdown();
    setNativeUpdateCloseAccepted(this, true);
    event->accept();
    return;
  }

  if (!confirmExit()) {
    event->ignore();
    return;
  }

  if (mProcessSupervisor.isPersistentTask()) {
    if (!confirmDiscardChanges(true)) {
      mExitConfirmed = false;
      event->ignore();
      return;
    }
    checkpointCurrentRecovery();
    saveWindowState();
    // The persistent worker uses this recovery workspace after the UI exits.
    // Do not discard its dataset/configuration/control files on observation close.
    mDiscardRecoveryOnDestruction = false;
    mProcessSupervisor.shutdown();
    setNativeUpdateCloseAccepted(this, true);
    event->accept();
    return;
  }

  if (mProcessSupervisor.isRunning()) {
    mClosePending = true;
    statusBar()->showMessage(QCoreApplication::translate("Workbench", "正在停止任务，完成后将关闭软件…"));
    mProcessSupervisor.stop();
    event->ignore();
    return;
  }
  if (!confirmDiscardChanges(true)) {
    mExitConfirmed = false;
    event->ignore();
    return;
  }
  saveWindowState();
  QString discardError;
  if (!discardCurrentRecovery(&discardError)) {
    appendTaskEvent(
        QCoreApplication::translate("Workbench", "退出时恢复工作区清理失败，将保留供下次恢复：%1")
            .arg(discardError));
  }
  mProcessSupervisor.shutdown();
  setNativeUpdateCloseAccepted(this, true);
  event->accept();
}

QSharedPointer<TaskRecord> MainWindow::taskRecordForRow(const int row) const {
  const auto *item = mTaskTable->item(row, 0);
  return item ? mTaskRecords.value(item->data(Qt::UserRole + 35).toULongLong()) : QSharedPointer<TaskRecord>();
}

void MainWindow::beginTaskRecord(const QString &taskName, const QString &workingDirectory) {
  mActiveWorkerState.clear();
  mLastWorkerStatus.reset();
  QString directory = workingDirectory;
  if (mPendingDatasetImport && mPendingDatasetImport->taskName == taskName)
    directory = mPendingDatasetImport->datasetPath;
  else if (mPendingReconstruction && mPendingReconstruction->taskName == taskName)
    directory = mPendingReconstruction->datasetPath;
  else if (mPendingTraining && mPendingTraining->taskName == taskName)
    directory = mPendingTraining->outputDirectory;
  else if (mPendingMesh && mPendingMesh->taskName == taskName)
    directory = mPendingMesh->outputDirectory;
  auto record = QSharedPointer<TaskRecord>::create(taskName, directory);
  const quint64 id = mNextTaskRecordId++;
  mTaskRecords.insert(id, record);
  mActiveTaskRow = mTaskTable->rowCount();
  mTaskTable->insertRow(mActiveTaskRow);
  auto *state = new QTableWidgetItem(QCoreApplication::translate("Workbench", "正在启动"));
  state->setData(Qt::UserRole + 31, QStringLiteral("starting"));
  state->setData(Qt::UserRole + 35, id);
  mTaskTable->setItem(mActiveTaskRow, 0, state);
  mTaskTable->setItem(mActiveTaskRow, 1, new QTableWidgetItem(taskName));
  mTaskTable->setItem(mActiveTaskRow, 2,
      new QTableWidgetItem(record->startedAt().toString(QStringLiteral("HH:mm:ss"))));
  mTaskTable->setItem(mActiveTaskRow, 3, new QTableWidgetItem(QStringLiteral("-")));
  updateTaskRecordActions();
}

void MainWindow::updateTaskRecordActions() {
  const auto rows = selectedListRows(mTaskTable);
  const auto record = rows.size() == 1 ? taskRecordForRow(rows.first().row()) : QSharedPointer<TaskRecord>();
  mTaskDetailsAction->setEnabled(!record.isNull());
  mOpenTaskFolderAction->setEnabled(record && !record->outputDirectory().isEmpty());
  mCopyTaskSummaryAction->setEnabled(std::any_of(rows.cbegin(), rows.cend(), [this](const auto &row) {
    return !taskRecordForRow(row.row()).isNull();
  }));
}

void MainWindow::showSelectedTaskDetails() {
  const auto rows = selectedListRows(mTaskTable);
  if (rows.size() != 1) return;
  auto record = taskRecordForRow(rows.first().row());
  if (!record) return;
  TaskDetailsDialog dialog(record, this);
  dialog.exec();
}

void MainWindow::openSelectedTaskFolder() {
  const auto rows = selectedListRows(mTaskTable);
  if (rows.size() != 1) return;
  const auto record = taskRecordForRow(rows.first().row());
  if (!record || record->outputDirectory().isEmpty()) return;
  const QString directory = record->outputDirectory();
  if (!QFileInfo(directory).isDir()) {
    showError(QCoreApplication::translate("Workbench", "打开任务文件夹"),
              QCoreApplication::translate("Workbench", "任务文件夹不存在：%1").arg(QDir::toNativeSeparators(directory)));
    return;
  }
  if (!QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(directory).absoluteFilePath())))
    showError(QCoreApplication::translate("Workbench", "打开任务文件夹"),
              QCoreApplication::translate("Workbench", "无法打开任务文件夹：%1").arg(QDir::toNativeSeparators(directory)));
}

void MainWindow::copySelectedTaskSummaries() {
  auto rows = selectedListRows(mTaskTable);
  std::reverse(rows.begin(), rows.end());
  QStringList summaries;
  for (const auto &row : rows) {
    if (auto record = taskRecordForRow(row.row())) {
      const auto *result = mTaskTable->item(row.row(), 3);
      summaries.append(record->diagnosticSummary() + QLatin1Char('\n') +
          QCoreApplication::translate("Workbench", "结果") + QStringLiteral(": ") +
          (result ? result->text() : QString()));
    }
  }
  if (summaries.isEmpty()) return;
  QApplication::clipboard()->setText(summaries.join(QStringLiteral("\n\n")));
  statusBar()->showMessage(QCoreApplication::translate("Workbench", "任务摘要已复制"), 3000);
}

void MainWindow::exportCurrentLogs() {
  const QString directory = mWorkspace.hasProject() ? mWorkspace.rootPath() : QString();
  const QString destination = QFileDialog::getSaveFileName(this,
      QCoreApplication::translate("Workbench", "保存日志"), QDir(directory).filePath(QStringLiteral("gsw-session-log.txt")),
      QCoreApplication::translate("Workbench", "文本文件 (*.txt);;所有文件 (*)"));
  if (destination.isEmpty()) return;
  QSaveFile file(destination);
  file.setDirectWriteFallback(false);
  const QByteArray text = mConsole->toPlainText().toUtf8();
  if (!file.open(QIODevice::WriteOnly) || file.write(text) != text.size() || !file.commit()) {
    showError(QCoreApplication::translate("Workbench", "无法导出日志"),
        QCoreApplication::translate("Workbench", "无法写入日志：%1").arg(file.errorString()));
    return;
  }
  statusBar()->showMessage(QCoreApplication::translate("Workbench", "日志已导出：%1")
      .arg(QDir::toNativeSeparators(destination)), 5000);
}

void MainWindow::remapTaskOutputDirectories(const QString &oldRoot, const QString &newRoot) {
  if (oldRoot.isEmpty() || newRoot.isEmpty() || pathsReferToSameLocation(oldRoot, newRoot)) return;
  for (const auto &record : std::as_const(mTaskRecords))
    record->remapManagedOutputDirectory(oldRoot, newRoot);
  updateTaskRecordActions();
}

void MainWindow::connectServices() {
  connect(&mWorkspace, &WorkspaceDocument::changed, this,
          &MainWindow::updateWorkspaceUi);
  connect(&mWorkspace, &WorkspaceDocument::changed, this,
          [this] { refreshCameraPhotoBinding(); });
  connect(&mWorkspace, &WorkspaceDocument::changed, this,
          [this] { (void)checkpointCurrentRecovery(); });
  connect(&mWorkspace, &WorkspaceDocument::changed, this,
          &MainWindow::snapshotCurrentProject);
  connect(&mWorkspace, &WorkspaceDocument::viewportGridSettingsChanged, this,
          [this]() {
            // Project loads also emit this signal before scene presentation has
            // settled. Coalesce it and read the current document, not an old
            // captured settings object. Never reload models for a display edit.
            if (mWorkspaceGridRefreshPending) return;
            mWorkspaceGridRefreshPending = true;
            QTimer::singleShot(0, this, [this]() {
              mWorkspaceGridRefreshPending = false;
              applyWorkspaceGridSettings();
              checkpointCurrentRecovery();
              snapshotCurrentProject();
              const QString name = mWorkspace.hasProject()
                  ? mWorkspace.projectName()
                  : QCoreApplication::translate("Workbench", "未打开工程");
              mProjectStatus->setText(name +
                  (mWorkspace.isModified() ? QStringLiteral(" *") : QString()) +
                  (mWorkspace.hasPendingDataMigration()
                      ? QCoreApplication::translate("Workbench", " · 数据迁移待完成")
                      : QString()) +
                  (mRecoveryBlocked
                      ? QCoreApplication::translate("Workbench", " · 导入恢复待处理")
                      : QString()));
            });
          });
  connect(&mWorkspace, &WorkspaceDocument::modifiedChanged, this,
          [this](const bool modified) { setWindowModified(modified); });
  connect(&mProcessSupervisor, &ProcessSupervisor::runningChanged, this,
          [this](const bool) { updateActionAvailability(); });
  connect(&mProcessSupervisor, &ProcessSupervisor::taskLaunchRequested, this,
          &MainWindow::beginTaskRecord);
  connect(&mProcessSupervisor, &ProcessSupervisor::taskStarted, this,
          [this](const QString &taskName) {
            if (mActiveTaskRow >= 0 && mActiveTaskRow < mTaskTable->rowCount()) {
              auto *state = mTaskTable->item(mActiveTaskRow, 0);
              state->setData(Qt::UserRole + 31, QStringLiteral("running"));
              state->setText(QCoreApplication::translate("Workbench", "运行中"));
              state->setForeground(taskStateColor(QStringLiteral("running")));
              if (auto record = taskRecordForRow(mActiveTaskRow)) record->setState(QStringLiteral("running"));
            }
            if (mPendingMesh && mPendingMesh->taskName == taskName) {
              updateGenerationExperiment(mPendingMesh->projectRoot, mPendingMesh->historyId, QStringLiteral("running"));
              mTaskTable->item(mActiveTaskRow, 1)->setData(Qt::UserRole + 32,
                  taskName.section(QStringLiteral(" | "), 1));
              mViewport->beginProcessingPreview();
              mViewport->setProcessingStage(QStringLiteral("environment"));
              mTaskTabs->setCurrentWidget(mTaskPage);
            }
            if (mPendingTrainingBatch && mPendingTrainingBatch->taskName == taskName) {
              mTaskTable->item(mActiveTaskRow, 1)->setData(Qt::UserRole + 37,
                  QFileInfo(QFileInfo(mPendingTrainingBatch->planPath).absolutePath()).fileName());
              mViewport->stopTrainingGpuPreview();
              mViewport->beginProcessingPreview();
              mViewport->setProcessingStage(QStringLiteral("train"));
              mTaskTabs->setCurrentWidget(mTaskPage);
            }
            if (mPendingTraining.has_value() &&
                mPendingTraining->taskName == taskName) {
              mPendingTraining->launched = true;
              if (comparablePath(mWorkspace.rootPath()) == mPendingTraining->projectRoot &&
                  !pathsReferToSameLocation(mWorkspace.datasetPath(), mPendingTraining->datasetPath)) {
                QString datasetError;
                if (!mWorkspace.setDatasetPath(mPendingTraining->datasetPath, &datasetError))
                  appendTaskEvent(datasetError);
              }
              updateGenerationExperiment(mPendingTraining->projectRoot, mPendingTraining->historyId, QStringLiteral("running"));
              mViewport->stopTrainingGpuPreview();
              mLiveTrainingPreviewPath.clear();
              mLiveTrainingGaussianCount = 0;
              mLiveTrainingPreviewIntegrity = {};
              mLastTrainingPreviewIteration = -1;
              mLastTrainingSparsePreviewIteration = -1;
              mViewport->beginProcessingPreview({mPendingTraining->projectRoot,
                  mPendingTraining->datasetPath, mPendingTraining->outputDirectory,
                  QUuid::createUuid().toString(QUuid::Id128),
                  mPendingTraining->photoCameraDatasetIdentity});
              mTrainingMonitor->beginTraining(
                  taskName, mPendingTraining->backend,
                  mPendingTraining->expectedIterations);
              mTaskTabs->setCurrentWidget(mTrainingMonitor);
            }
            if (mPendingReconstruction.has_value() &&
                mPendingReconstruction->taskName == taskName) {
              mViewport->stopTrainingGpuPreview();
              mLiveReconstructionPreviewPath.clear();
              mLiveReconstructionDatasetPath =
                  comparablePath(mPendingReconstruction->datasetPath);
              mLiveReconstructionPointCount = 0;
              mLastReconstructionPreviewIteration = -1;
              mViewport->beginProcessingPreview();
              mViewport->setProcessingStage(QStringLiteral("colmap"));
            }
            appendTaskEvent(QCoreApplication::translate("Workbench", "开始任务：%1").arg(taskName));
          });
  connect(&mProcessSupervisor, &ProcessSupervisor::outputReady, this,
          &MainWindow::appendLog);
  connect(&mProcessSupervisor,
          &ProcessSupervisor::trainingGpuPreviewReady, this,
          [this](const TrainingGpuPreviewDescriptor &descriptor) {
            if (mPendingTraining && mPendingTraining->launched &&
                mPendingTraining->observation.acceptGpu(descriptor.observationStream))
              mViewport->setTrainingGpuPreviewDescriptor(descriptor);
            else if (mPendingTrainingBatch && !mPendingTraining && descriptor.observationStream.isEmpty())
              mViewport->setTrainingGpuPreviewDescriptor(descriptor);
          });
  connect(&mProcessSupervisor, &ProcessSupervisor::workerStatusReady, this,
          [this](const WorkerStatus &status) {
            mActiveWorkerState = status.state;
            if (mPendingTraining.has_value()) {
              mTrainingMonitor->updateStatus(status);
            }
            if (!mPendingTraining && !status.reconstructionQuality.isEmpty() &&
                (!mLastWorkerStatus || mLastWorkerStatus->reconstructionQuality != status.reconstructionQuality ||
                 mLastWorkerStatus->reconstructionViews != status.reconstructionViews ||
                 mLastWorkerStatus->reconstructionPoints != status.reconstructionPoints)) {
              const QString phase = status.reconstructionQuality == QStringLiteral("repairing")
                  ? QCoreApplication::translate("Workbench", "有限重试中")
                  : status.reconstructionQuality == QStringLiteral("rejected")
                  ? QCoreApplication::translate("Workbench", "质量检查未通过 · 已阻止训练")
                  : status.reconstructionQuality == QStringLiteral("partial")
                  ? QCoreApplication::translate("Workbench", "部分相机注册 · 覆盖不足")
                  : QCoreApplication::translate("Workbench", "最低质量检查通过");
              appendTaskEvent(QCoreApplication::translate("Workbench", "重建检查：相机 %1/%2 · 有效稀疏点 %3 · %4。高斯数量和训练 PSNR 不代表新视角质量。")
                  .arg(QString::number(status.reconstructionViews.value_or(0)),
                       QString::number(status.reconstructionInputs.value_or(0)),
                       QString::number(status.reconstructionPoints.value_or(0)), phase));
            }
            if (mPendingTraining.has_value() || mPendingReconstruction.has_value() || mPendingMesh.has_value() || mPendingTrainingBatch) {
              // Worker terminal status is not a validated/published final model yet.
              if (status.state != QStringLiteral("done") && status.state != QStringLiteral("failed") &&
                  status.state != QStringLiteral("cancelled"))
                mViewport->setProcessingStage(status.stage, status.iteration.value_or(-1),
                    status.totalIterations.value_or(-1), status.progressPercent.value_or(-1));
            }
            if (status.previewIteration.has_value() &&
                !status.previewPath.isEmpty()) {
              const bool colmapPreview =
                  status.previewKind == QStringLiteral("colmap_sparse");
              QString allowedRoot;
              int *lastPreviewIteration = nullptr;
              QString *livePreviewPath = nullptr;
              qint64 *livePreviewCount = nullptr;
              if (mPendingTraining.has_value()) {
                allowedRoot = colmapPreview
                                  ? mPendingTraining->datasetPath
                                  : mPendingTraining->outputDirectory;
                lastPreviewIteration = colmapPreview ? &mLastTrainingSparsePreviewIteration : &mLastTrainingPreviewIteration;
                livePreviewPath = &mLiveTrainingPreviewPath;
                livePreviewCount = &mLiveTrainingGaussianCount;
              } else if (mPendingReconstruction.has_value()) {
                allowedRoot = mPendingReconstruction->datasetPath;
                lastPreviewIteration =
                    &mLastReconstructionPreviewIteration;
                livePreviewPath = &mLiveReconstructionPreviewPath;
                livePreviewCount = &mLiveReconstructionPointCount;
              }

              if (mPendingMesh && status.previewKind == QStringLiteral("mesh") &&
                  status.previewPath != mPendingMesh->previewPath &&
                  pathIsWithinDirectory(status.previewPath, mPendingMesh->outputDirectory)) {
                QString error;
                const auto metadata = WorkspaceDocument::inspectPly(status.previewPath, &error);
                if (metadata.valid && metadata.looksLikeMesh()) {
                  mPendingMesh->previewPath = status.previewPath;
                  mShowGeneratedMesh = true;
                  mViewport->setPreviewScene(status.previewPath, metadata.vertexCount);
                }
              }

              const QFileInfo previewInfo(status.previewPath);
              ObservationFileIntegrity integrity;
              const bool observation = mPendingTraining &&
                  (status.previewKind == QStringLiteral("gaussian_initial") ||
                   status.previewKind == QStringLiteral("gaussian_live"));
              if (lastPreviewIteration != nullptr &&
                  status.previewIteration.value() > *lastPreviewIteration &&
                  previewInfo.isFile() &&
                  previewInfo.suffix().compare(QStringLiteral("ply"),
                                               Qt::CaseInsensitive) == 0 &&
                  pathIsWithinDirectory(previewInfo.absoluteFilePath(),
                                        allowedRoot) &&
                  (!observation || (mPendingTraining->launched && mPendingTraining->observation.acceptFile(
                      status.previewObservation, status.previewPath, *status.previewIteration,
                      status.gaussianCount.value_or(0), integrity)))) {
                *lastPreviewIteration = status.previewIteration.value();
                *livePreviewPath =
                    comparablePath(previewInfo.absoluteFilePath());
                *livePreviewCount = status.gaussianCount.value_or(0);
                // Maintain a CPU/file fallback even when shared GPU rendering is
                // connected. A publisher disconnect must not reveal an empty view.
                if (mPendingTraining) mLiveTrainingPreviewIntegrity = integrity;
                mViewport->setPreviewScene(*livePreviewPath, *livePreviewCount, integrity);
                appendTaskEvent(
                    colmapPreview
                        ? QCoreApplication::translate("Workbench", "COLMAP 稀疏点云已更新：快照 %1 · %2 个点")
                              .arg(*lastPreviewIteration)
                              .arg(*livePreviewCount)
                        : QCoreApplication::translate("Workbench", "训练预览已更新：迭代 %1")
                              .arg(*lastPreviewIteration));
              }
            }
            if (mActiveTaskRow < 0 ||
                mActiveTaskRow >= mTaskTable->rowCount()) {
              return;
            }
            mLastWorkerStatus = status;
            updateTrainingActions();
            QString detail = workerStageLabel(status.stage);
            if (status.previewKind == QStringLiteral("colmap_sparse") &&
                status.gaussianCount.has_value()) {
              detail += QCoreApplication::translate("Workbench", " · 稀疏点 %1")
                            .arg(status.gaussianCount.value());
            }
            if (status.progressPercent.has_value()) {
              detail +=
                  QStringLiteral(" · %1%").arg(status.progressPercent.value());
            }
            mTaskTable->item(mActiveTaskRow, 3)->setText(detail);
          });
  connect(
      &mProcessSupervisor, &ProcessSupervisor::taskFinished, this,
      [this](const QString &taskName, const int exitCode,
             const bool succeeded) {
        const bool finishingTraining =
            mPendingTraining.has_value() &&
            mPendingTraining->taskName == taskName;
        const bool optimizerCompleted = finishingTraining && mLastWorkerStatus &&
            mLastWorkerStatus->trainingDelivery.value(QStringLiteral("training_status"))==QStringLiteral("done");
        const bool processCancelled = !optimizerCompleted &&
            (mActiveWorkerState == QStringLiteral("cancelled") ||
            exitCode == 130 || mProcessSupervisor.wasStopRequested());
        const bool finishingBatch = mPendingTrainingBatch && mPendingTrainingBatch->taskName == taskName;
        QJsonObject batchState;
        if (finishingBatch) {
          QFile state(QDir(QFileInfo(mPendingTrainingBatch->planPath).absolutePath()).filePath(QStringLiteral("state.json")));
          if (state.open(QIODevice::ReadOnly) && state.size() <= 16 * 1024 * 1024)
            batchState = QJsonDocument::fromJson(state.readAll()).object();
        }
        const bool batchRetained = finishingBatch && (exitCode == 75 || exitCode == 76 || exitCode == 130) &&
            batchState.value(QStringLiteral("plan_sha256")).toString() == mPendingTrainingBatch->planSha256 &&
            batchState.value(QStringLiteral("schema")).toString() == QStringLiteral("gsw.training_batch_state/1") &&
            (batchState.value(QStringLiteral("status")).toString() == QStringLiteral("paused") ||
             batchState.value(QStringLiteral("status")).toString() == QStringLiteral("interrupted"));
        const bool batchPaused = batchRetained && !processCancelled;
        const bool paused = batchPaused || (finishingTraining && !processCancelled && exitCode == 75 &&
            mActiveWorkerState == QStringLiteral("paused") &&
            nativeResumeIteration(mPendingTraining->outputDirectory) > 0);
        mPauseRequested = false;
        const bool finishingReconstruction =
            mPendingReconstruction.has_value() &&
            mPendingReconstruction->taskName == taskName;
        const bool finishingMesh = mPendingMesh && mPendingMesh->taskName == taskName;
        // The trainer's completed status is independent of a later exporter
        // or bookkeeping failure. Still validate/publish its result normally.
        bool effectiveSucceeded = succeeded || optimizerCompleted;
        bool recoveryFailed = false;
        bool pausedResultAssociated = false;
        QString completionDetail;

        if (finishingBatch) {
          const auto pending = *mPendingTrainingBatch;
          mPendingTrainingBatch.reset();
          effectiveSucceeded = succeeded &&
              batchState.value(QStringLiteral("plan_sha256")).toString() == pending.planSha256 &&
              batchState.value(QStringLiteral("schema")).toString() == QStringLiteral("gsw.training_batch_state/1") &&
              batchState.value(QStringLiteral("status")).toString() == QStringLiteral("completed");
          if (comparablePath(mWorkspace.rootPath()) == pending.projectRoot) {
            mResumeBatchPlan = batchRetained ? QDir(mWorkspace.rootPath()).relativeFilePath(pending.planPath) : QString();
            QString error;
            if (!mWorkspace.projectFilePath().isEmpty() && !mWorkspace.saveManifest({}, &error)) appendTaskEvent(error);
          }
          completionDetail = effectiveSucceeded
              ? QCoreApplication::translate("Workbench", "批量训练已完成；每个任务的结果与检核记录已分别保存。")
              : batchRetained ? QCoreApplication::translate("Workbench", "批量计划已停止在安全边界；继续时将重新核验数据和可用完整检查点。")
                            : QCoreApplication::translate("Workbench", "批量训练未完成；请查看批量计划中的逐任务记录。");
          if (mActiveTaskRow >= 0 && mActiveTaskRow < mTaskTable->rowCount()) {
            const char *source = effectiveSucceeded ? AppLanguage::source("批量训练已完成；每个任务的结果与检核记录已分别保存。")
                : batchRetained ? AppLanguage::source("批量计划已停止在安全边界；继续时将重新核验数据和可用完整检查点。")
                              : AppLanguage::source("批量训练未完成；请查看批量计划中的逐任务记录。");
            mTaskTable->item(mActiveTaskRow, 3)->setData(Qt::UserRole + 34, QString::fromUtf8(source));
            mTaskTable->item(mActiveTaskRow, 3)->setData(Qt::UserRole + 35, QVariantList{});
          }
          if (mTrainingBatchDialog) mTrainingBatchDialog->refreshHistory();
        }

        if (mPendingDatasetImport.has_value() &&
            mPendingDatasetImport->taskName == taskName) {
          const PendingDatasetImport pending = *mPendingDatasetImport;
          mPendingDatasetImport.reset();
          QString recoveryError;
          bool committed = false;
          if (!recoverDatasetImport(pending, &recoveryError, &committed)) {
            recoveryFailed = true;
            effectiveSucceeded = false;
            mClosePending = false;
            mExitConfirmed = false;
            if (mWorkspace.hasProject() &&
                pathsReferToSameLocation(mWorkspace.rootPath(),
                                         pending.projectRoot)) {
              mRecoveryBlocked = true;
              updateWorkspaceUi();
            }
            statusBar()->clearMessage();
            appendTaskEvent(
                QCoreApplication::translate("Workbench", "导入事务恢复失败：%1").arg(recoveryError));
            showError(
                QCoreApplication::translate("Workbench", "无法恢复导入事务"),
                QCoreApplication::translate("Workbench", "任务已结束，但无法确认数据集事务状态。为避免丢失数据，"
                    "软件不会自动关闭；请修复问题后重新打开工程。\n\n%1")
                    .arg(recoveryError));
          } else {
            effectiveSucceeded = succeeded || committed;
            if (committed && !succeeded) {
              appendTaskEvent(QCoreApplication::translate("Workbench", "导入进程虽已中断，但数据集提交已"
                                             "完成；将保留并关联新数据集。"));
              if (mActiveTaskRow >= 0 &&
                  mActiveTaskRow < mTaskTable->rowCount()) {
                mTaskTable->item(mActiveTaskRow, 3)
                    ->setText(QCoreApplication::translate("Workbench", "提交已确认"));
              }
            } else if (!effectiveSucceeded) {
              appendTaskEvent(QCoreApplication::translate("Workbench", "已清理未完成的导入事务；提交前的数据已恢复。"));
              if (!pending.cameraImportError.isEmpty()) {
                completionDetail = CameraDatasetInfo::importErrorText(pending.cameraImportError);
                appendTaskEvent(completionDetail);
                if (mActiveTaskRow >= 0 && mActiveTaskRow < mTaskTable->rowCount())
                  mTaskTable->item(mActiveTaskRow, 3)->setData(Qt::UserRole + 36, pending.cameraImportError);
              }
            }
          }

          if (effectiveSucceeded &&
              !pathsReferToSameLocation(mWorkspace.rootPath(),
                                        pending.projectRoot)) {
            appendTaskEvent(
                QCoreApplication::translate("Workbench", "数据集已导入到原工程，但当前工程已切换，因此未"
                               "自动关联：%1")
                    .arg(QDir::toNativeSeparators(pending.datasetPath)));
          } else if (effectiveSucceeded) {
            QString error;
            if (WorkspaceDocument::countDatasetImages(pending.datasetPath) <=
                    0 ||
                !mWorkspace.setDatasetPath(pending.datasetPath, &error)) {
              showError(
                  QCoreApplication::translate("Workbench", "导入结果无效"),
                  error.isEmpty()
                      ? QCoreApplication::translate("Workbench", "导入任务完成，但目标数据集中没有可用图像：%1")
                            .arg(QDir::toNativeSeparators(pending.datasetPath))
                      : error);
            } else {
              QString saveError;
              if (!mWorkspace.projectFilePath().isEmpty() &&
                  !mWorkspace.saveManifest({}, &saveError)) {
                appendTaskEvent(
                    QCoreApplication::translate("Workbench", "数据集已导入，但工程自动保存失败：%1")
                        .arg(saveError));
              }
              appendTaskEvent(
                  QCoreApplication::translate("Workbench", "当前数据集已切换到：%1")
                      .arg(QDir::toNativeSeparators(pending.datasetPath)));
            }
          }
        }

        if (finishingReconstruction) {
          mPendingReconstruction.reset();
          if (!mLiveReconstructionPreviewPath.isEmpty()) {
            completionDetail =
                effectiveSucceeded
                    ? QCoreApplication::translate("Workbench", "稀疏点云已生成 · %1 个点")
                          .arg(mLiveReconstructionPointCount)
                    : QCoreApplication::translate("Workbench", "保留最后一个可用稀疏点云快照");
          } else {
            mViewport->setScene(mWorkspace.scenePath(),
                                mWorkspace.sceneMetadata().vertexCount);
            mViewport->setModelTransform(workspaceTranslationForViewport(),
                                         mWorkspace.sceneRotation(),
                                         mWorkspace.sceneScale());
          }
        }

        if (mPendingTraining.has_value() &&
            mPendingTraining->taskName == taskName) {
          const PendingTraining pending = *mPendingTraining;
          QJsonObject trainingOutcome;
          QString archivedResultPath;
          const QString archivedResultId = pending.resultSceneId.isEmpty()
              ? QUuid::createUuid().toString(QUuid::WithoutBraces) : pending.resultSceneId;
          mPendingTraining.reset();
          if (!pending.launched) {
            // QProcess accepts the attempt before reporting an OS launch
            // failure. No optimizer ran: keep the previous resume record and
            // never recover or publish outputs belonging to this attempt.
            effectiveSucceeded = false;
            QString rollbackError;
            if (!restoreActiveTrainingJobAfterLaunchFailure(
                    pending.projectRoot, pending.previousRecovery, &rollbackError)) {
              recoveryFailed = true;
              completionDetail = rollbackError;
              appendTaskEvent(rollbackError);
            }
          } else {
            if (effectiveSucceeded) {
              QString resultError;
              std::optional<ResolvedTrainingPointCloud> result =
                  resolveTrainingPointCloud(pending.outputDirectory,
                                            pending.expectedIterations,
                                            &resultError);
              if (!result.has_value()) {
                effectiveSucceeded = false;
                completionDetail = QCoreApplication::translate("Workbench", "训练输出无效");
                showError(QCoreApplication::translate("Workbench", "训练结果无效"),
                          QCoreApplication::translate("Workbench", "训练进程已正常退出，但最终模型未通过校验。\n\n%1")
                              .arg(resultError));
              } else {
                QString durableError;
                const std::optional<ResolvedTrainingPointCloud> durable =
                    publishDurableTrainingPointCloud(
                        *result, pending.projectRoot, pending.outputDirectory,
                        archivedResultId, &durableError);
                if (durable.has_value()) {
                  result = durable;
                  appendTaskEvent(
                      QCoreApplication::translate("Workbench", "训练检查点已通过校验并原子发布：%1")
                          .arg(QDir::toNativeSeparators(result->path)));
                } else {
                  appendTaskEvent(
                      QCoreApplication::translate("Workbench", "训练结果有效，但保护副本发布失败；"
                                     "仍保留原始输出：%1")
                          .arg(durableError));
                  if (hasRecordedTrainingCoordinates(*result, pending.outputDirectory)) {
                    // A camera-aware result cannot escape its scale admission
                    // failure through the legacy original-file fallback.
                    result.reset();
                    effectiveSucceeded = false;
                    completionDetail = QCoreApplication::translate("Workbench", "训练输出无效");
                  }
                }
              }
              if (result.has_value() &&
                  !pathsReferToSameLocation(mWorkspace.rootPath(),
                                                   pending.projectRoot)) {
                completionDetail = QCoreApplication::translate("Workbench", "模型已生成（当前工程已切换）");
                appendTaskEvent(
                    QCoreApplication::translate("Workbench", "训练模型已生成，但当前工程已切换，未自动关联：%1")
                        .arg(QDir::toNativeSeparators(result->path)));
                archivedResultPath = result->path;
              } else if (result.has_value()) {
                archivedResultPath = result->path;
                QString sceneError;
                const QString resultId = archivedResultId;
                if (!mWorkspace.publishGeneratedScene(result->path, resultId, &sceneError)) {
                  effectiveSucceeded = false;
                  completionDetail = QCoreApplication::translate("Workbench", "模型关联失败");
                  showError(QCoreApplication::translate("Workbench", "无法载入训练结果"), sceneError);
                } else {
                  completionDetail = QCoreApplication::translate("Workbench", "迭代 %1 · %2 个高斯")
                                         .arg(result->iteration)
                                         .arg(result->metadata.vertexCount);
                  QString saveError;
                  if (!mWorkspace.projectFilePath().isEmpty() &&
                      !mWorkspace.saveManifest({}, &saveError)) {
                    QMessageBox::warning(
                        this, QCoreApplication::translate("Workbench", "训练结果已载入，但工程未保存"),
                        QCoreApplication::translate("Workbench", "模型已载入视口，但工程文件自动保存失败。\n\n%1")
                            .arg(saveError));
                    appendTaskEvent(
                        QCoreApplication::translate("Workbench", "训练结果已载入，但工程自动保存失败：%1")
                            .arg(saveError));
                  }
                  appendTaskEvent(
                      QCoreApplication::translate("Workbench", "训练结果已校验并载入：迭代 %1，%2 个高斯，%3")
                          .arg(result->iteration)
                          .arg(result->metadata.vertexCount)
                          .arg(QDir::toNativeSeparators(result->path)));
                  statusBar()->showMessage(
                      QCoreApplication::translate("Workbench", "%1 训练完成，模型已载入")
                          .arg(pending.backend.toUpper()),
                      8000);
                }
              }
            } else {
              std::optional<ResolvedTrainingPointCloud> partial =
                  resolveTrainingPointCloud(pending.outputDirectory,
                                            std::nullopt);
              if (partial.has_value()) {
                QString durableError;
                const std::optional<ResolvedTrainingPointCloud> durable =
                    publishDurableTrainingPointCloud(
                        *partial, pending.projectRoot, pending.outputDirectory,
                        archivedResultId, &durableError);
                if (durable.has_value()) {
                  partial = durable;
                } else {
                  appendTaskEvent(
                      QCoreApplication::translate("Workbench", "最近检查点有效，但保护副本发布失败：%1")
                          .arg(durableError));
                  if (hasRecordedTrainingCoordinates(*partial, pending.outputDirectory)) partial.reset();
                }
                if (partial.has_value()) {
                archivedResultPath = partial->path;
                completionDetail =
                    QCoreApplication::translate("Workbench", "保留迭代 %1").arg(partial->iteration);
                appendTaskEvent(
                    QCoreApplication::translate("Workbench", "训练未完成，已保留最近可用检查点：迭代 %1，%2")
                        .arg(partial->iteration)
                        .arg(QDir::toNativeSeparators(partial->path)));
                if ((paused || mClosePending || mWorkspace.hasPendingDataMigration()) &&
                    pathsReferToSameLocation(mWorkspace.rootPath(),
                                             pending.projectRoot)) {
                  QString sceneError;
                  const QString resultId = archivedResultId;
                  if (mWorkspace.publishGeneratedScene(partial->path, resultId, &sceneError)) {
                    if (paused) {
                      pausedResultAssociated = true;
                      QString saveError;
                      if (mWorkspace.projectFilePath().isEmpty() || mWorkspace.saveManifest({}, &saveError)) {
                        auto active = loadActiveTrainingJob(pending.projectRoot);
                        active.previewRecovered = true;
                        active.resultSceneId = resultId;
                        if (!saveActiveTrainingJob(pending.projectRoot, active, &saveError)) appendTaskEvent(saveError);
                      } else appendTaskEvent(saveError);
                    }
                    completionDetail = paused
                        ? QCoreApplication::translate("Workbench", "训练已暂停 · 检查点已保存，可继续训练")
                        : QCoreApplication::translate("Workbench", "保留迭代 %1 · 等待保存").arg(partial->iteration);
                    if (!paused) appendTaskEvent(
                        QCoreApplication::translate("Workbench", "退出前已将最近训练检查点关联到当前工程；"
                                       "请在保存确认中选择是否保留。"));
                  } else {
                    appendTaskEvent(
                        QCoreApplication::translate("Workbench", "无法将保留的训练检查点关联到工程：%1")
                            .arg(sceneError));
                  }
                }
                }
              }
            }
            QString recoveryRecordError;
            if ((effectiveSucceeded || optimizerCompleted || nativeResumeIteration(pending.outputDirectory) < 0) &&
                !clearActiveTrainingJob(pending.projectRoot,
                                        &recoveryRecordError)) {
              appendTaskEvent(
                  QCoreApplication::translate("Workbench", "训练已结束，但恢复标记清理失败：%1")
                      .arg(recoveryRecordError));
            }
          }
          if (optimizerCompleted) {
            trainingOutcome=mLastWorkerStatus->trainingDelivery;
            trainingOutcome.insert(QStringLiteral("association_status"),effectiveSucceeded?QStringLiteral("ready"):QStringLiteral("failed"));
            if(!effectiveSucceeded) {
              trainingOutcome.insert(QStringLiteral("association_detail"),completionDetail);
              // Coordinate publication/association is not an optimizer failure.
              // Retain its independent error and never attach invalid metadata.
              completionDetail=QCoreApplication::translate("Workbench", "训练已完成；坐标交付未就绪，可单独重试。内部模型与完整检查点保持不变。");
              effectiveSucceeded=true;
            }
          }
          if (effectiveSucceeded && optimizerCompleted &&
              mLastWorkerStatus->trainingDelivery.value(QStringLiteral("export_status"))!=QStringLiteral("ready")) {
            completionDetail = QCoreApplication::translate("Workbench", "训练已完成；坐标交付未就绪，可单独重试。内部模型与完整检查点保持不变。");
            appendTaskEvent(completionDetail);
          }
          updateGenerationExperiment(pending.projectRoot, pending.historyId,
              effectiveSucceeded ? QStringLiteral("completed")
              : paused ? QStringLiteral("paused")
              : processCancelled ? QStringLiteral("cancelled") : QStringLiteral("failed"),
              archivedResultPath, archivedResultId,trainingOutcome);
        }

        if (finishingMesh) {
          const auto pending = *mPendingMesh;
          mPendingMesh.reset();
          mShowGeneratedMesh = false;
          QFile resultFile(QDir(pending.outputDirectory).filePath(QStringLiteral("result.json")));
          QJsonObject result;
          if (resultFile.open(QIODevice::ReadOnly)) result = QJsonDocument::fromJson(resultFile.readAll()).object();
          const auto stages = result.value(QStringLiteral("completedStages")).toArray();
          const bool depthProduct = result.value(QStringLiteral("kind")) == QStringLiteral("depth_point_cloud");
          QString path = result.value(depthProduct ? QStringLiteral("geometryPath") : QStringLiteral("meshPath")).toString();
          QString error;
          auto metadata = WorkspaceDocument::inspectPly(path, &error);
          bool textured = false;
          const auto material = result.value(QStringLiteral("materialPreview")).toObject();
          const QString materialPath = material.value(QStringLiteral("ply")).toString();
          const QString atlasPath = material.value(QStringLiteral("atlas")).toString();
          if (stages.contains(QStringLiteral("texture_preview")) &&
              pathIsWithinDirectory(materialPath, pending.outputDirectory) &&
              pathIsWithinDirectory(atlasPath, pending.outputDirectory)) {
            const auto materialMetadata = WorkspaceDocument::inspectPly(materialPath, &error);
            QImageReader atlas(atlasPath);
            const QSize size = atlas.size();
            if (materialMetadata.valid && materialMetadata.looksLikeMesh() &&
                atlas.canRead() && size.isValid() && size.width() <= 8192 && size.height() <= 8192) {
              path = materialPath;
              metadata = materialMetadata;
              textured = true;
            }
          }
          const auto depthInfo = depthProduct ? GeometryProductInfo::inspect(
              result.value(QStringLiteral("manifestPath")).toString(), path, pending.outputDirectory) : GeometryProductInfo{};
          const QString geometryFrame = depthInfo.manifest.value(QStringLiteral("geometry")).toObject().value(QStringLiteral("frame")).toString();
          const bool separateFrame = depthProduct && geometryFrame != QStringLiteral("training");
          QString depthResultSceneId;
          const bool valid = pathIsWithinDirectory(path, pending.outputDirectory) && metadata.valid &&
              (depthProduct ? depthInfo.valid && metadata.vertexCount == depthInfo.pointCount &&
                  !metadata.looksLikeGaussianSplat() && !metadata.looksLikeMesh() &&
                  stages.contains(QStringLiteral("depth")) && stages.contains(QStringLiteral("pointcloud")) &&
                  parsePlyCoordinateMetadata({}, path, true).validationError.isEmpty()
                : metadata.looksLikeMesh() && stages.contains(QStringLiteral("mesh")));
          const bool materialExpected = stages.contains(QStringLiteral("texture_preview"));
          effectiveSucceeded = succeeded && result.value(QStringLiteral("state")).toString() == QStringLiteral("done") &&
              valid && (!materialExpected || textured);
          if (valid && pathsReferToSameLocation(mWorkspace.rootPath(), pending.projectRoot)) {
            const bool activate = !depthProduct || !mViewport->hasUnsavedSceneEdits();
            mShowGeneratedMesh = !depthProduct;
            const bool registered = !depthProduct || mWorkspace.addWorkflowArtifact(QStringLiteral("geometry_product"),
                QFileInfo(result.value(QStringLiteral("manifestPath")).toString()).absolutePath(), &error);
            if (registered && (separateFrame || mWorkspace.addScenePath(path, &error, activate))) {
              if (depthProduct && !separateFrame) for (const auto &object : mWorkspace.sceneObjects())
                if (pathsReferToSameLocation(object.path, path)) depthResultSceneId = object.id;
              if (depthProduct && !separateFrame && activate) mViewport->setRenderMode(NativeViewport::RenderMode::Points);
              else if (!depthProduct && mViewport->scenePath() == path && mViewport->meshRenderingAvailable()) {
                mShowGeneratedMesh = false;
                mViewport->setRenderMode(NativeViewport::RenderMode::Mesh);
              }
              const char *detailSource = depthProduct
                  ? (separateFrame ? AppLanguage::source("深度几何已保存（%1）；未与训练坐标模型叠加")
                     : activate ? AppLanguage::source("深度点云已载入 · %1 个点（外观代理）")
                              : AppLanguage::source("深度几何已保留；未替换当前裁剪编辑"))
                  : !effectiveSucceeded
                  ? AppLanguage::source("保留已完成网格；后续阶段未完成")
                  : textured ? AppLanguage::source("贴图网格已载入 · %1 个面")
                             : AppLanguage::source("网格已载入 · %1 个面");
              completionDetail = QCoreApplication::translate("Workbench", detailSource);
              const qint64 count = depthProduct ? metadata.vertexCount : metadata.faceCount;
              QVariantList detailArguments;
              if (separateFrame) { completionDetail = completionDetail.arg(geometryFrame); detailArguments = {geometryFrame}; }
              else if (effectiveSucceeded && (!depthProduct || activate)) { completionDetail = completionDetail.arg(count); detailArguments = {count}; }
              if (mActiveTaskRow >= 0) {
                auto *detail = mTaskTable->item(mActiveTaskRow, 3);
                detail->setData(Qt::UserRole + 34, QString::fromUtf8(detailSource));
                detail->setData(Qt::UserRole + 35, detailArguments);
              }
              if (!mWorkspace.projectFilePath().isEmpty() && !mWorkspace.saveManifest({}, &error)) appendTaskEvent(error);
            } else {
              effectiveSucceeded = false;
              completionDetail = error;
            }
          } else {
            mViewport->setSceneObjects(mWorkspace.sceneObjects(), mWorkspace.activeSceneId());
            completionDetail = QCoreApplication::translate("Workbench", "生成结果目录：%1")
                .arg(QDir::toNativeSeparators(pending.outputDirectory));
          }
          const QString rawError = result.value(QStringLiteral("error")).toString();
          if (!rawError.isEmpty()) appendLog(rawError + QLatin1Char('\n'));
          appendTaskEvent(QCoreApplication::translate("Workbench", "生成结果目录：%1")
              .arg(QDir::toNativeSeparators(pending.outputDirectory)));
          updateGenerationExperiment(pending.projectRoot, pending.historyId,
              effectiveSucceeded ? QStringLiteral("completed")
              : processCancelled ? QStringLiteral("cancelled") : QStringLiteral("failed"),
              valid ? path : QString(),
              valid && comparablePath(mWorkspace.rootPath()) == pending.projectRoot
                  ? (depthProduct ? depthResultSceneId : mWorkspace.activeSceneId()) : QString());
        }
        const bool cancelled =
            processCancelled && !effectiveSucceeded && !recoveryFailed;
        if (finishingTraining) {
          mViewport->stopTrainingGpuPreview();
          mTrainingMonitor->finishTraining(effectiveSucceeded, cancelled, paused);
        }
        if (finishingTraining || finishingReconstruction || finishingMesh || finishingBatch) {
          // End the processing guard before associating the validated source.
          // setSceneObjects deliberately ignores collection mutations while
          // processing; doing this in the opposite order leaves a read-only
          // observation on screen with all model tools unavailable.
          if (finishingBatch) mViewport->setProcessingPreviewVisible(false);
          mViewport->finishProcessingPreview(effectiveSucceeded, cancelled, paused);
          if ((finishingTraining && (effectiveSucceeded || pausedResultAssociated)) || finishingBatch)
            mViewport->setSceneObjects(mWorkspace.sceneObjects(), mWorkspace.activeSceneId());
          if (finishingMesh) {
            mViewport->setSceneObjects(mWorkspace.sceneObjects(), mWorkspace.activeSceneId());
            if (mViewport->meshRenderingAvailable()) {
              mShowGeneratedMesh = false;
              mViewport->setRenderMode(NativeViewport::RenderMode::Mesh);
            }
          }
        }
        if (mActiveTaskRow >= 0 && mActiveTaskRow < mTaskTable->rowCount()) {
          auto *state = mTaskTable->item(mActiveTaskRow, 0);
          state->setData(Qt::UserRole + 31, effectiveSucceeded ? QStringLiteral("done")
              : paused ? QStringLiteral("paused")
              : cancelled ? QStringLiteral("cancelled") : QStringLiteral("failed"));
          state->setText(effectiveSucceeded ? QCoreApplication::translate("Workbench", "完成")
                         : paused ? QCoreApplication::translate("Workbench", "已暂停")
                         : cancelled        ? QCoreApplication::translate("Workbench", "已取消")
                                            : QCoreApplication::translate("Workbench", "失败"));
          state->setForeground(taskStateColor(state->data(Qt::UserRole + 31).toString()));
          if (auto record = taskRecordForRow(mActiveTaskRow))
            record->finish(state->data(Qt::UserRole + 31).toString());
          if (!effectiveSucceeded) {
            const QString pathError = mTaskTable->item(mActiveTaskRow, 3)->data(Qt::UserRole + 36).toString();
            if (pathError.contains(QRegularExpression(QStringLiteral(
                    "\\b(?:camera_solve|colmap)_path_budget_exceeded\\b"))))
              completionDetail = CameraDatasetInfo::importErrorText(pathError);
            mTaskTable->item(mActiveTaskRow, 3)
                ->setText(!completionDetail.isEmpty() ? completionDetail
                          : recoveryFailed ? QCoreApplication::translate("Workbench", "事务恢复失败")
                          : cancelled
                              ? QCoreApplication::translate("Workbench", "用户取消")
                              : QCoreApplication::translate("Workbench", "退出码 %1").arg(exitCode));
          } else if (!completionDetail.isEmpty()) {
            mTaskTable->item(mActiveTaskRow, 3)->setText(completionDetail);
          }
        }

        const QString outcome = effectiveSucceeded ? QCoreApplication::translate("Workbench", "完成")
                                : paused ? QCoreApplication::translate("Workbench", "已暂停")
                                : cancelled        ? QCoreApplication::translate("Workbench", "取消")
                                                   : QCoreApplication::translate("Workbench", "失败");
        appendTaskEvent(QCoreApplication::translate("Workbench", "任务%1：%2").arg(outcome, taskName));
        if (!recoveryFailed && mWorkspace.hasPendingDataMigration()) {
          QString migrationError;
          statusBar()->showMessage(
              QCoreApplication::translate("Workbench", "任务已结束，正在完成工程数据迁移…"));
          QApplication::setOverrideCursor(Qt::WaitCursor);
          const bool migrated = finalizePendingProjectSave(&migrationError);
          QApplication::restoreOverrideCursor();
          statusBar()->clearMessage();
          if (!migrated) {
            mClosePending = false;
            mExitConfirmed = false;
            completionDetail = QCoreApplication::translate("Workbench", "工程迁移待恢复");
            if (mActiveTaskRow >= 0 &&
                mActiveTaskRow < mTaskTable->rowCount()) {
              mTaskTable->item(mActiveTaskRow, 3)->setText(completionDetail);
            }
            appendTaskEvent(QCoreApplication::translate("Workbench", "任务已结束，但工程数据迁移失败：%1")
                                .arg(migrationError));
            showError(QCoreApplication::translate("Workbench", "无法完成工程数据迁移"),
                      QCoreApplication::translate("Workbench", "任务结果仍保留在原工作区，工程清单也已保存。"
                          "软件不会自动关闭；请修复目标位置后再次保存。\n\n%1")
                          .arg(migrationError));
          } else {
            snapshotCurrentProject();
            startExternalBackup(false);
          }
        }
        mActiveTaskRow = -1;
        updateTaskRecordActions();
        mActiveWorkerState.clear();
        updateTrainingActions();
        rebuildProjectTree();
        updateInspector();
        if (mClosePending) {
          QTimer::singleShot(0, this, &QWidget::close);
        }
      });
  connect(
      mViewport, &NativeViewport::frameMetricsChanged, this,
      [this] {
        mRendererShowGpuNotice = mViewport->trainingGpuPreviewActive();
      });
  connect(mViewport, &NativeViewport::viewportPresentationChanged,
          this, &MainWindow::refreshRendererStatus);
  connect(mViewport, &NativeViewport::viewportDetailsRequested,
          this, &MainWindow::showViewportDetails);
  connect(
      mViewport, &NativeViewport::trainingGpuPreviewStateChanged, this,
      [this](const bool active, const QString &mode, const QString &detail) {
        const bool stateChanged =
            mRendererStatus->property("gpuPreviewActive").toBool() != active ||
            mRendererStatus->property("gpuPreviewMode").toString() != mode;
        mRendererStatus->setProperty("gpuPreviewActive", active);
        mRendererStatus->setProperty("gpuPreviewMode", mode);
        mRendererStatus->setProperty("gpuPreviewDetail", detail);
        mRendererShowGpuNotice = active || !mode.isEmpty();
        refreshRendererStatus();
        if (stateChanged) {
          appendTaskEvent(QCoreApplication::translate("Workbench", "训练预览：%1%2")
                              .arg(mode, detail.isEmpty()
                                             ? QString()
                                             : QStringLiteral(" · %1").arg(detail)));
        }
      });
  connect(mViewport, &NativeViewport::sceneLoadStarted, this,
          [this](const QString &scenePath) {
            mRendererStatusPhase = RendererStatusPhase::Loading;
            mRendererShowGpuNotice = false;
            refreshRendererStatus();
            appendTaskEvent(QCoreApplication::translate("Workbench", "读取场景：%1")
                                .arg(QDir::toNativeSeparators(scenePath)));
          });
  connect(mViewport, &NativeViewport::sceneLoaded, this,
          [this](const qint64 sourceVertexCount,
                 const qsizetype previewVertexCount,
                 const qint64 sourceFaceCount,
                 const qsizetype previewTriangleCount) {
            const qsizetype previewPrimitiveCount =
                sourceFaceCount > 0 ? previewTriangleCount
                                    : previewVertexCount;
            mRendererStatusPhase = RendererStatusPhase::Normal;
            mRendererShowGpuNotice = false;
            mRendererPreviewPrimitiveCount = previewPrimitiveCount;
            refreshRendererStatus();
            if (sourceFaceCount > 0) {
              appendTaskEvent(
                  QCoreApplication::translate("Workbench", "PLY 网格已载入 GPU：%1 个顶点，%2 个面，显示 %3 个三角形。")
                      .arg(sourceVertexCount)
                      .arg(sourceFaceCount)
                      .arg(previewTriangleCount));
            } else {
              appendTaskEvent(
                  QCoreApplication::translate("Workbench", "场景已载入 GPU 预览：源数据 %1 个点，显示 %2 个点。")
                      .arg(sourceVertexCount)
                      .arg(previewVertexCount));
            }
          });
  connect(mViewport, &NativeViewport::activeSceneObjectChanged, this,
          [this](const QString &id) {
            QScopedValueRollback<bool> preserve(mPreserveProjectTree, true);
            mWorkspace.activateSceneObject(id);
            mRendererStatusPhase = RendererStatusPhase::Normal;
            mRendererPreviewPrimitiveCount = -1;
            refreshRendererStatus();
          });
  connect(mViewport, &NativeViewport::sceneSelectionChanged, this,
          [this]() { syncProjectTreeSelection(); updateEditActions(); updateInspector(); });
  connect(mViewport, &NativeViewport::sceneTransformsCommitted, this,
          [this](const QList<SceneObject> &objects) {
            QString error;
            if (!mWorkspace.setSceneObjectTransforms(objects, &error)) {
              appendTaskEvent(QCoreApplication::translate("Workbench", "整组变换未能写入工程：%1").arg(error));
            }
          });
  connect(mViewport, &NativeViewport::sceneCoordinatesChanged, this,
          [this]() {
            // A saved display unit can become interpretable only after async
            // metadata loading. Reapply preferences without a scene reload or
            // writing inferred units back to the document.
            applyWorkspaceGridSettings();
            if (!mWorkspace.scenePath().isEmpty() &&
                pathsReferToSameLocation(mViewport->scenePath(),
                                          mWorkspace.scenePath())) {
              mViewport->setModelTransform(workspaceTranslationForViewport(),
                                           mWorkspace.sceneRotation(),
                                           mWorkspace.sceneScale());
            }
            updateInspector();
            updateActionAvailability();
          });
  connect(mViewport, &NativeViewport::sceneCoordinateRelationshipChanged,
          this, &MainWindow::updateInspector);
  connect(mViewport, &NativeViewport::referencePlaneModeChanged, this,
          [this](const NativeViewport::ReferencePlaneMode mode) {
            if (mModelBasePlaneAction != nullptr) {
              mModelBasePlaneAction->setChecked(
                  mode == NativeViewport::ReferencePlaneMode::ModelBase);
              mWorldZeroPlaneAction->setChecked(
                  mode == NativeViewport::ReferencePlaneMode::WorldZero);
            }
            updateInspector();
          });
  connect(mViewport, &NativeViewport::sceneLoadFailed, this,
          [this](const QString &, const QString &message) {
            mRendererStatusPhase = RendererStatusPhase::Failed;
            mRendererShowGpuNotice = false;
            refreshRendererStatus();
            appendTaskEvent(QCoreApplication::translate("Workbench", "场景读取失败：%1").arg(message));
          });
  connect(
      mViewport, &NativeViewport::cameraTrajectoryChanged, mCameraPhotoCallbacks,
      [this](const qsizetype cameraCount, const qsizetype invalidCameraCount,
             const bool displayDecimated, const QString &sourcePath,
             const QString &error) {
        mCameraCount = cameraCount;
        mInvalidCameraCount = invalidCameraCount;
        mCameraDisplayDecimated = displayDecimated;
        mCameraSourcePath = sourcePath;
        mCameraTrajectoryError = error;
        mShowCamerasAction->setEnabled(cameraCount > 0);
        mShowCameraPhotosAction->setEnabled(cameraCount > 0);
        mShowCameraLabelsAction->setEnabled(cameraCount > 0);
        mShowCalibratedPhotoAction->setEnabled(cameraCount > 0 || mShowCalibratedPhotoAction->isChecked());
        mShowCameraFrustumsAction->setEnabled(cameraCount > 0);
        mShowCameraOrderAction->setEnabled(cameraCount > 0);
        refreshCameraPhotoBinding(true);
        updateInspector();
        rebuildProjectTree();

        const QString eventKey = QStringLiteral("%1\n%2\n%3\n%4\n%5")
                                     .arg(QDir::cleanPath(sourcePath))
                                     .arg(cameraCount)
                                     .arg(invalidCameraCount)
                                     .arg(displayDecimated)
                                     .arg(error);
        if (eventKey == mLastCameraTrajectoryEventKey) {
          return;
        }
        mLastCameraTrajectoryEventKey = eventKey;

        if (!error.isEmpty()) {
          const QString location = sourcePath.isEmpty()
                                       ? QStringLiteral("cameras.json")
                                       : QDir::toNativeSeparators(sourcePath);
          const QString message =
              QCoreApplication::translate("Workbench", "相机轨迹未载入：%1。请检查 %2 是否为有效的标准 3DGS "
                  "cameras.json，修复后重新载入场景。")
                  .arg(error, location);
          appendTaskEvent(message);
          statusBar()->showMessage(message, 10000);
        } else if (cameraCount > 0) {
          QString message =
              QCoreApplication::translate("Workbench", "已载入相机轨迹：%1 个位姿").arg(cameraCount);
          if (invalidCameraCount > 0) {
            message +=
                QCoreApplication::translate("Workbench", "，跳过 %1 个无效条目").arg(invalidCameraCount);
          }
          if (displayDecimated) {
            message += QCoreApplication::translate("Workbench", "，视口已自动抽稀");
          }
          message += QStringLiteral("（%1）。")
                         .arg(QDir::toNativeSeparators(sourcePath));
          appendTaskEvent(message);
          if (invalidCameraCount > 0) {
            statusBar()->showMessage(message, 8000);
          }
        }
      });
  connect(mViewport, &NativeViewport::editStateChanged, this,
          [this](const qsizetype selectedCount, const qsizetype deletedCount,
                 const bool, const bool, const bool sceneReady,
                 const bool) {
            mSelectedPointCount = selectedCount;
            mDeletedPointCount = deletedCount;
            mSceneReady = sceneReady;
            updateEditActions();
          });
  connect(mViewport, &NativeViewport::interactionModeChanged, this,
          [this](const NativeViewport::InteractionMode mode) {
            if (mInspectAction == nullptr) {
              return;
            }
            mInspectAction->setChecked(
                mode == NativeViewport::InteractionMode::Inspect);
            mMoveModelAction->setChecked(
                mode == NativeViewport::InteractionMode::Move);
            mRotateModelAction->setChecked(
                mode == NativeViewport::InteractionMode::Rotate);
            mScaleModelAction->setChecked(
                mode == NativeViewport::InteractionMode::Scale);
            mRectangleAction->setChecked(
                mode == NativeViewport::InteractionMode::Rectangle);
            mLassoAction->setChecked(
                mode == NativeViewport::InteractionMode::Lasso);
            mBrushAction->setChecked(
                mode == NativeViewport::InteractionMode::Brush);
            updateEditActions();
          });
  connect(
      mViewport, &NativeViewport::modelInteractionStateChanged, this,
      [this](const bool available, const bool selected, const bool,
              const bool, const QVector3D &, const QQuaternion &,
              const QVector3D &) {
        mModelReady = available;
        mModelSelected = selected;
        updateEditActions();
        updateInspector();
      });
  connect(mViewport, &NativeViewport::modelTransformCommitted, this,
          [this](const QVector3D &translation,
                 const QQuaternion &rotation, const QVector3D &scale) {
            if (mWorkspace.scenePath().isEmpty() ||
                !pathsReferToSameLocation(mViewport->scenePath(),
                                          mWorkspace.scenePath())) {
              return;
            }
            QString error;
            if (!mWorkspace.setSceneTransform(
                    viewportTranslationForWorkspace(translation), rotation,
                    scale, &error)) {
              appendTaskEvent(
                  QCoreApplication::translate("Workbench", "模型变换未能写入工程：%1").arg(error));
            }
          });
  connect(mViewport, &NativeViewport::selectionBusyChanged, this,
          [this](const bool busy) {
            mSelectionBusy = busy;
            updateEditActions();
          });
  connect(mViewport, &NativeViewport::gaussianRenderingAvailabilityChanged,
          this, [this](const bool available) {
            mGaussianRenderAction->setEnabled(available);
            if (!available && mGaussianRenderAction->isChecked()) {
              mPointRenderAction->setChecked(true);
            }
          });
  connect(mViewport, &NativeViewport::meshRenderingAvailabilityChanged, this,
          [this](const bool available) {
            mMeshRenderAction->setEnabled(available);
            if (available && mShowGeneratedMesh) {
              mShowGeneratedMesh = false;
              mViewport->setRenderMode(NativeViewport::RenderMode::Mesh);
            }
            if (!available && mMeshRenderAction->isChecked()) {
              mPointRenderAction->setChecked(true);
            }
          });
  connect(mViewport, &NativeViewport::renderModeChanged, this,
          [this](const NativeViewport::RenderMode mode) {
            mRenderMode = mode;
            mGaussianRenderAction->setChecked(
                mode == NativeViewport::RenderMode::Gaussians);
            mMeshRenderAction->setChecked(
                mode == NativeViewport::RenderMode::Mesh);
            mPointRenderAction->setChecked(mode ==
                                           NativeViewport::RenderMode::Points);
            refreshRendererStatus();
          });
}

bool MainWindow::confirmDiscardChanges(const bool exiting) {
  if (mWorkspace.isModified() || isWindowModified()) {
    const QMessageBox::StandardButton answer = QMessageBox::warning(
        this,
        exiting ? QCoreApplication::translate("Workbench", "退出前保存进度")
                : QCoreApplication::translate("Workbench", "工程尚未保存"),
        exiting ? QCoreApplication::translate("Workbench", "当前工程包含未保存的修改或最近保留的"
                                 "任务进度。是否在退出前保存？")
                : QCoreApplication::translate("Workbench", "当前工程包含未保存的修改。"),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
        QMessageBox::Save);
    if (answer == QMessageBox::Save && !saveProject(false)) {
      return false;
    }
    if (answer == QMessageBox::Cancel) {
      return false;
    }
  }
  return confirmDiscardSceneEdits(exiting);
}

bool MainWindow::confirmExit() {
  if (mExitConfirmed) {
    return true;
  }

  QMessageBox prompt(
      QMessageBox::Question, QCoreApplication::translate("Workbench", "确认退出"),
      QCoreApplication::translate("Workbench", "确定要退出 Gaussian Splatting Workbench Native 吗？"),
      QMessageBox::NoButton, this);
  prompt.setObjectName(QStringLiteral("exitConfirmationDialog"));
  prompt.setInformativeText(mProcessSupervisor.isPersistentTask()
      ? QCoreApplication::translate("Workbench", "退出前如有未保存进度，软件将继续询问是否保存。\n持久训练将继续在后台运行；关闭观察不会停止训练。其他由当前窗口管理的 COLMAP、导入及辅助任务仍会停止。")
      : QCoreApplication::translate("Workbench", "退出前如有未保存进度，软件将继续询问是否保存。\n"
                     "退出后会停止当前软件启动的训练、COLMAP、"
                     "导入及其他后台进程。"));
  auto *exitButton =
      prompt.addButton(QCoreApplication::translate("Workbench", "退出"), QMessageBox::AcceptRole);
  auto *cancelButton =
      prompt.addButton(QCoreApplication::translate("Workbench", "取消"), QMessageBox::RejectRole);
  prompt.setDefaultButton(cancelButton);
  prompt.setEscapeButton(cancelButton);
  prompt.exec();
  if (prompt.clickedButton() != exitButton) {
    return false;
  }
  mExitConfirmed = true;
  return true;
}

bool MainWindow::confirmDiscardSceneEdits(const bool exiting) {
  bool discard = false;
  if (!resolveSceneEdits(exiting, discard)) return false;
  if (!discard) return true;
  mViewport->discardSceneEdits();
  return !mViewport->hasUnsavedSceneEdits();
}

bool MainWindow::resolveSceneEdits(const bool exiting, bool &discard) {
  discard = false;
  if (!mViewport->hasUnsavedSceneEdits()) {
    return true;
  }
  if (mViewport->hasInactiveSceneEdits()) {
    // A history jump can restore points on another layer. Exporting just
    // the current layer would silently leave the other edits behind.
    const auto answer = QMessageBox::warning(
        this, QCoreApplication::translate("Workbench", "裁剪尚未保存"),
        QCoreApplication::translate("Workbench", "其他模型有未保存的删点修改。保存工程以保留所有图层的修改，或放弃所有图层未保存的删点修改。"),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
    if (answer == QMessageBox::Save) return saveProject(false) && !mViewport->hasUnsavedSceneEdits();
    discard = answer == QMessageBox::Discard;
    return discard;
  }
  const QMessageBox::StandardButton answer = QMessageBox::warning(
      this,
      exiting ? QCoreApplication::translate("Workbench", "退出前导出裁剪进度")
              : QCoreApplication::translate("Workbench", "裁剪尚未导出"),
      exiting ? QCoreApplication::translate("Workbench", "当前场景包含尚未导出的删除操作。"
                               "是否在退出前导出？")
              : QCoreApplication::translate("Workbench", "当前场景包含尚未导出的删除操作。"),
      QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
      QMessageBox::Save);
  if (answer == QMessageBox::Save) {
    return exportCroppedScene();
  }
  discard = answer == QMessageBox::Discard;
  return discard;
}

bool MainWindow::beginUntitledProject(const QString &displayName,
                                      QString *errorMessage) {
  if (mRecoveryStore == nullptr) {
    if (errorMessage != nullptr && errorMessage->isEmpty()) {
      *errorMessage = QCoreApplication::translate("Workbench", "恢复工作区存储不可用。");
    }
    return false;
  }

  if (mCurrentRecovery.has_value() &&
      !discardCurrentRecovery(errorMessage)) {
    return false;
  }

  const std::optional<RecoveryWorkspace> recovery =
      mRecoveryStore->beginWorkspace(displayName, errorMessage);
  if (!recovery.has_value()) {
    return false;
  }
  QString createError;
  if (!mWorkspace.createUntitled(recovery->rootPath, displayName,
                                 &createError)) {
    mRecoveryStore->discardWorkspace(*recovery);
    if (errorMessage != nullptr) {
      *errorMessage = createError;
    }
    return false;
  }
  mResumeBatchPlan.clear();
  mViewport->resetProjectSession();
  mCurrentRecovery = recovery;
  checkpointCurrentRecovery();
  mRecoveryBlocked = false;
  return true;
}

bool MainWindow::checkpointCurrentRecovery(QString *failure) {
  if (mSuppressSnapshots || mRecoveryStore == nullptr || !mCurrentRecovery.has_value() ||
      !pathsReferToSameLocation(mCurrentRecovery->rootPath,mWorkspace.rootPath())) {
    return false;
  }
  mCurrentRecovery->displayName = mWorkspace.projectName();
  mCurrentRecovery->projectFilePath = mWorkspace.projectFilePath();
  mCurrentRecovery->datasetPath = mWorkspace.datasetPath();
  mCurrentRecovery->scenePath = mWorkspace.scenePath();
  mCurrentRecovery->sceneTranslation = mWorkspace.sceneTranslation();
  mCurrentRecovery->sceneRotation = mWorkspace.sceneRotation();
  mCurrentRecovery->sceneScale = mWorkspace.sceneScale();
  mCurrentRecovery->sceneCollection = mWorkspace.sceneCollectionJson();
  mCurrentRecovery->viewportGrid = mWorkspace.viewportGridSettings();
  QString error;
  if (!mRecoveryStore->checkpoint(*mCurrentRecovery, &error)) {
    if (failure) *failure = error;
    appendTaskEvent(
        QCoreApplication::translate("Workbench", "自动恢复检查点保存失败：%1").arg(error));
    return false;
  }
  return true;
}

void MainWindow::snapshotCurrentProject() {
  if (mSuppressSnapshots || mRecoveryStore == nullptr ||
      mWorkspace.projectFilePath().isEmpty() ||
      !QFileInfo::exists(mWorkspace.projectFilePath()) ||
      mWorkspace.rootPath().isEmpty()) {
    return;
  }
  const int maximumSnapshots =
      std::clamp(QSettings().value(QStringLiteral("recovery/maxSnapshots"), 20)
                     .toInt(),
                 3, 100);
  QString error;
  if (!mRecoveryStore
           ->createProjectSnapshot(
               mWorkspace.recoveryManifestJson(),
               mWorkspace.projectFilePath(), mWorkspace.rootPath(),
               maximumSnapshots, &error)
           .has_value()) {
    appendTaskEvent(
        QCoreApplication::translate("Workbench", "工程版本快照保存失败：%1").arg(error));
  }
}

bool MainWindow::discardCurrentRecovery(QString *errorMessage) {
  if (!mCurrentRecovery.has_value()) {
    return true;
  }
  if (ProcessSupervisor::hasUnfinishedTraining(QDir(mCurrentRecovery->rootPath)
          .filePath(QStringLiteral(".gsw/jobs/training"))) || ProcessSupervisor::hasUnfinishedBatches(mCurrentRecovery->rootPath)) {
    if (errorMessage) *errorMessage = QCoreApplication::translate("Workbench", "后台训练尚未结束或状态未验证；保留原工作区，不迁移或删除训练数据。请连接现有任务确认状态。");
    return false;
  }
  if (mRecoveryStore == nullptr) {
    if (errorMessage != nullptr) {
      *errorMessage = QCoreApplication::translate("Workbench", "恢复工作区存储不可用。");
    }
    return false;
  }
  const RecoveryWorkspace recovery = *mCurrentRecovery;
  if (!mRecoveryStore->discardWorkspace(recovery, errorMessage,mWorkspace.ownsPackageSession(recovery))) {
    return false;
  }
  mCurrentRecovery.reset();
  return true;
}

bool MainWindow::completeCurrentRecovery(
    const QString &managedProjectRoot, QString *errorMessage) {
  if (!mCurrentRecovery.has_value()) {
    return true;
  }
  if (ProcessSupervisor::hasUnfinishedTraining(QDir(mCurrentRecovery->rootPath)
          .filePath(QStringLiteral(".gsw/jobs/training"))) || ProcessSupervisor::hasUnfinishedBatches(mCurrentRecovery->rootPath)) {
    if (errorMessage) *errorMessage = QCoreApplication::translate("Workbench", "后台训练尚未结束或状态未验证；保留原工作区，不迁移或删除训练数据。请连接现有任务确认状态。");
    return false;
  }
  if (mRecoveryStore == nullptr ||
      !mRecoveryStore->completeWorkspace(*mCurrentRecovery,
                                         managedProjectRoot,
                                         errorMessage)) {
    return false;
  }
  mCurrentRecovery.reset();
  return true;
}

void MainWindow::offerStartupRecovery() {
  if (mDiscardRecoveryOnDestruction || mStartupRecovery.isEmpty()) {
    return;
  }
  QTimer::singleShot(0, this, [this]() { showRecoveryCenter(true); });
}

void MainWindow::showRecoveryCenter(const bool startupPrompt) {
  if (mRecoveryStore == nullptr) {
    if (!startupPrompt) {
      QMessageBox::information(this, QCoreApplication::translate("Workbench", "恢复中心"),
                               QCoreApplication::translate("Workbench", "恢复存储当前不可用。"));
    }
    return;
  }

  QString scanError;
  QList<RecoveryWorkspace> candidates =
      mRecoveryStore->recoverableWorkspaces(&scanError);
  if (mCurrentRecovery.has_value()) {
    candidates.erase(
        std::remove_if(candidates.begin(), candidates.end(),
                       [this](const RecoveryWorkspace &candidate) {
                         return candidate.sessionId ==
                                mCurrentRecovery->sessionId;
                       }),
        candidates.end());
  }
  if (candidates.isEmpty()) {
    if (!startupPrompt) {
      QMessageBox::information(
          this, QCoreApplication::translate("Workbench", "恢复中心"),
          scanError.isEmpty() ? QCoreApplication::translate("Workbench", "没有可恢复的异常退出工程。")
                              : scanError);
    }
    return;
  }

  QDialog dialog(this);
  AppLanguage::bind(&dialog, "windowTitle", AppLanguage::source("工程恢复中心"));
  dialog.resize(820, 380);
  auto *layout = new QVBoxLayout(&dialog);
  auto *description = new QLabel(
      startupPrompt
          ? QCoreApplication::translate("Workbench", "检测到上次异常退出保留的工程。选择一项恢复，"
                           "或稍后从“文件 → 恢复中心”处理。")
          : QCoreApplication::translate("Workbench", "以下工程由异常退出保护保留。"),
      &dialog);
  description->setWordWrap(true);
  layout->addWidget(description);

  auto *table = new QTableWidget(candidates.size(), 4, &dialog);
  table->setHorizontalHeaderLabels(
      {QCoreApplication::translate("Workbench", "更新时间"), QCoreApplication::translate("Workbench", "名称"),
       QCoreApplication::translate("Workbench", "状态"), QCoreApplication::translate("Workbench", "恢复位置")});
  table->setSelectionBehavior(QAbstractItemView::SelectRows);
  table->setSelectionMode(QAbstractItemView::ExtendedSelection);
  table->setEditTriggers(QAbstractItemView::NoEditTriggers);
  table->verticalHeader()->setVisible(false);
  for (qsizetype row = 0; row < candidates.size(); ++row) {
    const RecoveryWorkspace &candidate = candidates.at(row);
    table->setItem(
        static_cast<int>(row), 0,
        new QTableWidgetItem(
            candidate.updatedUtc.toLocalTime().toString(
                QStringLiteral("yyyy-MM-dd HH:mm:ss"))));
    table->setItem(static_cast<int>(row), 1,
                   new QTableWidgetItem(candidate.displayName));
    table->setItem(
        static_cast<int>(row), 2,
        new QTableWidgetItem(candidate.projectFilePath.isEmpty()
                                 ? QCoreApplication::translate("Workbench", "未命名工程")
                                 : QCoreApplication::translate("Workbench", "保存迁移待恢复")));
    table->setItem(
        static_cast<int>(row), 3,
        new QTableWidgetItem(QDir::toNativeSeparators(candidate.rootPath)));
  }
  for (int row = 0; row < table->rowCount(); ++row) table->item(row, 0)->setData(Qt::UserRole, row);
  table->setObjectName(QStringLiteral("recoveryRecords"));
  installAdaptiveColumns(table, 3,
      {{0, QStringLiteral("2088-08-28 18:58:58")},
       {2, QCoreApplication::translate("Workbench", "保存迁移待恢复")}},
      {{1, 120}, {2, 144}, {3, 160}});
  table->selectRow(0);
  layout->addWidget(table, 1);

  auto *buttons = new QDialogButtonBox(&dialog);
  auto *recoverButton =
      AppLanguage::text(buttons->addButton(QCoreApplication::translate("Workbench", "恢复所选工程"),
                         QDialogButtonBox::AcceptRole), AppLanguage::source("恢复所选工程"));
  auto *laterButton =
      AppLanguage::text(buttons->addButton(QCoreApplication::translate("Workbench", "稍后处理"),
                         QDialogButtonBox::RejectRole), AppLanguage::source("稍后处理"));
  connect(recoverButton, &QPushButton::clicked, &dialog,
          [&dialog]() { dialog.done(1); });
  connect(laterButton, &QPushButton::clicked, &dialog, &QDialog::reject);
  layout->addWidget(buttons);

  installRecordRemoval(table, recoverButton, &dialog,
      AppLanguage::source("永久删除所选恢复工程及其恢复目录。此操作不可撤销；外部关联文件保持不变。"),
      [candidates](int id) { return candidates.at(id).displayName + QLatin1Char('\n') + QDir::toNativeSeparators(candidates.at(id).rootPath); },
      [store = *mRecoveryStore, candidates](int id, QString *error) {
        if (ProcessSupervisor::hasUnfinishedTraining(QDir(candidates.at(id).rootPath)
                .filePath(QStringLiteral(".gsw/jobs/training"))) || ProcessSupervisor::hasUnfinishedBatches(candidates.at(id).rootPath)) {
          if (error) *error = QCoreApplication::translate("Workbench", "后台训练尚未结束或状态未验证；保留原工作区，不迁移或删除训练数据。请连接现有任务确认状态。");
          return false;
        }
        return store.discardWorkspace(candidates.at(id), error);
      });
  AppLanguage::bind(table->findChild<QAction *>(QStringLiteral("listRemoveSelected")), "text",
                    AppLanguage::source("永久删除所选"));
  AppLanguage::onChanged(&dialog, [table, description, startupPrompt, candidates]() {
    description->setText(startupPrompt
        ? QCoreApplication::translate("Workbench", "检测到上次异常退出保留的工程。选择一项恢复，或稍后从“文件 → 恢复中心”处理。")
        : QCoreApplication::translate("Workbench", "以下工程由异常退出保护保留。"));
    table->setHorizontalHeaderLabels({QCoreApplication::translate("Workbench", "更新时间"),
        QCoreApplication::translate("Workbench", "名称"), QCoreApplication::translate("Workbench", "状态"),
        QCoreApplication::translate("Workbench", "恢复位置")});
    for (int row = 0; row < table->rowCount(); ++row) {
      const auto &record = candidates.at(table->item(row, 0)->data(Qt::UserRole).toInt());
      table->item(row, 2)->setText(record.projectFilePath.isEmpty()
          ? QCoreApplication::translate("Workbench", "未命名工程")
          : QCoreApplication::translate("Workbench", "保存迁移待恢复"));
    }
  });
  if (dialog.exec() == QDialog::Accepted && selectedListRows(table).size() == 1)
    restoreRecoveryWorkspace(candidates.at(selectedListRows(table).first().data(Qt::UserRole).toInt()));
}

bool MainWindow::restoreRecoveryWorkspace(
    const RecoveryWorkspace &workspace) {
  // Recover the private working state, not an older published package.
  if(portable::isFile(workspace.projectFilePath) &&
      QFileInfo(portable::workingManifest(workspace.rootPath)).isFile())
    return openProjectFileImpl(workspace.projectFilePath,&workspace);
  if (!workspace.projectFilePath.isEmpty() &&
      QFileInfo::exists(workspace.projectFilePath)) {
    if (!openProjectFile(workspace.projectFilePath)) {
      return false;
    }
    if (!pathsReferToSameLocation(workspace.rootPath,
                                  mWorkspace.rootPath())) {
      QString discardError;
      if (!mRecoveryStore->completeWorkspace(
              workspace, mWorkspace.rootPath(), &discardError)) {
        appendTaskEvent(
            QCoreApplication::translate("Workbench", "工程已恢复，但旧恢复目录清理失败：%1")
                .arg(discardError));
      }
    } else {
      mCurrentRecovery = workspace;
      checkpointCurrentRecovery();
    }
    appendTaskEvent(
        QCoreApplication::translate("Workbench", "已从恢复中心恢复工程：%1")
            .arg(workspace.displayName));
    return true;
  }

  if (!confirmDiscardChanges()) {
    return false;
  }
  QString createError;
  if (!mWorkspace.createUntitled(workspace.rootPath, workspace.displayName,
                                 &createError)) {
    showError(QCoreApplication::translate("Workbench", "无法恢复未命名工程"), createError);
    return false;
  }
  mResumeBatchPlan.clear();
  mViewport->resetProjectSession();
  QString discardError;
  if (mCurrentRecovery.has_value() &&
      mCurrentRecovery->sessionId != workspace.sessionId &&
      !discardCurrentRecovery(&discardError)) {
    appendTaskEvent(
        QCoreApplication::translate("Workbench", "旧恢复工作区清理失败：%1").arg(discardError));
  }
  mCurrentRecovery = workspace;
  mRecoveryBlocked = true;
  QString importRecoveryError;
  if (!recoverInterruptedProjectImports(&importRecoveryError)) {
    appendTaskEvent(
        QCoreApplication::translate("Workbench", "未命名工程已恢复，但导入事务仍待处理：%1")
            .arg(importRecoveryError));
    QMessageBox::warning(
        this, QCoreApplication::translate("Workbench", "导入恢复待处理"),
        QCoreApplication::translate("Workbench", "工程数据已保留，但未完成的导入事务尚未恢复。"
                       "修复 Python/worker 环境后，可重新启动软件再重试。\n\n%1")
            .arg(importRecoveryError));
  } else {
    mRecoveryBlocked = false;
  }
  QString attachError;
  if (!workspace.datasetPath.isEmpty() &&
      QFileInfo(workspace.datasetPath).isDir() &&
      !mWorkspace.setDatasetPath(workspace.datasetPath, &attachError)) {
    appendTaskEvent(
        QCoreApplication::translate("Workbench", "恢复工程的数据集未能自动关联：%1").arg(attachError));
  }
  if (!workspace.scenePath.isEmpty() &&
      QFileInfo(workspace.scenePath).isFile() &&
      !mWorkspace.setScenePath(workspace.scenePath, &attachError)) {
    appendTaskEvent(
        QCoreApplication::translate("Workbench", "恢复工程的场景未能自动关联：%1").arg(attachError));
  }
  if (!workspace.scenePath.isEmpty()) {
    QString transformError;
    if (!mWorkspace.setSceneTransform(workspace.sceneTranslation,
                                      workspace.sceneRotation,
                                      workspace.sceneScale,
                                      &transformError)) {
      appendTaskEvent(
          QCoreApplication::translate("Workbench", "恢复工程的模型变换失败：%1").arg(transformError));
    }
  }
  if (!workspace.sceneCollection.isEmpty()) {
    QString cropError;
    if (!mWorkspace.restoreSceneCollection(workspace.sceneCollection,&cropError))
      showError(QCoreApplication::translate("Workbench","无法打开工程"),cropError);
    updateWorkspaceUi();
  }
  if (!workspace.viewportGrid.isUndefined()) {
    // Invalid presentation metadata must not prevent recovering models,
    // transforms, datasets or complete training checkpoints.
    const auto grid = ViewportGridSettings::fromJson(workspace.viewportGrid);
    if (!grid || !workspace.viewportGrid.isObject()) {
      appendTaskEvent(QCoreApplication::translate("Workbench", "视口网格设置无效。"));
    } else {
      QString gridError;
      if (!mWorkspace.setViewportGridSettings(workspace.viewportGrid.toObject(),
                                               &gridError))
        appendTaskEvent(AppLanguage::diagnosticText(gridError));
    }
  }
  if (!mRecoveryBlocked) {
    QString trainingRecoveryError;
    if (!recoverInterruptedTraining(&trainingRecoveryError)) {
      appendTaskEvent(
          QCoreApplication::translate("Workbench", "未命名工程已恢复，但训练检查点仍待处理：%1")
              .arg(trainingRecoveryError));
      QMessageBox::warning(
          this, QCoreApplication::translate("Workbench", "训练检查点恢复待处理"),
          QCoreApplication::translate("Workbench", "工程和训练输出仍保留在磁盘上，但未能自动关联最近的"
                         "完整检查点。\n\n%1")
              .arg(trainingRecoveryError));
    }
  }
  checkpointCurrentRecovery();
  updateWorkspaceUi();
  appendTaskEvent(
      QCoreApplication::translate("Workbench", "已恢复未命名工程：%1").arg(workspace.displayName));
  return true;
}

void MainWindow::showSnapshotHistory() {
  if (mRecoveryStore == nullptr ||
      mWorkspace.projectFilePath().isEmpty()) {
    QMessageBox::information(this, QCoreApplication::translate("Workbench", "版本历史"),
                             QCoreApplication::translate("Workbench", "请先保存工程。"));
    return;
  }
  QString error;
  const QList<ProjectSnapshot> snapshots =
      mRecoveryStore->projectSnapshots(mWorkspace.rootPath(), &error);
  if (snapshots.isEmpty()) {
    QMessageBox::information(
        this, QCoreApplication::translate("Workbench", "版本历史"),
        error.isEmpty() ? QCoreApplication::translate("Workbench", "当前工程还没有自动快照。")
                        : error);
    return;
  }

  QDialog dialog(this);
  AppLanguage::bind(&dialog, "windowTitle", AppLanguage::source("工程版本历史"));
  dialog.resize(720, 360);
  auto *layout = new QVBoxLayout(&dialog);
  auto *description = AppLanguage::text(new QLabel(&dialog), AppLanguage::source(
      "快照保存工程状态，不单独备份模型。恢复单文件工程会替换工作区中的当前编辑，请先另存未保存的修改。"));
  description->setWordWrap(true);
  layout->addWidget(description);
  auto *table = new QTableWidget(snapshots.size(), 2, &dialog);
  table->setObjectName(QStringLiteral("snapshotRecords"));
  table->setHorizontalHeaderLabels(
      {QCoreApplication::translate("Workbench", "快照时间"), QCoreApplication::translate("Workbench", "来源工程")});
  table->setSelectionBehavior(QAbstractItemView::SelectRows);
  table->setSelectionMode(QAbstractItemView::ExtendedSelection);
  table->setEditTriggers(QAbstractItemView::NoEditTriggers);
  table->verticalHeader()->setVisible(false);
  for (qsizetype row = 0; row < snapshots.size(); ++row) {
    const ProjectSnapshot &snapshot = snapshots.at(row);
    table->setItem(
        static_cast<int>(row), 0,
        new QTableWidgetItem(snapshot.createdUtc.toLocalTime().toString(
            QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz"))));
    table->setItem(
        static_cast<int>(row), 1,
        new QTableWidgetItem(
            QDir::toNativeSeparators(snapshot.sourceProjectFilePath)));
  }
  for (int row = 0; row < table->rowCount(); ++row) table->item(row, 0)->setData(Qt::UserRole, row);
  installAdaptiveColumns(table, 1, {{0, QStringLiteral("2088-08-28 18:58:58.888")}}, {{1, 160}});
  auto *identity = new QLabel(&dialog);
  identity->setObjectName(QStringLiteral("snapshotPlyNotice"));
  identity->setWordWrap(true);
  layout->addWidget(identity);
  const auto refreshIdentity = [this, table, identity, &snapshots]() {
    const auto selected = selectedListRows(table);
    QString text;
    if (selected.size() == 1) {
      const int index = selected.first().data(Qt::UserRole).toInt();
      const auto json = mRecoveryStore->projectSnapshotJson(snapshots.at(index));
      const auto state = QJsonDocument::fromJson(json).object();
      text = mWorkspace.packageSession()
          ? portable::snapshotSelectionNotice(state, mWorkspace.packageSession()->rootPath)
          : snapshotPly::notice(state);
    }
    identity->setText(text);
  };
  connect(table, &QTableWidget::itemSelectionChanged, identity, refreshIdentity);
  AppLanguage::onChanged(identity, refreshIdentity);
  table->selectRow(0);
  layout->addWidget(table, 1);
  auto *buttons = new QDialogButtonBox(&dialog);
  auto *restoreButton =
      AppLanguage::text(buttons->addButton(QCoreApplication::translate("Workbench", "恢复为新工程"),
                         QDialogButtonBox::AcceptRole), AppLanguage::source("恢复为新工程"));
  auto *cancelButton =
      AppLanguage::text(buttons->addButton(QCoreApplication::translate("Workbench", "取消"),
                         QDialogButtonBox::RejectRole), AppLanguage::source("取消"));
  connect(restoreButton, &QPushButton::clicked, &dialog, &QDialog::accept);
  connect(cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);
  layout->addWidget(buttons);
  installRecordRemoval(table, restoreButton, &dialog,
      AppLanguage::source("仅删除所选工程快照。当前工程、模型和数据集文件保持不变。"),
      [snapshots](int id) { return QDir::toNativeSeparators(snapshots.at(id).snapshotPath); },
      [store = *mRecoveryStore, snapshots, root = mWorkspace.rootPath()](int id, QString *error) {
        return store.discardProjectSnapshot(snapshots.at(id), root, error);
      });
  AppLanguage::onChanged(table, [table]() {
    table->setHorizontalHeaderLabels({QCoreApplication::translate("Workbench", "快照时间"),
        QCoreApplication::translate("Workbench", "来源工程")});
  });
  if (dialog.exec() != QDialog::Accepted || selectedListRows(table).size() != 1) {
    return;
  }

  const ProjectSnapshot selected = snapshots.at(selectedListRows(table).first().data(Qt::UserRole).toInt());
  if(mWorkspace.packageSession()){
    const auto state=mRecoveryStore->projectSnapshotJson(selected,&error);
    if(state.isEmpty()||!mWorkspace.restorePackageSnapshot(state,&error))
      showError(QCoreApplication::translate("Workbench","无法恢复工程快照"),error);
    else appendTaskEvent(QCoreApplication::translate("Workbench","快照已恢复到工作区；保存工程后才会更新单文件。"));
    return;
  }
  const QFileInfo currentProject(mWorkspace.projectFilePath());
  QString projectStemName = currentProject.fileName();
  const QString suffix = QStringLiteral(".gsw.json");
  if (projectStemName.endsWith(suffix, Qt::CaseInsensitive)) {
    projectStemName.chop(suffix.size());
  }
  const QString restoredPath =
      QDir(currentProject.absolutePath())
          .filePath(QStringLiteral("%1-restored-%2.gsw.json")
                        .arg(projectStemName,
                             QDateTime::currentDateTime().toString(
                                 QStringLiteral("yyyyMMdd-HHmmss"))));
  if (!mRecoveryStore->restoreProjectSnapshot(selected, restoredPath,
                                               &error)) {
    showError(QCoreApplication::translate("Workbench", "无法恢复工程快照"), error);
    return;
  }
  appendTaskEvent(
      QCoreApplication::translate("Workbench", "工程快照已恢复为：%1")
          .arg(QDir::toNativeSeparators(restoredPath)));
  openProjectFile(restoredPath);
}

void MainWindow::configureExternalBackup() {
  const QString current =
      QSettings()
          .value(QStringLiteral("recovery/externalBackupRoot"))
          .toString();
  const QString selected = QFileDialog::getExistingDirectory(
      this, QCoreApplication::translate("Workbench", "选择第二存储位置"), current);
  if (selected.isEmpty()) {
    return;
  }
  if (!mWorkspace.rootPath().isEmpty()) {
    const QStorageInfo projectStorage(mWorkspace.rootPath());
    const QStorageInfo backupStorage(selected);
    if (projectStorage.isValid() && backupStorage.isValid() &&
        pathsReferToSameLocation(projectStorage.rootPath(),
                                 backupStorage.rootPath())) {
      QMessageBox::warning(
          this, QCoreApplication::translate("Workbench", "请选择另一存储设备"),
          QCoreApplication::translate("Workbench", "所选位置与当前工程位于同一卷，无法防护整盘损坏。"
                         "请选择另一块硬盘、移动存储、NAS 或网络共享。"));
      return;
    }
  }
  QSettings().setValue(QStringLiteral("recovery/externalBackupRoot"),
                       QDir::cleanPath(QFileInfo(selected).absoluteFilePath()));
  appendTaskEvent(
      QCoreApplication::translate("Workbench", "第二存储位置已设置为：%1")
          .arg(QDir::toNativeSeparators(selected)));
  startExternalBackup(true);
}

void MainWindow::startExternalBackup(const bool interactive) {
  if (mExternalBackupRunning) {
    if (interactive) {
      QMessageBox::information(this, QCoreApplication::translate("Workbench", "外部备份"),
                               QCoreApplication::translate("Workbench", "外部备份正在运行。"));
    }
    return;
  }
  const QString backupRoot =
      QSettings()
          .value(QStringLiteral("recovery/externalBackupRoot"))
          .toString();
  if (backupRoot.isEmpty()) {
    if (interactive) {
      configureExternalBackup();
    }
    return;
  }
  if (mWorkspace.projectFilePath().isEmpty() ||
      mWorkspace.rootPath().isEmpty() ||
      mWorkspace.hasPendingDataMigration()) {
    if (interactive) {
      QMessageBox::information(
          this, QCoreApplication::translate("Workbench", "外部备份"),
          QCoreApplication::translate("Workbench", "请先完成工程保存和数据迁移。"));
    }
    return;
  }

  const QString projectFile = mWorkspace.projectFilePath();
  const QString projectDataRoot = mWorkspace.rootPath();
  const QString linkedDatasetPath = mWorkspace.datasetPath();
  const QString linkedScenePath = mWorkspace.scenePath();
  mExternalBackupRunning = true;
  statusBar()->showMessage(
      QCoreApplication::translate("Workbench", "正在后台创建去重外部备份…"));
  appendTaskEvent(QCoreApplication::translate("Workbench", "外部备份已开始：%1")
                      .arg(QDir::toNativeSeparators(backupRoot)));

  auto *watcher = new QFutureWatcher<ExternalBackupTaskResult>(this);
  connect(watcher, &QFutureWatcher<ExternalBackupTaskResult>::finished, this,
          [this, watcher, interactive]() {
            const ExternalBackupTaskResult result = watcher->result();
            watcher->deleteLater();
            mExternalBackupRunning = false;
            if (!result.snapshot.has_value()) {
              statusBar()->showMessage(QCoreApplication::translate("Workbench", "外部备份失败"), 8000);
              appendTaskEvent(
                  QCoreApplication::translate("Workbench", "外部备份失败：%1").arg(result.error));
              if (interactive) {
                showError(QCoreApplication::translate("Workbench", "无法完成外部备份"), result.error);
              }
              return;
            }
            statusBar()->showMessage(QCoreApplication::translate("Workbench", "外部备份已完成"), 8000);
            appendTaskEvent(
                QCoreApplication::translate("Workbench", "外部备份已完成：%1 个文件，%2")
                    .arg(result.snapshot->fileCount)
                    .arg(formatFileSize(result.snapshot->totalBytes)));
          });
  watcher->setFuture(QtConcurrent::run(
      [backupRoot, projectFile, projectDataRoot, linkedDatasetPath,
       linkedScenePath]() {
        ExternalBackupTaskResult result;
        ExternalBackupStore store(backupRoot);
        result.snapshot = store.backupProject(
            projectFile, projectDataRoot, &result.error, linkedDatasetPath,
            linkedScenePath);
        return result;
      }));
}

void MainWindow::showExternalBackups() {
  const QString backupRoot =
      QSettings()
          .value(QStringLiteral("recovery/externalBackupRoot"))
          .toString();
  if (backupRoot.isEmpty()) {
    configureExternalBackup();
    return;
  }
  ExternalBackupStore store(backupRoot);
  QString error;
  const QList<ExternalBackupSnapshot> backups = store.snapshots(&error);
  if (backups.isEmpty()) {
    QMessageBox::information(
        this, QCoreApplication::translate("Workbench", "外部备份与恢复"),
        error.isEmpty() ? QCoreApplication::translate("Workbench", "第二存储位置中还没有备份。")
                        : error);
    return;
  }

  QDialog dialog(this);
  AppLanguage::bind(&dialog, "windowTitle", AppLanguage::source("外部备份与恢复"));
  dialog.resize(780, 380);
  auto *layout = new QVBoxLayout(&dialog);
  auto *table = new QTableWidget(backups.size(), 4, &dialog);
  table->setObjectName(QStringLiteral("backupRecords"));
  table->setHorizontalHeaderLabels(
      {QCoreApplication::translate("Workbench", "备份时间"), QCoreApplication::translate("Workbench", "工程"),
       QCoreApplication::translate("Workbench", "文件数"), QCoreApplication::translate("Workbench", "逻辑大小")});
  table->setSelectionBehavior(QAbstractItemView::SelectRows);
  table->setSelectionMode(QAbstractItemView::ExtendedSelection);
  table->setEditTriggers(QAbstractItemView::NoEditTriggers);
  table->verticalHeader()->setVisible(false);
  for (qsizetype row = 0; row < backups.size(); ++row) {
    const ExternalBackupSnapshot &backup = backups.at(row);
    table->setItem(
        static_cast<int>(row), 0,
        new QTableWidgetItem(backup.createdUtc.toLocalTime().toString(
            QStringLiteral("yyyy-MM-dd HH:mm:ss"))));
    table->setItem(static_cast<int>(row), 1,
                   new QTableWidgetItem(backup.projectName));
    table->setItem(static_cast<int>(row), 2,
                   new QTableWidgetItem(
                       QString::number(backup.fileCount)));
    table->setItem(static_cast<int>(row), 3,
                   new QTableWidgetItem(formatFileSize(backup.totalBytes)));
  }
  for (int row = 0; row < table->rowCount(); ++row) table->item(row, 0)->setData(Qt::UserRole, row);
  installAdaptiveColumns(table, 1,
      {{0, QStringLiteral("2088-08-28 18:58:58")}, {2, QStringLiteral("888888")},
       {3, QStringLiteral("8888.88 GB")}},
      {{1, 160}});
  table->selectRow(0);
  layout->addWidget(table, 1);
  auto *buttons = new QDialogButtonBox(&dialog);
  auto *restoreButton =
      AppLanguage::text(buttons->addButton(QCoreApplication::translate("Workbench", "恢复所选备份"),
                         QDialogButtonBox::AcceptRole), AppLanguage::source("恢复所选备份"));
  auto *closeButton =
      AppLanguage::text(buttons->addButton(QCoreApplication::translate("Workbench", "关闭"),
                         QDialogButtonBox::RejectRole), AppLanguage::source("关闭"));
  connect(restoreButton, &QPushButton::clicked, &dialog, &QDialog::accept);
  connect(closeButton, &QPushButton::clicked, &dialog, &QDialog::reject);
  layout->addWidget(buttons);
  installRecordRemoval(table, restoreButton, &dialog,
      AppLanguage::source("仅删除所选备份快照清单。共享备份数据及源文件保留，不会回收全部逻辑大小对应的空间。"),
      [backups](int id) { return backups.at(id).projectName + QLatin1Char('\n') + QDir::toNativeSeparators(backups.at(id).manifestPath); },
      [store, backups](int id, QString *error) { return store.discardSnapshot(backups.at(id), error); });
  AppLanguage::onChanged(table, [table]() {
    table->setHorizontalHeaderLabels({QCoreApplication::translate("Workbench", "备份时间"),
        QCoreApplication::translate("Workbench", "工程"), QCoreApplication::translate("Workbench", "文件数"),
        QCoreApplication::translate("Workbench", "逻辑大小")});
  });
  if (dialog.exec() != QDialog::Accepted || selectedListRows(table).size() != 1) {
    return;
  }

  const ExternalBackupSnapshot selected = backups.at(selectedListRows(table).first().data(Qt::UserRole).toInt());
  const QString destinationParent = QFileDialog::getExistingDirectory(
      this, QCoreApplication::translate("Workbench", "选择备份恢复位置"));
  if (destinationParent.isEmpty()) {
    return;
  }
  const QString destination =
      QDir(destinationParent)
          .filePath(QStringLiteral("%1-restored-%2")
                        .arg(safeFileName(selected.projectName),
                             QDateTime::currentDateTime().toString(
                                 QStringLiteral("yyyyMMdd-HHmmss"))));
  QProgressDialog progress(QCoreApplication::translate("Workbench", "正在校验并恢复外部备份…"),
                           QString(), 0, 0, this);
  progress.setWindowModality(Qt::WindowModal);
  progress.setCancelButton(nullptr);
  QFutureWatcher<QPair<bool, QString>> watcher;
  connect(&watcher, &QFutureWatcher<QPair<bool, QString>>::finished,
          &progress, &QProgressDialog::close);
  watcher.setFuture(QtConcurrent::run(
      [backupRoot, selected, destination]() {
        QString restoreError;
        const bool restored =
            ExternalBackupStore(backupRoot)
                .restore(selected, destination, &restoreError);
        return qMakePair(restored, restoreError);
      }));
  if (!watcher.isFinished()) {
    progress.exec();
  }
  watcher.waitForFinished();
  const QPair<bool, QString> restored = watcher.result();
  if (!restored.first) {
    showError(QCoreApplication::translate("Workbench", "无法恢复外部备份"), restored.second);
    return;
  }
  appendTaskEvent(
      QCoreApplication::translate("Workbench", "外部备份已恢复到：%1")
          .arg(QDir::toNativeSeparators(destination)));
  QMessageBox::information(
      this, QCoreApplication::translate("Workbench", "外部备份已恢复"),
      QCoreApplication::translate("Workbench", "恢复文件已写入：\n%1")
          .arg(QDir::toNativeSeparators(destination)));
}

bool MainWindow::saveProject(const bool forceChoosePath) {
  if(mPackageIoBusy)return false;
  if (!ensureProjectRecoveryReady()) {
    return false;
  }
  if (!mWorkspace.hasProject()) {
    return false;
  }
  const auto activeWriter = [this] { return mProcessSupervisor.isRunning() ||
      ProcessSupervisor::hasUnfinishedTraining(QDir(mWorkspace.rootPath())
          .filePath(QStringLiteral(".gsw/jobs/training"))) || ProcessSupervisor::hasUnfinishedBatches(mWorkspace.rootPath()); };
  const bool taskRunning = activeWriter();
  const auto edited = mViewport->projectPointEditSnapshots();
  const bool hasCrop = mWorkspace.hasSavedPointEdits() ||
      std::any_of(edited.cbegin(), edited.cend(), [](const auto &v) { return v.deleted.count(true) > 0; });
  const auto saveWorking = [&] {
    QString why;
    const bool recorded = mWorkspace.saveWithScenePointEdits(mViewport->projectPointEditSnapshots(), [&] {
      if (mWorkspace.packageSession()) return mWorkspace.saveManifest({},&why);
      return checkpointCurrentRecovery(&why);
    }, &why);
    if(!recorded && (mWorkspace.packageSession() || hasCrop || !why.isEmpty())){
      showError(QCoreApplication::translate("Workbench","无法保存工程"),why);return false;
    }
    if (recorded) mViewport->markProjectPointEditsSaved(mWorkspace.sceneObjects());
    if (mWorkspace.packageSession()) checkpointCurrentRecovery();
    snapshotCurrentProject();
    QMessageBox::information(this,QCoreApplication::translate("Workbench","任务仍在运行"),
        QCoreApplication::translate("Workbench","已保留当前工作区。任务仍在写入数据，请在任务结束后保存完整的单文件工程；上次保存的文件未更改。"));
    return false;
  };
  if(taskRunning && (forceChoosePath||mWorkspace.isUntitled()||mWorkspace.packageSession()||hasCrop)){
    return saveWorking();
  }
  if (taskRunning && forceChoosePath && mWorkspace.hasPendingDataMigration()) {
    QMessageBox::information(
        this, QCoreApplication::translate("Workbench", "工程另存正在等待迁移"),
        QCoreApplication::translate("Workbench", "当前任务结束后会自动完成已选择位置的数据迁移。"
                       "迁移完成前可继续使用“保存工程”记录进度。"));
    return false;
  }
  if (!taskRunning && mWorkspace.hasPendingDataMigration()) {
    QString migrationError;
    statusBar()->showMessage(QCoreApplication::translate("Workbench", "正在完成工程数据迁移…"));
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const bool migrated = finalizePendingProjectSave(&migrationError);
    QApplication::restoreOverrideCursor();
    statusBar()->clearMessage();
    if (!migrated) {
      showError(QCoreApplication::translate("Workbench", "无法完成工程数据迁移"), migrationError);
      return false;
    }
  }
  QString target = mWorkspace.projectFilePath();
  const bool legacySave=!forceChoosePath && !hasCrop && mWorkspace.keepsLegacyGswOnSave();
  if (forceChoosePath || target.isEmpty() || (!taskRunning && !mWorkspace.packageSession() && !legacySave)) {
    target = QFileDialog::getSaveFileName(
        this, QCoreApplication::translate("Workbench", "保存工程"), suggestedProjectFilePath(),
        QCoreApplication::translate("Workbench", "GSW 单文件工程 (*.gsw)"));
    if (target.isEmpty()) {
      return false;
    }
    if (!portable::isFile(target)) {
      if(target.endsWith(QStringLiteral(".gsw.json"),Qt::CaseInsensitive))target.chop(9);
      target += QStringLiteral(".gsw");
      if(QFileInfo::exists(target) && QMessageBox::question(this,QCoreApplication::translate("Workbench","保存工程"),
          QCoreApplication::translate("Workbench","目标工程已存在。替换 %1？").arg(QDir::toNativeSeparators(target)),
          QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes)return false;
    }
  }
  // The file chooser spins an event loop; a writer may start while it is up.
  if(!taskRunning && activeWriter())return saveWorking();
  QString error;
  statusBar()->showMessage(taskRunning
                               ? QCoreApplication::translate("Workbench", "正在保存工程状态…")
                               : QCoreApplication::translate("Workbench", "正在保存工程与托管数据…"));
  QApplication::setOverrideCursor(Qt::WaitCursor);
  const QString oldRoot = mWorkspace.rootPath();
  bool saved=false;
  {
    QScopedValueRollback<bool> guard(mPackageIoBusy,true);
    std::unique_ptr<ProjectFileProgress> progress;
    if(!legacySave&&portable::isFile(target))progress=std::make_unique<ProjectFileProgress>(mWorkspace,this,
        QCoreApplication::translate("Workbench","正在将照片、模型和工程数据写入单文件…"));
    saved=mWorkspace.saveWithScenePointEdits(mViewport->projectPointEditSnapshots(), [&] {
      return taskRunning?mWorkspace.saveManifest(target,&error):mWorkspace.save(legacySave?QString():target,&error);
    }, &error);
  }
  QApplication::restoreOverrideCursor();
  statusBar()->clearMessage();
  if (!saved) {
    showError(QCoreApplication::translate("Workbench", "无法保存工程"), error);
    return false;
  }
  if(!error.isEmpty())appendTaskEvent(error);
  mViewport->markProjectPointEditsSaved(mWorkspace.sceneObjects());
  remapTaskOutputDirectories(oldRoot, mWorkspace.rootPath());
  if (!taskRunning && !mWorkspace.isUntitled() &&
      !mWorkspace.hasPendingDataMigration()) {
    if (mCurrentRecovery.has_value() &&
        !pathsReferToSameLocation(mCurrentRecovery->rootPath,
                                  mWorkspace.rootPath())) {
      QString discardError;
      if (!(mWorkspace.packageSession()?discardCurrentRecovery(&discardError):
            completeCurrentRecovery(mWorkspace.rootPath(), &discardError))) {
        appendTaskEvent(
            QCoreApplication::translate("Workbench", "已保存工程，但恢复工作区清理失败：%1")
                .arg(discardError));
      }
    }
  }
  QSettings settings;
  settings.setValue(QStringLiteral("project/lastSaveDirectory"),
                    QFileInfo(target).absolutePath());
  if(mWorkspace.packageSession()){
    mCurrentRecovery=mWorkspace.packageSession();checkpointCurrentRecovery();
  }
  snapshotCurrentProject();
  if (!taskRunning && !mWorkspace.hasPendingDataMigration()) {
    startExternalBackup(false);
  }
  if (taskRunning) {
    appendTaskEvent(
        mWorkspace.hasPendingDataMigration()
            ? QCoreApplication::translate("Workbench", "工程状态已保存：%1；后台任务继续运行，"
                             "结束后将自动迁移托管数据。")
                  .arg(QDir::toNativeSeparators(target))
            : QCoreApplication::translate("Workbench", "工程状态已保存：%1；后台任务继续运行。")
                  .arg(QDir::toNativeSeparators(target)));
  } else if(mWorkspace.packageSession()){
    appendTaskEvent(QCoreApplication::translate("Workbench","单文件工程已保存：%1").arg(QDir::toNativeSeparators(target)));
  } else {
    appendTaskEvent(QCoreApplication::translate("Workbench", "工程已保存：%1（数据：%2）")
                        .arg(QDir::toNativeSeparators(target),
                             QDir::toNativeSeparators(mWorkspace.rootPath())));
  }
  return true;
}

bool MainWindow::finalizePendingProjectSave(QString *errorMessage) {
  if (!mWorkspace.hasPendingDataMigration()) {
    return true;
  }
  const QString oldRoot = mWorkspace.rootPath();
  if (ProcessSupervisor::hasUnfinishedTraining(QDir(oldRoot)
          .filePath(QStringLiteral(".gsw/jobs/training"))) || ProcessSupervisor::hasUnfinishedBatches(oldRoot)) {
    if (errorMessage) *errorMessage = QCoreApplication::translate("Workbench", "后台训练尚未结束或状态未验证；保留原工作区，不迁移或删除训练数据。请连接现有任务确认状态。");
    return false;
  }
  if (!mWorkspace.finalizeDataMigration(errorMessage)) {
    return false;
  }
  remapTaskOutputDirectories(oldRoot, mWorkspace.rootPath());
  if (mCurrentRecovery.has_value() &&
      pathsReferToSameLocation(mCurrentRecovery->rootPath, oldRoot)) {
    QString discardError;
    if (!completeCurrentRecovery(mWorkspace.rootPath(), &discardError)) {
      appendTaskEvent(
          QCoreApplication::translate("Workbench", "工程迁移完成，但恢复工作区清理失败：%1")
              .arg(discardError));
    }
  }
  appendTaskEvent(QCoreApplication::translate("Workbench", "工程托管数据已迁移到：%1")
                      .arg(QDir::toNativeSeparators(mWorkspace.rootPath())));
  return true;
}

bool MainWindow::recoverInterruptedTraining(QString *errorMessage) {
  if (ProcessSupervisor::hasUnfinishedTraining(QDir(mWorkspace.rootPath())
          .filePath(QStringLiteral(".gsw/jobs/training"))) || ProcessSupervisor::hasUnfinishedBatches(mWorkspace.rootPath())) return true;
  QString loadError;
  const ActiveTrainingJob job =
      loadActiveTrainingJob(mWorkspace.rootPath(), &loadError);
  if (!loadError.isEmpty()) {
    if (errorMessage != nullptr) {
      *errorMessage = loadError;
    }
    return false;
  }
  if (!job.isValid() || job.previewRecovered) {
    return true;
  }
  const bool resumable = nativeResumeIteration(job.outputSceneRoot) > 0;

  QString resultError;
  std::optional<ResolvedTrainingPointCloud> checkpoint =
      resolveTrainingPointCloud(job.outputSceneRoot, std::nullopt,
                                &resultError);
  if (!checkpoint.has_value()) {
    QString clearError;
    if (!resumable && !clearActiveTrainingJob(mWorkspace.rootPath(), &clearError)) {
      if (errorMessage != nullptr) {
        *errorMessage = clearError;
      }
      return false;
    }
    appendTaskEvent(
        QCoreApplication::translate("Workbench", "检测到上次训练被中断，但尚无完整检查点可恢复。"));
    return true;
  }

  GenerationHistoryStore history(mWorkspace.rootPath());
  QString historyError;
  if (!history.migrateActiveTraining(&historyError) && !historyError.isEmpty())
    appendTaskEvent(historyError);
  GenerationExperiment archived;
  for (const auto &record : history.records()) {
    if (record.pipeline == QStringLiteral("training") &&
        pathsReferToSameLocation(record.outputRoot, job.outputSceneRoot)) {
      archived = record;
      break;
    }
  }
  QString resultId = job.resultSceneId.isEmpty()
      ? QUuid::createUuid().toString(QUuid::WithoutBraces) : job.resultSceneId;
  for (const auto &object : mWorkspace.sceneObjects()) {
    if (object.id == resultId && (!archived.isValid() ||
        !pathsReferToSameLocation(object.path, archived.resultPath))) {
      // A persisted slot may now hold a user replacement. Recovery is a
      // result import, never permission to reclaim that independent model.
      resultId = QUuid::createUuid().toString(QUuid::WithoutBraces);
      break;
    }
  }
  const std::optional<ResolvedTrainingPointCloud> durable =
      publishDurableTrainingPointCloud(
          *checkpoint, mWorkspace.rootPath(), job.outputSceneRoot,
          resultId, &resultError);
  if (!durable.has_value()) {
    if (errorMessage != nullptr) {
      *errorMessage =
          QCoreApplication::translate("Workbench", "最近检查点有效，但无法发布保护副本：%1")
              .arg(resultError);
    }
    return false;
  }
  checkpoint = durable;

  QString sceneError;
  if (!mWorkspace.publishGeneratedScene(checkpoint->path, resultId, &sceneError)) {
    if (errorMessage != nullptr) {
      *errorMessage = sceneError;
    }
    return false;
  }
  if (!mWorkspace.projectFilePath().isEmpty() &&
      !mWorkspace.saveManifest({}, &sceneError)) {
    if (errorMessage != nullptr) {
      *errorMessage = sceneError;
    }
    return false;
  }
  QString clearError;
  if (resumable) {
    auto recovered = job;
    recovered.previewRecovered = true;
    recovered.resultSceneId = resultId;
    if (!saveActiveTrainingJob(mWorkspace.rootPath(), recovered, errorMessage)) return false;
  }
  if (!resumable && !clearActiveTrainingJob(mWorkspace.rootPath(), &clearError)) {
    if (errorMessage != nullptr) {
      *errorMessage = clearError;
    }
    return false;
  }

  if (archived.isValid()) {
    const QString status = archived.status == QStringLiteral("queued") ||
        archived.status == QStringLiteral("running")
        ? QStringLiteral("interrupted") : archived.status;
    updateGenerationExperiment(mWorkspace.rootPath(), archived.id, status,
                               checkpoint->path, resultId);
  }

  appendTaskEvent(
      QCoreApplication::translate("Workbench", "已从中断训练恢复最近完整检查点：迭代 %1，%2")
          .arg(checkpoint->iteration)
          .arg(QDir::toNativeSeparators(checkpoint->path)));
  return true;
}

bool MainWindow::exportModel() {
  if (!mViewport->canOpenModelExport() || mSelectionBusy || mViewport->modelTransformActive() ||
      mProcessSupervisor.isRunning() || !ensureProjectRecoveryReady()) return false;
  QStringList protectedPaths{mWorkspace.projectFilePath()};
  for (const auto &object : mWorkspace.sceneObjects()) protectedPaths.append(object.path);
  // Explicit tree selection can include a hidden row. Viewport transform
  // selection deliberately excludes it; "selected" and "visible" are distinct.
  const auto layers=mViewport->modelCollectionLayers();
  auto selection=selectedSceneTreeIds();if(selection.isEmpty())selection=mViewport->selectedSceneIds();
  const QSet<QString> selectedIds(selection.cbegin(),selection.cend());
  QStringList selectedSources,visibleSources;
  for(const auto &layer:layers){
    if(selectedIds.contains(layer.id))selectedSources.append(layer.model.sourcePath);
    if(layer.visible)visibleSources.append(layer.model.sourcePath);
  }
  ModelCollectionRequest collection;
  collection.reference=mViewport->sceneReferenceCoordinates();
  if(!layers.isEmpty())collection.referenceId=layers.first().id;
  auto currentExport=mViewport->modelExportOptions();
  for(const auto &object:mWorkspace.sceneObjects())if(object.id==mWorkspace.activeSceneId()&&
      QFileInfo(object.path)==QFileInfo(currentExport.sourcePath)){
    currentExport.surveySource=!object.lasCloud.isEmpty()?object.lasCloud:!object.textCloud.isEmpty()?object.textCloud:object.e57Station;
    if(!object.lasCloud.isEmpty())protectedPaths.append(QFileInfo(object.path).dir().filePath(QStringLiteral("source.lasblob")));
    break;
  }
  QString savedTextLayer;
  if (currentExport.surveySource.value("schema") == "gsw.text_points/1" &&
      mViewport->exportableModelAvailable() && !mViewport->hasUnsavedSceneEdits()) {
    savedTextLayer = mWorkspace.savedTextLayerReference(mViewport->activeSceneId(),
        currentExport.sourcePath, currentExport.deletedVertices);
  }
  ModelExportDialog dialog(currentExport, mViewport->meshRenderingAvailable(),
      mViewport->sourceHasGaussianAttributes(), protectedPaths, this, savedTextLayer);
  if(!layers.isEmpty())dialog.setCollectionScopes(selectedSources,visibleSources,mViewport->exportableModelAvailable());
  if (dialog.exec() != QDialog::Accepted) return false;
  collection.scope=dialog.exportScope();
  const bool multiple=collection.scope!=QStringLiteral("current");
  bool needsRecovery=false;
  if(multiple) {
    collection.directory=dialog.collectionDirectory();
    collection.format=dialog.collectionFormat();
    for(const auto &layer:layers) {
      if(!(collection.scope==QStringLiteral("visible")?layer.visible:selectedIds.contains(layer.id)))continue;
      collection.layers.append(layer);
      const QFileInfo sidecar(cameraScaleMetadataPath(layer.model.sourcePath));
      needsRecovery|=sidecar.exists()||sidecar.isSymLink();
    }
  }
  auto options = dialog.options();
  options.surveyWorkerLanguage=AppLanguage::current();
  if (multiple?needsRecovery:!options.cameraCoordinateRecovery.isEmpty()) {
    const QString root = BackendLocator::findRepositoryRoot(
        QCoreApplication::applicationDirPath(), qEnvironmentVariable("GSW_BACKEND_ROOT"));
    options.recoveryRepositoryRoot = root;
    options.recoveryPythonPath = findTrainingPython(root);
    collection.recoveryRepositoryRoot=root;collection.recoveryPythonPath=options.recoveryPythonPath;
  }
  std::atomic_bool cancelled{false};
  std::atomic_int percent{0};
  options.progress = [&](int value) { percent.store(value); return cancelled.load(); };
  collection.progress=options.progress;
  QSemaphore reply;
  ModelExportProgress progress(this);
  AppLanguage::bind(&progress, "windowTitle", AppLanguage::source("导出模型"));
  AppLanguage::bind(&progress, "labelText", multiple?AppLanguage::source("正在导出模型集合…"):AppLanguage::source("正在导出完整模型数据..."));
  progress.setRange(0, 100); progress.setMinimumDuration(0);
  progress.setWindowModality(Qt::ApplicationModal);
  progress.setAutoClose(false); progress.setAutoReset(false);
  QFutureWatcher<ModelExportResult> watcher;
  QEventLoop loop;
  QTimer timer;
  connect(&timer, &QTimer::timeout, &progress, [&] { progress.setValue(percent.load()); });
  connect(&progress, &QProgressDialog::canceled, &progress, [&] { cancelled.store(true); });
  connect(&watcher, &QFutureWatcher<ModelExportResult>::finished, &loop, &QEventLoop::quit);
  // For direct GLB and textured OBJ/PLY, let the GUI retire the cancel
  // controls before the worker publishes the main file.
  auto beginCommit = [&] {
    if (cancelled.load()) return false;
    if (!QMetaObject::invokeMethod(&progress, [&] {
          if (progress.wasCanceled()) cancelled.store(true);
          if (!cancelled.load()) progress.beginCommit(options.format);
          reply.release();
        }, Qt::QueuedConnection)) return false;
    reply.acquire();
    return !cancelled.load();
  };
  watcher.setFuture(QtConcurrent::run([multiple,options,collection,beginCommit] {
    return multiple ? exportModelCollection(collection) : exportModelFile(options, beginCommit);
  }));
  timer.start(80); progress.show();
  if (!watcher.isFinished()) loop.exec();
  // Application shutdown can end the nested loop before the queued reply.
  if (!watcher.isFinished() && !multiple &&
      (options.format == ModelExportFormat::Glb || options.format == ModelExportFormat::Obj ||
       options.format == ModelExportFormat::Ply)) {
    cancelled.store(true);
    reply.release();
  }
  timer.stop();
  // A last 0% sample can schedule a delayed show over the error dialog.
  if (!multiple && (options.format == ModelExportFormat::Obj || options.format == ModelExportFormat::Ply))
    progress.reset();
  progress.hide();
  const auto result = watcher.result();
  if (result.cancelled) {
    statusBar()->showMessage(QCoreApplication::translate("Workbench", "模型导出已取消，原有文件保持不变。"), 5000);
    return false;
  }
  if (!result.success) { showError(QCoreApplication::translate("Workbench", "无法导出模型"), result.error); return false; }
  if(multiple) {
    QSettings().setValue(QStringLiteral("export/collectionParent"),QFileInfo(collection.directory).absolutePath());
    appendTaskEvent(QCoreApplication::translate("Workbench","已导出 %1 个模型至：%2")
        .arg(collection.layers.size()).arg(QDir::toNativeSeparators(collection.directory)));
  } else appendTaskEvent(QCoreApplication::translate("Workbench", "模型已导出：%1").arg(QDir::toNativeSeparators(options.destinationPath)));
  statusBar()->showMessage(QCoreApplication::translate("Workbench", "模型导出完成"), 5000);
  return true;
}

bool MainWindow::exportCroppedScene() {
  if (!ensureProjectRecoveryReady()) {
    return false;
  }
  const QString sourcePath = mWorkspace.scenePath();
  if (sourcePath.isEmpty()) {
    return false;
  }
  const QFileInfo sourceInfo(sourcePath);
  QString target = QDir(sourceInfo.absolutePath())
                       .filePath(sourceInfo.completeBaseName() +
                                 QStringLiteral("-cropped.ply"));
  target = QFileDialog::getSaveFileName(
      this, QCoreApplication::translate("Workbench", "裁剪另存为"), target,
      QCoreApplication::translate("Workbench", "PLY Scene (*.ply);;All files (*.*)"));
  if (target.isEmpty()) {
    return false;
  }
  if (!target.endsWith(QStringLiteral(".ply"), Qt::CaseInsensitive)) {
    target += QStringLiteral(".ply");
  }

  QApplication::setOverrideCursor(Qt::WaitCursor);
  QString error;
  const bool saved = mViewport->saveCroppedScene(target, &error);
  QApplication::restoreOverrideCursor();
  if (!saved) {
    showError(QCoreApplication::translate("Workbench", "无法导出裁剪场景"), error);
    return false;
  }
  appendTaskEvent(QCoreApplication::translate("Workbench", "裁剪场景已导出：%1")
                      .arg(QDir::toNativeSeparators(target)));
  statusBar()->showMessage(QCoreApplication::translate("Workbench", "裁剪场景已导出"), 5000);
  return true;
}

bool MainWindow::exportCoordinateReport() {
  const SceneCoordinateInfo &coordinates = mViewport->sceneCoordinates();
  const QString sourcePath = mViewport->scenePath();
  if (!coordinates.valid || sourcePath.isEmpty()) {
    return false;
  }
  const QFileInfo sourceInfo(sourcePath);
  QString target = sourceInfo.dir().filePath(
      sourceInfo.completeBaseName() + QStringLiteral("-coordinates.json"));
  target = QFileDialog::getSaveFileName(
      this, QCoreApplication::translate("Workbench", "导出坐标与尺寸报告"), target,
      QCoreApplication::translate("Workbench", "JSON 坐标报告 (*.json);;CSV 坐标报告 (*.csv)"));
  if (target.isEmpty()) {
    return false;
  }
  const QString suffix = QFileInfo(target).suffix();
  if (suffix.compare(QStringLiteral("json"), Qt::CaseInsensitive) != 0 &&
      suffix.compare(QStringLiteral("csv"), Qt::CaseInsensitive) != 0) {
    target += QStringLiteral(".json");
  }

  QString error;
  const QString planeMode =
      mViewport->referencePlaneMode() ==
              NativeViewport::ReferencePlaneMode::ModelBase
          ? QStringLiteral("modelBase")
          : QStringLiteral("worldZero");
  if (!writeSceneCoordinateReport(
          target, sourcePath, coordinates,
          mViewport->referencePlaneElevation() / mViewport->sourceToSceneUnitScale(),
          planeMode, &error)) {
    showError(QCoreApplication::translate("Workbench", "无法导出坐标报告"), error);
    return false;
  }
  appendTaskEvent(QCoreApplication::translate("Workbench", "坐标与尺寸报告已导出：%1")
                      .arg(QDir::toNativeSeparators(target)));
  statusBar()->showMessage(QCoreApplication::translate("Workbench", "坐标与尺寸报告已导出"), 5000);
  return true;
}

bool MainWindow::ensureProjectRecoveryReady() {
  if (!mRecoveryBlocked) {
    return true;
  }
  QMessageBox::warning(
      this, QCoreApplication::translate("Workbench", "导入恢复待处理"),
      QCoreApplication::translate("Workbench", "工程中的未完成导入事务尚未安全恢复，因此保存、导入、重建、训练和"
          "场景编辑暂时禁用。请修复 Python/worker 环境后重新打开工程。"));
  return false;
}

bool MainWindow::recoverDatasetImport(const PendingDatasetImport &pending,
                                      QString *errorMessage, bool *committed,
                                      QStringList *committedPaths) {
  if (errorMessage != nullptr) {
    errorMessage->clear();
  }
  if (committed != nullptr) {
    *committed = false;
  }
  if (committedPaths != nullptr) {
    committedPaths->clear();
  }

  QProcess recovery;
  recovery.setProcessChannelMode(QProcess::MergedChannels);
  recovery.setWorkingDirectory(pending.workingDirectory);
  const auto pythonEnvironment = pythonProcessEnvironment(pending.python);
  if (!pythonEnvironment.ready()) {
    if (errorMessage) *errorMessage = runtimeComponentEnvironmentError(pythonEnvironment);
    return false;
  }
  recovery.setProcessEnvironment(pythonEnvironment.environment);
  recovery.start(pending.python,
                 {pending.workerScript, QStringLiteral("--task"),
                  pending.recoveryTask, QStringLiteral("--config"),
                  pending.configurationPath},
                 QIODevice::ReadOnly);
  if (!recovery.waitForStarted(5000)) {
    if (errorMessage != nullptr) {
      *errorMessage = QCoreApplication::translate("Workbench", "无法启动导入恢复进程：%1")
                          .arg(recovery.errorString());
    }
    return false;
  }
  if (!recovery.waitForFinished(30000)) {
    recovery.kill();
    recovery.waitForFinished(2000);
    if (errorMessage != nullptr) {
      *errorMessage = QCoreApplication::translate("Workbench", "导入恢复超时；另一个软件实例可能仍在处理同名数据集。");
    }
    return false;
  }

  const QString output = QString::fromUtf8(recovery.readAllStandardOutput());
  if (!output.trimmed().isEmpty()) {
    appendLog(output.endsWith(QLatin1Char('\n')) ? output
                                                 : output + QLatin1Char('\n'));
  }
  if (recovery.exitStatus() == QProcess::NormalExit &&
      recovery.exitCode() == 0) {
    static const QString recoveryPrefix = QStringLiteral("[worker-recovery]");
    bool receivedRecoveryReport = false;
    const QStringList lines = output.split(
        QRegularExpression(QStringLiteral("[\\r\\n]+")), Qt::SkipEmptyParts);
    for (const QString &rawLine : lines) {
      const QString line = rawLine.trimmed();
      if (!line.startsWith(recoveryPrefix)) {
        continue;
      }
      QJsonParseError parseError;
      const QJsonDocument event = QJsonDocument::fromJson(
          line.mid(recoveryPrefix.size()).trimmed().toUtf8(), &parseError);
      if (parseError.error == QJsonParseError::NoError && event.isObject() &&
          event.object().value(QStringLiteral("version")).toInt() == 1 &&
          event.object().value(QStringLiteral("committed")).isBool()) {
        const QJsonObject recoveryReport = event.object();
        receivedRecoveryReport = true;
        if (committed != nullptr) {
          *committed =
              recoveryReport.value(QStringLiteral("committed")).toBool();
        }
        if (committedPaths != nullptr &&
            recoveryReport.value(QStringLiteral("committedPaths")).isArray()) {
          for (const QJsonValue &value :
               recoveryReport.value(QStringLiteral("committedPaths"))
                   .toArray()) {
            if (value.isString() && !value.toString().trimmed().isEmpty()) {
              committedPaths->append(comparablePath(value.toString()));
            }
          }
          committedPaths->removeDuplicates();
        }
      }
    }
    if (receivedRecoveryReport) {
      return true;
    }
    if (errorMessage != nullptr) {
      *errorMessage = QCoreApplication::translate("Workbench", "导入恢复进程已退出，但未返回有效的事务状"
                                     "态报告；worker 版本可能不兼容。");
    }
    return false;
  }

  if (errorMessage != nullptr) {
    const QString detail = output.trimmed();
    *errorMessage = detail.isEmpty()
                        ? QCoreApplication::translate("Workbench", "导入恢复失败，退出码 %1。")
                              .arg(recovery.exitCode())
                        : QCoreApplication::translate("Workbench", "导入恢复失败：%1").arg(detail);
  }
  return false;
}

bool MainWindow::recoverInterruptedProjectImports(QString *errorMessage) {
  if (errorMessage != nullptr) {
    errorMessage->clear();
  }

  const QString projectRoot = comparablePath(mWorkspace.rootPath());
  const QString datasetRoot =
      QDir(projectRoot).filePath(QStringLiteral("datasets"));
  if (!hasImportRecoveryArtifacts(datasetRoot)) {
    return true;
  }

  const QString repositoryRoot = BackendLocator::findRepositoryRoot(
      QCoreApplication::applicationDirPath(),
      qEnvironmentVariable("GSW_BACKEND_ROOT"));
  const QString workerScript =
      QDir(repositoryRoot)
          .filePath(QStringLiteral("native/worker/gsw_worker.py"));
  const QString python = findTrainingPython(repositoryRoot);
  if (repositoryRoot.isEmpty() || !QFileInfo::exists(workerScript) ||
      python.isEmpty()) {
    if (errorMessage != nullptr) {
      *errorMessage =
          QCoreApplication::translate("Workbench", "检测到未完成的导入事务。\n\n") +
          backendUnavailableMessage(repositoryRoot, workerScript, python);
    }
    return false;
  }

  QTemporaryFile configuration(
      QDir(QDir::tempPath())
          .filePath(QStringLiteral("gsw-project-recovery-XXXXXX.json")));
  configuration.setAutoRemove(true);
  if (!configuration.open()) {
    if (errorMessage != nullptr) {
      *errorMessage = QCoreApplication::translate("Workbench", "无法创建工程导入恢复配置：%1")
                          .arg(configuration.errorString());
    }
    return false;
  }

  QJsonObject workerConfig;
  workerConfig.insert(QStringLiteral("task"),
                      QStringLiteral("import-project-recovery"));
  workerConfig.insert(QStringLiteral("projectRoot"), projectRoot);
  workerConfig.insert(QStringLiteral("datasetRoot"),
                      QDir::cleanPath(datasetRoot));
  const QByteArray payload =
      QJsonDocument(workerConfig).toJson(QJsonDocument::Compact);
  if (configuration.write(payload) != payload.size() ||
      !configuration.flush()) {
    if (errorMessage != nullptr) {
      *errorMessage = QCoreApplication::translate("Workbench", "无法写入工程导入恢复配置：%1")
                          .arg(configuration.errorString());
    }
    return false;
  }
  configuration.close();

  const PendingDatasetImport pending{QCoreApplication::translate("Workbench", "工程导入事务恢复"),
                                     datasetRoot,
                                     projectRoot,
                                     configuration.fileName(),
                                     python,
                                     workerScript,
                                     repositoryRoot,
                                     QStringLiteral("import-project-recovery")};
  bool committed = false;
  QStringList committedPaths;
  if (!recoverDatasetImport(pending, errorMessage, &committed,
                            &committedPaths)) {
    return false;
  }

  if (!mWorkspace.projectFilePath().isEmpty()) {
    QString reloadError;
    if (!mWorkspace.reloadWorkingState(&reloadError)) {
      if (errorMessage != nullptr) {
        *errorMessage = QCoreApplication::translate("Workbench", "导入事务已恢复，但无法重新载入工程：%1")
                            .arg(reloadError);
      }
      return false;
    }
    mResumeBatchPlan.clear();
  }

  if (committed && committedPaths.isEmpty()) {
    appendTaskEvent(QCoreApplication::translate("Workbench", "检测到已提交的数据集，但恢复报告未包含路径"
                                   "；请使用“关联已有数据集”确认结果。"));
  } else if (committedPaths.size() == 1) {
    const QString recoveredDataset =
        comparablePath(committedPaths.constFirst());
    const QFileInfo recoveredInfo(recoveredDataset);
    const bool trustedLocation =
        recoveredInfo.isDir() &&
        pathsReferToSameLocation(recoveredInfo.absolutePath(), datasetRoot);
    const qint64 imageCount =
        trustedLocation
            ? WorkspaceDocument::countDatasetImages(recoveredDataset)
            : 0;
    QString attachError;
    if (trustedLocation && imageCount > 0 &&
        mWorkspace.setDatasetPath(recoveredDataset, &attachError)) {
      QString saveError;
      if (!mWorkspace.projectFilePath().isEmpty() &&
          !mWorkspace.saveManifest({}, &saveError)) {
        appendTaskEvent(
            QCoreApplication::translate("Workbench", "已恢复并关联数据集，但工程自动保存失败：%1")
                .arg(saveError));
      }
      appendTaskEvent(
          QCoreApplication::translate("Workbench", "已自动关联崩溃前完成提交的数据集：%1（%2 张图像）")
              .arg(QDir::toNativeSeparators(recoveredDataset), QString::number(imageCount)));
    } else {
      appendTaskEvent(
          QCoreApplication::translate("Workbench", "已保留提交完成的数据集，但无法自动关联：%1%2")
              .arg(QDir::toNativeSeparators(recoveredDataset),
                   attachError.isEmpty()
                       ? QString()
                       : QStringLiteral("（%1）").arg(attachError)));
    }
  } else if (committedPaths.size() > 1) {
    appendTaskEvent(QCoreApplication::translate("Workbench", "已恢复 %1 "
                                   "个提交完成的数据集；为避免误选，请使用“关联"
                                   "已有数据集”选择当前数据集。")
                        .arg(committedPaths.size()));
  }
  appendTaskEvent(
      QCoreApplication::translate("Workbench", "已恢复工程中断的导入事务，并重新载入数据集状态。"));
  return true;
}

void MainWindow::newProject() {
  if (mProcessSupervisor.isRunning()) {
    QMessageBox::information(
        this, QCoreApplication::translate("Workbench", "任务仍在运行"),
        QCoreApplication::translate("Workbench", "请先停止或等待当前任务结束，再新建工程。"));
    return;
  }
  if (!confirmDiscardChanges()) {
    return;
  }
  QString error;
  if (!beginUntitledProject(QCoreApplication::translate("Workbench", "未命名工程"), &error)) {
    showError(QCoreApplication::translate("Workbench", "无法创建工程"), error);
    return;
  }
  updateWorkspaceUi();
  appendTaskEvent(
      QCoreApplication::translate("Workbench", "已新建未命名工程；无需预先选择目录，可在任意阶段保存。"));
}

bool MainWindow::ensureProjectForDataAction(const QString &actionName) {
  if (mWorkspace.hasProject()) {
    return true;
  }

  QString error;
  if (!beginUntitledProject(QCoreApplication::translate("Workbench", "未命名工程"), &error)) {
    showError(QCoreApplication::translate("Workbench", "无法准备%1").arg(actionName), error);
    return false;
  }
  updateWorkspaceUi();
  return true;
}

void MainWindow::importDataset() {
  if (!ensureProjectRecoveryReady()) {
    return;
  }
  if (mProcessSupervisor.isRunning()) {
    QMessageBox::information(
        this, QCoreApplication::translate("Workbench", "任务繁忙"),
        QCoreApplication::translate("Workbench", "请等待当前任务结束后再导入媒体。"));
    return;
  }

  QStringList sourcePaths =
      qApp->property("gswInitialMediaSources").toStringList();
  if (!sourcePaths.isEmpty()) {
    qApp->setProperty("gswInitialMediaSources", QStringList{});
  } else {
    sourcePaths = QFileDialog::getOpenFileNames(
        this, QCoreApplication::translate("Workbench", "添加照片或视频"), mWorkspace.rootPath(),
        QCoreApplication::translate("Workbench", "照片与视频 (*.jpg *.jpeg *.png *.bmp *.tif *.tiff "
                       "*.webp *.mp4 *.mov *.avi *.mkv *.webm *.m4v);;"
                       "照片 (*.jpg *.jpeg *.png *.bmp *.tif *.tiff *.webp);;"
                       "视频 (*.mp4 *.mov *.avi *.mkv *.webm *.m4v)"));
  }
  if (!sourcePaths.isEmpty()) {
    importDatasetSources(sourcePaths);
  }
}

void MainWindow::importDatasetDirectory() {
  if (!ensureProjectRecoveryReady()) {
    return;
  }
  if (mProcessSupervisor.isRunning()) {
    QMessageBox::information(
        this, QCoreApplication::translate("Workbench", "任务繁忙"),
        QCoreApplication::translate("Workbench", "请等待当前任务结束后再导入媒体。"));
    return;
  }

  const QString sourcePath = QFileDialog::getExistingDirectory(
      this, QCoreApplication::translate("Workbench", "添加包含照片或视频的目录"), mWorkspace.rootPath(),
      QFileDialog::ShowDirsOnly);
  if (!sourcePath.isEmpty()) {
    importDatasetSources({sourcePath});
  }
}

void MainWindow::importCameraDataset() {
  importDatasetSources({}, {{QStringLiteral("adapter"), QStringLiteral("auto")},
                            {QStringLiteral("posePolicy"), QStringLiteral("locked")}});
}

void MainWindow::importDatasetSources(const QStringList &sourcePaths, const QJsonObject &cameraInput) {
  if ((sourcePaths.isEmpty() && cameraInput.isEmpty()) || !ensureProjectRecoveryReady() ||
      mProcessSupervisor.isRunning()) {
    return;
  }

  QString error;
  if (!ensureProjectForDataAction(cameraInput.isEmpty()
          ? QCoreApplication::translate("Workbench", "添加照片与视频")
          : QCoreApplication::translate("Workbench", "导入已知相机数据集"))) {
    return;
  }

  const QFileInfo firstSource(sourcePaths.isEmpty() ? mWorkspace.rootPath() : sourcePaths.constFirst());
  const QString initialDirectory = firstSource.isDir()
                                       ? firstSource.absoluteFilePath()
                                       : firstSource.absolutePath();
  DatasetImportDialog dialog(
      initialDirectory, cameraInput.isEmpty() ? suggestedMediaSceneName(sourcePaths)
          : QCoreApplication::translate("Workbench", "已知相机数据集"), sourcePaths,
      mWorkspace.rootPath(), mWorkspace.isUntitled(), this);
  if (!cameraInput.isEmpty()) dialog.setCameraInput(cameraInput);
  if (dialog.exec() != QDialog::Accepted) {
    return;
  }

  const std::optional<DatasetImportPlan> &validatedPlan =
      dialog.validatedPlan();
  if (!validatedPlan.has_value()) {
    showError(QCoreApplication::translate("Workbench", "无法准备媒体导入"),
              QCoreApplication::translate("Workbench", "导入对话框未生成有效的媒体计划。"));
    return;
  }
  const DatasetImportPlan &plan = *validatedPlan;
  const DatasetImportRequest request = dialog.request();

  const QString root = BackendLocator::findRepositoryRoot(
      QCoreApplication::applicationDirPath(),
      qEnvironmentVariable("GSW_BACKEND_ROOT"));
  const QString workerScript =
      QDir(root).filePath(QStringLiteral("native/worker/gsw_worker.py"));
  const QString python = findTrainingPython(root);
  if (root.isEmpty() || !QFileInfo::exists(workerScript) || python.isEmpty()) {
    showError(QCoreApplication::translate("Workbench", "导入后端不可用"),
              backendUnavailableMessage(root, workerScript, python));
    return;
  }

  const auto pythonEnvironment = pythonProcessEnvironment(python);
  if (!pythonEnvironment.ready()) {
    showError(QCoreApplication::translate("Workbench", "Python 运行环境不可用"), runtimeComponentEnvironmentError(pythonEnvironment));
    return;
  }
  statusBar()->showMessage(QCoreApplication::translate("Workbench", "正在预检媒体导入环境…"));
  QApplication::setOverrideCursor(Qt::WaitCursor);
  const ImportEnvironmentProbeResult preflight = ImportEnvironmentProbe::run(
      python, root, plan.videoCount() > 0, pythonEnvironment.environment);
  QApplication::restoreOverrideCursor();
  statusBar()->clearMessage();
  if (!preflight.ready) {
    showError(QCoreApplication::translate("Workbench", "媒体导入环境不可用"),
              QCoreApplication::translate("Workbench", "所选 Python：%1\n\n%2")
                  .arg(preflight.python, preflight.errorMessage));
    return;
  }
  appendTaskEvent(
      preflight.videoBackend.isEmpty()
          ? QCoreApplication::translate("Workbench", "媒体导入环境预检通过：%1").arg(preflight.python)
          : QCoreApplication::translate("Workbench", "媒体导入环境预检通过：%1（视频后端：%2）")
                .arg(preflight.python, preflight.videoBackend));

  const QString activeProjectRoot = comparablePath(mWorkspace.rootPath());
  const QString datasetRoot =
      QDir(activeProjectRoot).filePath(QStringLiteral("datasets"));
  const QString managedDatasetPath = plan.managedDatasetPath(datasetRoot);
  const QString jobsDirectory =
      QDir(activeProjectRoot).filePath(QStringLiteral(".gsw/jobs"));
  const QString configurationPath =
      QDir(jobsDirectory)
          .filePath(
              QStringLiteral("import-%1.json")
                  .arg(QUuid::createUuid().toString(QUuid::WithoutBraces)));
  if (!plan.writeWorkerConfiguration(configurationPath, root, datasetRoot,
                                     &error)) {
    showError(QCoreApplication::translate("Workbench", "无法保存导入任务"), error);
    return;
  }

  const qsizetype mediaCount = plan.imageCount() + plan.videoCount();
  const QString taskName = plan.hasCameraInput()
      ? QCoreApplication::translate("Workbench", "相机数据集导入 | %1").arg(plan.sceneName())
      : QCoreApplication::translate("Workbench", "媒体导入 | %1 | %2 项")
                               .arg(plan.sceneName(), QString::number(mediaCount));
  const PendingDatasetImport pending{taskName,
                                     managedDatasetPath,
                                     activeProjectRoot,
                                     configurationPath,
                                     python,
                                     workerScript,
                                     root,
                                     QStringLiteral("import-recovery")};

  statusBar()->showMessage(QCoreApplication::translate("Workbench", "正在检查上次导入事务…"));
  QApplication::setOverrideCursor(Qt::WaitCursor);
  const bool recovered = recoverDatasetImport(pending, &error);
  QApplication::restoreOverrideCursor();
  statusBar()->clearMessage();
  if (!recovered) {
    showError(QCoreApplication::translate("Workbench", "无法恢复导入事务"), error);
    return;
  }

  if (QFileInfo::exists(managedDatasetPath) && !request.overwrite) {
    QFile::remove(configurationPath);
    QMessageBox::information(
        this, QCoreApplication::translate("Workbench", "数据集已存在"),
        QCoreApplication::translate("Workbench", "目标数据集已存在：\n%1\n\n请启用“覆盖同名托管数据集”后重试。")
            .arg(QDir::toNativeSeparators(managedDatasetPath)));
    return;
  }
  if (QFileInfo::exists(managedDatasetPath) && request.overwrite) {
    const QMessageBox::StandardButton answer = QMessageBox::warning(
        this, QCoreApplication::translate("Workbench", "确认覆盖托管数据集"),
        QCoreApplication::translate("Workbench", "导入成功后将分阶段替换以下数据集；最终提交前的失败或中"
                       "断会恢复旧数据，"
                       "提交完成后会保留新数据：\n%1")
            .arg(QDir::toNativeSeparators(managedDatasetPath)),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) {
      QFile::remove(configurationPath);
      return;
    }
  }

  mPendingDatasetImport = pending;
  const bool started = mProcessSupervisor.start(
      taskName, python,
      {workerScript, QStringLiteral("--task"), QStringLiteral("import"),
       QStringLiteral("--config"), configurationPath},
      root, pythonEnvironment.environment, false);
  if (!started) {
    mPendingDatasetImport.reset();
    QFile::remove(configurationPath);
    QMessageBox::information(this, QCoreApplication::translate("Workbench", "任务繁忙"),
                             QCoreApplication::translate("Workbench", "请等待当前任务结束后再试。"));
    return;
  }

  appendTaskEvent(QCoreApplication::translate("Workbench", "导入配置已保存：%1")
                      .arg(QDir::toNativeSeparators(configurationPath)));
}

void MainWindow::attachExistingDataset() {
  if (!ensureProjectRecoveryReady()) {
    return;
  }
  if (!ensureProjectForDataAction(QCoreApplication::translate("Workbench", "关联已有数据集"))) {
    return;
  }
  if (mProcessSupervisor.isRunning()) {
    QMessageBox::information(
        this, QCoreApplication::translate("Workbench", "任务繁忙"),
        QCoreApplication::translate("Workbench", "请等待当前任务结束后再关联数据集。"));
    return;
  }

  const QString initialDirectory = mWorkspace.datasetPath().isEmpty()
                                       ? mWorkspace.rootPath()
                                       : mWorkspace.datasetPath();
  const QString directory = QFileDialog::getExistingDirectory(
      this, QCoreApplication::translate("Workbench", "关联已有图像 / COLMAP 数据集"), initialDirectory,
      QFileDialog::ShowDirsOnly);
  if (directory.isEmpty()) {
    return;
  }

  const qint64 imageCount = WorkspaceDocument::countDatasetImages(directory);
  if (imageCount <= 0) {
    showError(QCoreApplication::translate("Workbench", "数据集没有可用图像"),
              QCoreApplication::translate("Workbench", "未在所选目录或其 images/input 子目录中找到支持的图像。"));
    return;
  }

  QString error;
  if (!mWorkspace.setDatasetPath(directory, &error)) {
    showError(QCoreApplication::translate("Workbench", "无法关联数据集"), error);
    return;
  }
  appendTaskEvent(
      QCoreApplication::translate("Workbench", "已关联现有数据集：%1（%2 张图像，原目录与 COLMAP 数据保持不变）")
          .arg(QDir::toNativeSeparators(directory), QString::number(imageCount)));
}

void MainWindow::importScene() {
  if (!ensureProjectRecoveryReady()) {
    return;
  }
  if (!ensureProjectForDataAction(QCoreApplication::translate("Workbench", "导入模型"))) {
    return;
  }
  const QString filePath = chooseModelFile(this,mWorkspace.rootPath());
  if (filePath.isEmpty()) {
    return;
  }
  importSceneFile(filePath);
}

bool MainWindow::importSceneFile(const QString &filePath) {
  return importSceneFile(filePath, SceneImportMode::Ask);
}

bool MainWindow::importSceneFile(const QString &filePath, const SceneImportMode mode, const bool forceTextMapping) {
  if (mPointImportActive || mProcessSupervisor.isRunning()) {
    statusBar()->showMessage(QCoreApplication::translate("Workbench", "请先等待当前任务或导入操作结束，再拖入文件。"), 8000);
    return false;
  }
  if (filePath.isEmpty() || !ensureProjectRecoveryReady() ||
      !ensureProjectForDataAction(QCoreApplication::translate("Workbench", "导入模型"))) return false;
  bool append = mode == SceneImportMode::Append;
  if (mode == SceneImportMode::Ask && !mWorkspace.sceneObjects().isEmpty()) {
    QMessageBox choice(QMessageBox::Question, QString(), QString(),
                       QMessageBox::NoButton, this);
    choice.setObjectName(QStringLiteral("sceneImportChoiceDialog"));
    choice.setTextFormat(Qt::PlainText);
    AppLanguage::bind(&choice, "windowTitle", AppLanguage::source("选择导入方式"));
    const qsizetype objectCount = mWorkspace.sceneObjects().size();
    const QString currentFileName = QFileInfo(mWorkspace.scenePath()).fileName();
    const auto updateChoiceText = [&choice, objectCount, currentFileName]() {
      choice.setText(
          QCoreApplication::translate("Workbench", "场景中已有 %1 个对象。\n\n"
                         "同时导入：保留现有对象，在同一场景中加入新数据。\n"
                         "覆盖当前：仅替换当前对象“%2”，其他对象不变。\n\n"
                         "两种方式都不会删除或改写原始文件。")
              .arg(objectCount).arg(currentFileName));
    };
    AppLanguage::onChanged(&choice, updateChoiceText);
    updateChoiceText();
    AppLanguage::bind(&choice, "informativeText", AppLanguage::source(
        "同时导入保留源坐标；仅换算已声明的单位，不自动居中、缩放配准或转换 CRS。未知单位或不同坐标系的模型可能无法重合。"));
    auto *add = AppLanguage::text(choice.addButton(QString(), QMessageBox::AcceptRole),
                                  AppLanguage::source("同时导入"));
    auto *replace = AppLanguage::text(choice.addButton(QString(), QMessageBox::DestructiveRole),
                                      AppLanguage::source("覆盖当前"));
    auto *cancel = choice.addButton(QMessageBox::Cancel);
    add->setObjectName(QStringLiteral("appendSceneButton"));
    replace->setObjectName(QStringLiteral("replaceSceneButton"));
    cancel->setObjectName(QStringLiteral("cancelSceneImportButton"));
    choice.setDefaultButton(add);
    choice.setEscapeButton(cancel);
    choice.exec();
    if (choice.clickedButton() != add && choice.clickedButton() != replace) return false;
    append = choice.clickedButton() == add;
  }
  if(QFileInfo(filePath).suffix().compare(QStringLiteral("e57"),Qt::CaseInsensitive)==0)
    return importE57File(filePath,append);
  const QString textSuffix=QFileInfo(filePath).suffix().toLower();
  if (textSuffix==QLatin1String("ptx")) {
    QScopedValueRollback<bool> busy(mPointImportActive,true);
    const auto status=importCyclonePtx(this,mWorkspace,filePath,append,[&] {
      if (mProcessSupervisor.isRunning() || (!append && !confirmDiscardSceneEdits())) return PtxAdoption::Cancel;
      return append && mViewport->hasUnsavedSceneEdits() ? PtxAdoption::KeepActive : PtxAdoption::Activate;
    });
    if (!status.error.isEmpty()) showError(QCoreApplication::translate("Workbench","无法导入 PTX"),status.error);
    if (!status.stations) return false;
    appendTaskEvent(QCoreApplication::translate("Workbench","已导入 %1 个 PTX 扫描站。单位为米，坐标参考系未知。").arg(status.stations));
    return true;
  }
  if(textSuffix==QLatin1String("las")||textSuffix==QLatin1String("laz"))return importLasFile(filePath,append);
  if(textSuffix==QLatin1String("xyz")||textSuffix==QLatin1String("csv"))return importTextPointFile(filePath,append,forceTextMapping);
  QString scenePath = filePath;
  // Both splat delivery formats are read-only inputs, not training checkpoints. Decode a
  // private project-owned working copy; save-as/recovery already migrate this root.
  std::unique_ptr<QTemporaryDir> workingDirectory;
  const auto suffix=QFileInfo(filePath).suffix().toLower();
  const bool glb=suffix==QLatin1String("glb");
  QString originalSha;
  if (glb || suffix==QLatin1String("spz")) {
    workingDirectory = std::make_unique<QTemporaryDir>(QDir(mWorkspace.rootPath()).filePath(suffix+QStringLiteral("-import-XXXXXX")));
    if (!workingDirectory->isValid()) {
      showError(QCoreApplication::translate("Workbench", "无法导入场景"),
          QCoreApplication::translate("Workbench", "Unable to create export files in the selected directory.")); return false;
    }
    scenePath = QDir(workingDirectory->path()).filePath(QFileInfo(filePath).completeBaseName() + QStringLiteral(".ply"));
    std::atomic_bool cancelled{false}; std::atomic_int percent{0};
    QProgressDialog progress(this);
    progress.setObjectName(glb?QStringLiteral("gaussianGlbImportProgress"):QStringLiteral("spzImportProgress"));
    AppLanguage::bind(&progress, "windowTitle", glb?AppLanguage::source("导入高斯 GLB"):AppLanguage::source("导入 SPZ 高斯"));
    AppLanguage::bind(&progress, "labelText", glb?AppLanguage::source("正在读取高斯 GLB 并计算原件摘要。工程保存 PLY 工作副本，请单独保存原始 GLB。"):AppLanguage::source("正在解码 SPZ 为工程内 PLY 工作副本；原文件保持不变。取消将在当前解码阶段结束后生效。"));
    progress.setRange(0, 100); progress.setMinimumDuration(0);
    progress.setWindowModality(Qt::ApplicationModal);
    progress.setAutoClose(false); progress.setAutoReset(false);
    QFutureWatcher<ModelExportResult> watcher;
    QEventLoop loop; QTimer timer;
    connect(&timer, &QTimer::timeout, &progress, [&] { progress.setValue(percent.load()); });
    connect(&progress, &QProgressDialog::canceled, &progress, [&] { cancelled.store(true); });
    connect(&watcher, &QFutureWatcher<ModelExportResult>::finished, &loop, &QEventLoop::quit);
    watcher.setFuture(QtConcurrent::run([&] {
      const auto update=[&](int p) { percent.store(p); return cancelled.load(); };
      if (!glb) return importSpzToPly(filePath, scenePath, update);
      const QFileInfo before(filePath);
      const auto bytes = before.size();
      const auto modified = before.lastModified();
      auto result = importGaussianGlbToPly(filePath, scenePath, [&](int p) { return update(p * 9 / 10); });
      if (!result.success || bytes <= 0) return result;
      // The decoder seeks through selected accessors. Hash the entire original,
      // including padding, in bounded blocks. Never report a partial digest.
      QFile source(filePath);
      if (!source.open(QIODevice::ReadOnly) || source.size() != bytes) return result;
      QCryptographicHash hash(QCryptographicHash::Sha256);
      while (source.pos() < bytes) {
        if (update(90 + int(9 * source.pos() / bytes))) {
          result.cancelled = true;
          return result;
        }
        const auto chunk = source.read(1024 * 1024);
        if (chunk.isEmpty()) return result;
        hash.addData(chunk);
      }
      const QFileInfo after(filePath);
      if (source.pos() == bytes && after.size() == bytes && after.lastModified() == modified)
        originalSha = QString::fromLatin1(hash.result().toHex());
      return result;
    }));
    timer.start(80); progress.show();
    if (!watcher.isFinished()) loop.exec();
    timer.stop(); progress.hide();
    const auto result = watcher.result();
    if (result.cancelled || (glb && cancelled.load())) return false;
    if (!result.success) { showError(QCoreApplication::translate("Workbench", "无法导入场景"), result.error); return false; }
  }
  // Use the same record boundary checks as portable Save before publishing
  // even one layer or asking to discard the user's current deletion mask.
  QString error;
  WorkspaceDocument::PreparedPly source;
  if (QFileInfo(scenePath).size() < 1024 * 1024) {
    source = WorkspaceDocument::preparePly(scenePath, &error);
  } else {
    // ASCII rows and binary lists can take a full pass. Fixed-width binary
    // clouds need only header and file-size checks, even for large scans.
    QScopedValueRollback<bool> busy(mPointImportActive, true);
    const auto root = mWorkspace.rootPath();
    QProgressDialog progress(this);
    progress.setObjectName(QStringLiteral("plyImportCheckProgress"));
    progress.setWindowModality(Qt::ApplicationModal);
    AppLanguage::bind(&progress, "labelText", AppLanguage::source("正在检查 PLY 文件中的点和面记录…"));
    progress.setRange(0, 0);
    // A busy progress bar has maximum zero. Setting value zero can reset it.
    QTimer::singleShot(350, &progress, &QProgressDialog::show);
    std::atomic_bool cancelled{false};
    connect(&progress, &QProgressDialog::canceled, &progress, [&] { cancelled.store(true); });
    QEventLoop loop;
    QFutureWatcher<WorkspaceDocument::PreparedPly> watcher;
    connect(&watcher, &QFutureWatcher<WorkspaceDocument::PreparedPly>::finished, &loop, &QEventLoop::quit);
    watcher.setFuture(QtConcurrent::run([scenePath, &error, &cancelled] {
      struct Cancelled {};
      try {
        return WorkspaceDocument::preparePly(scenePath, &error, [&] {
          if (cancelled.load()) throw Cancelled{};
        });
      } catch (const Cancelled &) {
        return WorkspaceDocument::PreparedPly{};
      }
    }));
    if (!watcher.isFinished()) loop.exec();
    source = watcher.result();
    if (cancelled || progress.wasCanceled() || root != mWorkspace.rootPath()) return false;
  }
  if (!source.valid()) {
    showError(QCoreApplication::translate("Workbench", "无法导入场景"), error);
    return false;
  }
  if (mProcessSupervisor.isRunning()) return false;
  bool discard = false;
  if (!append && !resolveSceneEdits(false, discard)) return false;
  // Keep an edited object active so the existing export/discard/cancel guard
  // still runs before any later project switch, exit or tree activation.
  const bool keepEditedSceneActive = append && mViewport->hasUnsavedSceneEdits();
  if (glb) {
    const auto origin = glbImport::record(QFileInfo(filePath).fileName(), originalSha);
    mWorkspace.setProperty(glbImport::Pending, QJsonObject{
        {"path", QDir::cleanPath(QFileInfo(scenePath).absoluteFilePath())}, {"record", origin}});
  }
  // An external file may have disappeared while the confirmation was open.
  // Discard only after the document has rechecked the pending replacement.
  const bool adopted = mWorkspace.adoptPly(source, append, !keepEditedSceneActive, &error, [&] {
    if (!discard) return true;
    mViewport->discardSceneEdits();
    return !mViewport->hasUnsavedSceneEdits();
  });
  if (glb) mWorkspace.setProperty(glbImport::Pending, {});
  if (!adopted) {
    showError(QCoreApplication::translate("Workbench", "无法导入场景"), error);
    return false;
  }
  if (workingDirectory) {
    workingDirectory->setAutoRemove(false);
    appendTaskEvent((glb ? QCoreApplication::translate("Workbench", "高斯 GLB 已解码为 PLY 工作副本 %1。原件保持不变，未嵌入此图层，请单独保存。")
                         : QCoreApplication::translate("Workbench", "SPZ 已解码为工程内 PLY 工作副本：%1；保留高斯参数，不能恢复压缩前丢失的精度。")).arg(QDir::toNativeSeparators(scenePath)));
  }
  const PlyMetadata metadata = WorkspaceDocument::inspectPly(scenePath);
  const QString sceneType =
      metadata.looksLikeGaussianSplat()
          ? QCoreApplication::translate("Workbench", "Gaussian Splat")
          : metadata.looksLikeMesh() ? QCoreApplication::translate("Workbench", "PLY 三角网格")
                                     : QCoreApplication::translate("Workbench", "PLY 点云");
  const QString faceDetail =
      metadata.looksLikeMesh()
          ? QCoreApplication::translate("Workbench", "，%1 个面").arg(metadata.faceCount)
          : QString();
  appendTaskEvent(QCoreApplication::translate("Workbench", "已读取场景元数据：%1 个顶点%2，%3")
                      .arg(metadata.vertexCount)
                      .arg(faceDetail, sceneType));
  appendTaskEvent(append ? QCoreApplication::translate("Workbench", "已同时导入：现有对象全部保留。")
                        : QCoreApplication::translate("Workbench", "已导入到当前对象槽位，源文件保持不变。"));
  return true;
}

void MainWindow::clearDatasetImport() {
  if (!ensureProjectRecoveryReady()) {
    return;
  }
  if (mProcessSupervisor.isRunning()) {
    QMessageBox::information(
        this, QCoreApplication::translate("Workbench", "任务繁忙"),
        QCoreApplication::translate("Workbench", "请等待当前任务结束后再清理数据集。"));
    return;
  }
  if (mWorkspace.hasPendingDataMigration()) {
    QMessageBox::information(
        this, QCoreApplication::translate("Workbench", "工程迁移尚未完成"),
        QCoreApplication::translate("Workbench", "请先保存工程并完成托管数据迁移，再执行清理。"));
    return;
  }

  if (mWorkspace.datasetPath().isEmpty()) {
    QMessageBox::information(this, QCoreApplication::translate("Workbench", "没有可清理的数据集"),
                             QCoreApplication::translate("Workbench", "当前工程尚未导入数据集。"));
    return;
  }

  const bool managedDataset = mWorkspace.isDatasetManaged();
  const QString message =
      managedDataset
          ? QCoreApplication::translate("Workbench", "将永久删除工程托管的数据集副本及其重建结果，但保留工程"
                "中的场景和训练输出：\n%1")
                .arg(QDir::toNativeSeparators(mWorkspace.datasetPath()))
          : QCoreApplication::translate("Workbench", "将只解除当前外部数据集关联，不修改原目录中的照片或"
                "COLMAP 文件：\n%1")
                .arg(QDir::toNativeSeparators(mWorkspace.datasetPath()));
  const QMessageBox::StandardButton answer = QMessageBox::warning(
      this, QCoreApplication::translate("Workbench", "确认清理数据集"), message,
      QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
  if (answer != QMessageBox::Yes) {
    return;
  }

  ImportCleanupResult result;
  QString error;
  QApplication::setOverrideCursor(Qt::WaitCursor);
  const bool cleared = mWorkspace.clearImportedData({}, &result, &error);
  QApplication::restoreOverrideCursor();
  if (!cleared) {
    showError(QCoreApplication::translate("Workbench", "无法清理数据集"), error);
    return;
  }

  appendTaskEvent(
      managedDataset
          ? QCoreApplication::translate("Workbench", "已清理工程托管数据集与重建数据：%1")
                .arg(QDir::toNativeSeparators(result.previousDatasetPath))
          : QCoreApplication::translate("Workbench", "已解除外部数据集关联；原目录保持不变：%1")
                .arg(QDir::toNativeSeparators(result.previousDatasetPath)));
  if (!result.cleanupPendingPath.isEmpty()) {
    appendTaskEvent(
        QCoreApplication::translate("Workbench", "数据集已从工程解除，但有待清理的托管文件：%1")
            .arg(QDir::toNativeSeparators(result.cleanupPendingPath)));
    QMessageBox::warning(
        this, QCoreApplication::translate("Workbench", "部分文件等待清理"),
        QCoreApplication::translate("Workbench", "工程关联已清除，但部分托管文件可能正被其他程序"
                       "占用。关闭占用程序后可手动删除：\n%1")
            .arg(QDir::toNativeSeparators(result.cleanupPendingPath)));
  } else {
    statusBar()->showMessage(QCoreApplication::translate("Workbench", "数据集已清理"), 5000);
  }
}

void MainWindow::clearReconstructionImport() {
  if (!ensureProjectRecoveryReady() || mProcessSupervisor.isRunning()) {
    return;
  }
  if (mWorkspace.datasetPath().isEmpty()) {
    QMessageBox::information(this, QCoreApplication::translate("Workbench", "没有数据集"),
                             QCoreApplication::translate("Workbench", "当前工程尚未导入数据集。"));
    return;
  }
  if (!mWorkspace.isDatasetManaged()) {
    QMessageBox::information(
        this, QCoreApplication::translate("Workbench", "外部重建数据保持不变"),
        QCoreApplication::translate("Workbench", "当前数据集是外部关联目录。为避免修改源文件，桌面端"
                       "不会删除其中的 COLMAP 结果。请先将其作为托管数据集"
                       "导入，再执行单独清理。"));
    return;
  }
  if (!mWorkspace.hasManagedReconstructionData()) {
    QMessageBox::information(this, QCoreApplication::translate("Workbench", "没有重建结果"),
                             QCoreApplication::translate("Workbench", "未检测到可清理的 COLMAP 数据。"));
    return;
  }
  const QMessageBox::StandardButton answer = QMessageBox::warning(
      this, QCoreApplication::translate("Workbench", "确认清理重建结果"),
      QCoreApplication::translate("Workbench", "将删除 sparse、distorted、stereo、数据库和对齐缓存，"
                     "但保留导入照片、数据集关联与当前场景。\n%1")
          .arg(QDir::toNativeSeparators(mWorkspace.datasetPath())),
      QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
  if (answer != QMessageBox::Yes) {
    return;
  }

  ReconstructionCleanupResult result;
  QString error;
  QApplication::setOverrideCursor(Qt::WaitCursor);
  const bool cleared = mWorkspace.clearReconstructionData(&result, &error);
  QApplication::restoreOverrideCursor();
  if (!cleared) {
    showError(QCoreApplication::translate("Workbench", "无法清理重建结果"), error);
    return;
  }
  mLiveReconstructionPreviewPath.clear();
  mLiveReconstructionDatasetPath.clear();
  mLiveReconstructionPointCount = 0;
  mLastReconstructionPreviewIteration = -1;
  updateWorkspaceUi();
  appendTaskEvent(QCoreApplication::translate("Workbench", "已单独清理 COLMAP 重建结果，照片与场景保持"
                                 "不变：%1")
                      .arg(QDir::toNativeSeparators(mWorkspace.datasetPath())));
  if (!result.cleanupPendingPath.isEmpty()) {
    QMessageBox::warning(
        this, QCoreApplication::translate("Workbench", "部分文件等待清理"),
        QCoreApplication::translate("Workbench", "重建结果已从数据集中移除，但部分暂存文件可能正被"
                       "占用。关闭占用程序后可手动删除：\n%1")
            .arg(QDir::toNativeSeparators(result.cleanupPendingPath)));
  } else {
    statusBar()->showMessage(QCoreApplication::translate("Workbench", "重建结果已清理"), 5000);
  }
}

void MainWindow::clearSceneImport() {
  if (!ensureProjectRecoveryReady() || mProcessSupervisor.isRunning() || mSelectionBusy) return;
  QStringList ids = mViewport->selectedSceneIds();
  if (ids.isEmpty() && !mWorkspace.activeSceneId().isEmpty()) ids.append(mWorkspace.activeSceneId());
  QStringList names;
  for (const auto &object : mWorkspace.sceneObjects())
    if (ids.contains(object.id)) names.append(QDir::toNativeSeparators(object.path));
  if (names.isEmpty() || !confirmDiscardSceneEdits()) return;
  if (!confirmListRemoval(this,
      QCoreApplication::translate("Workbench", "仅从工程卸载所选模型，不删除原始模型或训练输出文件。"), names)) return;
  if (mProcessSupervisor.isRunning() || mSelectionBusy) return;
  QString error;
  if (!mWorkspace.removeSceneObjects(ids, &error)) {
    if (!error.isEmpty()) showError(mClearSceneAction->text(), error);
    return;
  }
  appendTaskEvent(QCoreApplication::translate("Workbench", "已卸载 %1 个模型；原始文件保持不变。").arg(ids.size()));
  updateActionAvailability();
}

void MainWindow::removeSelectedTaskRecords() {
  auto rows = selectedListRows(mTaskTable);
  rows.removeIf([this](const QPersistentModelIndex &row) {
    return mProcessSupervisor.isRunning() && row.row() == mActiveTaskRow;
  });
  if (rows.isEmpty()) return;
  QStringList names;
  for (const auto &row : rows) names.append(row.sibling(row.row(), 1).data().toString());
  if (!confirmListRemoval(this,
      QCoreApplication::translate("Workbench", "仅移除已结束的任务记录，保留日志和输出文件；运行中的任务不会移除。"), names)) return;
  // A task can finish/start while confirmation is open. Resolve the active row now,
  // retain persistent indexes for selected history entries, and never delete the worker row.
  QPersistentModelIndex active;
  if (mActiveTaskRow >= 0) active = mTaskTable->model()->index(mActiveTaskRow, 0);
  for (const auto &row : rows)
    if (row.isValid() && !(mProcessSupervisor.isRunning() && row == active)) {
      if (const auto *state = mTaskTable->item(row.row(), 0))
        mTaskRecords.remove(state->data(Qt::UserRole + 35).toULongLong());
      mTaskTable->removeRow(row.row());
    }
  mActiveTaskRow = active.isValid() ? active.row() : -1;
  rebuildProjectTree();
  updateActionAvailability();
  updateTaskRecordActions();
}

void MainWindow::clearTaskHistory() {
  if (mProcessSupervisor.isRunning()) {
    QMessageBox::information(this, QCoreApplication::translate("Workbench", "任务仍在运行"),
                             QCoreApplication::translate("Workbench", "请先等待或停止当前任务。"));
    return;
  }
  const QMessageBox::StandardButton answer = QMessageBox::question(
      this, QCoreApplication::translate("Workbench", "清空任务记录"),
      QCoreApplication::translate("Workbench", "将清空当前窗口中的任务表和日志，不会删除数据集、"
                     "场景或任何任务输出。"),
      QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
  if (answer != QMessageBox::Yes) {
    return;
  }
  mTaskTable->setRowCount(0);
  mTaskRecords.clear();
  mConsole->clear();
  mActiveTaskRow = -1;
  updateTaskRecordActions();
  rebuildProjectTree();
  updateActionAvailability();
  statusBar()->showMessage(QCoreApplication::translate("Workbench", "任务记录已清空"), 5000);
}

void MainWindow::runEnvironmentCheck() {
  const QString root = BackendLocator::findRepositoryRoot(
      QCoreApplication::applicationDirPath(),
      qEnvironmentVariable("GSW_BACKEND_ROOT"));
  const QString script =
      QDir(root).filePath(QStringLiteral("scripts/check_3dgs_env.ps1"));
  if (root.isEmpty() || !QFileInfo::exists(script)) {
    showError(QCoreApplication::translate("Workbench", "找不到环境检查脚本"),
              QCoreApplication::translate("Workbench", "请从完整源码目录运行原生应用。"));
    return;
  }
  const bool started = mProcessSupervisor.start(
      QCoreApplication::translate("Workbench", "环境检查"), QStringLiteral("powershell.exe"),
      {QStringLiteral("-NoProfile"), QStringLiteral("-ExecutionPolicy"),
       QStringLiteral("Bypass"), QStringLiteral("-File"),
       QDir::toNativeSeparators(script)},
      root);
  if (!started) {
    QMessageBox::information(this, QCoreApplication::translate("Workbench", "任务繁忙"),
                             QCoreApplication::translate("Workbench", "请等待当前任务结束后再试。"));
  }
}

void MainWindow::startReconstruction() {
  if (!ensureProjectRecoveryReady()) {
    return;
  }
  if (mWorkspace.datasetPath().isEmpty()) {
    QMessageBox::information(this, QCoreApplication::translate("Workbench", "尚未导入数据集"),
                             QCoreApplication::translate("Workbench", "请先导入包含照片的图像数据集。"));
    return;
  }
  const QString root = BackendLocator::findRepositoryRoot(
      QCoreApplication::applicationDirPath(),
      qEnvironmentVariable("GSW_BACKEND_ROOT"));
  const QString workerScript =
      QDir(root).filePath(QStringLiteral("native/worker/gsw_worker.py"));
  const QString python = findTrainingPython(root);
  if (root.isEmpty() || !QFileInfo::exists(workerScript) || python.isEmpty()) {
    showError(QCoreApplication::translate("Workbench", "重建后端不可用"),
              backendUnavailableMessage(root, workerScript, python));
    return;
  }

  ReconstructionDialog dialog(mWorkspace.datasetPath(), root, this);
  if (dialog.exec() != QDialog::Accepted) {
    return;
  }
  const ReconstructionConfiguration config = dialog.configuration();

  const QString jobsRoot =
      QDir(mWorkspace.rootPath()).filePath(QStringLiteral(".gsw/jobs"));
  if (!QDir().mkpath(jobsRoot)) {
    showError(QCoreApplication::translate("Workbench", "无法创建任务目录"),
              QDir::toNativeSeparators(jobsRoot));
    return;
  }

  QJsonObject colmapOptions;
  colmapOptions.insert(QStringLiteral("preset"), config.preset);
  colmapOptions.insert(QStringLiteral("matching"), config.matching);
  colmapOptions.insert(QStringLiteral("camera_model"), config.cameraModel);
  colmapOptions.insert(QStringLiteral("quality_recovery"), config.qualityRecovery);
  colmapOptions.insert(QStringLiteral("auto_camera_fallback"), config.qualityRecovery);
  colmapOptions.insert(QStringLiteral("single_camera"), config.singleCamera);
  colmapOptions.insert(QStringLiteral("use_gpu"), config.useGpu);
  colmapOptions.insert(QStringLiteral("reset"), config.reset);
  colmapOptions.insert(QStringLiteral("feature_max_image_size"),
                       config.featureMaxImageSize);
  colmapOptions.insert(QStringLiteral("feature_max_num_features"),
                       config.featureMaxNumFeatures);
  colmapOptions.insert(QStringLiteral("matcher_guided"), config.matcherGuided);
  colmapOptions.insert(QStringLiteral("mapper_max_runtime_seconds"),
                       config.mapperMaxRuntimeSeconds);

  QJsonObject workerConfig;
  workerConfig.insert(QStringLiteral("task"), QStringLiteral("colmap"));
  workerConfig.insert(QStringLiteral("scene"),
                      QStringLiteral("native-project"));
  workerConfig.insert(QStringLiteral("repositoryRoot"), QDir::cleanPath(root));
  workerConfig.insert(QStringLiteral("datasetPath"),
                      QDir::cleanPath(mWorkspace.datasetPath()));
  workerConfig.insert(QStringLiteral("colmapExecutable"),
                      QDir::cleanPath(config.colmapExecutable));
  workerConfig.insert(QStringLiteral("colmapOptions"), colmapOptions);

  const QString configPath = QDir(jobsRoot).filePath(
      QStringLiteral("colmap-%1.json")
          .arg(QUuid::createUuid().toString(QUuid::WithoutBraces)));
  QSaveFile configFile(configPath);
  if (!configFile.open(QIODevice::WriteOnly) ||
      configFile.write(
          QJsonDocument(workerConfig).toJson(QJsonDocument::Indented)) < 0 ||
      !configFile.commit()) {
    showError(QCoreApplication::translate("Workbench", "无法保存重建任务"), configFile.errorString());
    return;
  }

  const auto pythonEnvironment = pythonProcessEnvironment(python);
  if (!pythonEnvironment.ready()) {
    showError(QCoreApplication::translate("Workbench", "Python 运行环境不可用"), runtimeComponentEnvironmentError(pythonEnvironment));
    return;
  }
  QProcessEnvironment environment = pythonEnvironment.environment;
  environment.insert(QStringLiteral("COLMAP_PATH"), config.colmapExecutable);
  environment.insert(QStringLiteral("COLMAP_EXE"), config.colmapExecutable);
  const QString taskName =
      QStringLiteral("COLMAP | %1 | %2").arg(config.preset, config.matching);
  mPendingReconstruction = PendingReconstruction{
      taskName, comparablePath(mWorkspace.rootPath()),
      comparablePath(mWorkspace.datasetPath())};
  const bool started = mProcessSupervisor.start(
      taskName, python,
      {workerScript, QStringLiteral("--task"), QStringLiteral("colmap"),
       QStringLiteral("--config"), configPath},
      root, environment, true);
  if (!started) {
    mPendingReconstruction.reset();
    QMessageBox::information(this, QCoreApplication::translate("Workbench", "任务繁忙"),
                             QCoreApplication::translate("Workbench", "请等待当前任务结束后再试。"));
  } else {
    appendTaskEvent(QCoreApplication::translate("Workbench", "重建配置已保存：%1")
                        .arg(QDir::toNativeSeparators(configPath)));
  }
}

bool MainWindow::retainGenerationExperiment(const GenerationExperiment &experiment) {
  QString error;
  if (GenerationHistoryStore(mWorkspace.rootPath()).upsert(experiment, &error)) return true;
  showError(QCoreApplication::translate("Workbench", "无法保存实验档案"), error);
  return false;
}

void MainWindow::updateGenerationExperiment(const QString &projectRoot, const QString &id,
                                          const QString &status, const QString &resultPath,
                                          const QString &resultSceneId, const QJsonObject &outcome) {
  if (id.isEmpty()) return;
  GenerationHistoryStore store(projectRoot);
  QString error;
  auto record = store.record(id, &error);
  if (!record.isValid()) {
    if (!error.isEmpty()) appendTaskEvent(error);
    return;
  }
  record.status = status;
  record.updatedAt = QDateTime::currentDateTimeUtc();
  if (!resultPath.isEmpty()) record.resultPath = resultPath;
  if (!resultSceneId.isEmpty()) record.resultSceneId = resultSceneId;
  if (!outcome.isEmpty()) record.parameters.insert(QStringLiteral("resultDeliveryOutcome"),outcome);
  if (!store.upsert(record, &error)) appendTaskEvent(error);
}

void MainWindow::showQualityComparison() {
  if (mQualityComparisonDialog) return; // Never raise an already-open window.
  const QString root = BackendLocator::findRepositoryRoot(
      QCoreApplication::applicationDirPath(), qEnvironmentVariable("GSW_BACKEND_ROOT"));
  const QString python = findTrainingPython(root);
  if (root.isEmpty() || python.isEmpty() ||
      !QFileInfo(QDir(root).filePath(QStringLiteral("scripts/compare_training_quality.py"))).isFile()) {
    showError(QCoreApplication::translate("Workbench", "质量对照工具不可用"),
        QCoreApplication::translate("Workbench", "请检查已配置的 Python 与安装目录中的质量比较脚本；不会自动安装或启动训练。"));
    return;
  }
  // Reports must outlive a disposable untitled project's recovery directory.
  // This application-owned base is deliberately not an experiment association.
  QString qualityStorageError;
  const QString qualityStorage = defaultUntitledWorkspaceBase(&qualityStorageError);
  if (qualityStorage.isEmpty()) {
    showError(QCoreApplication::translate("Workbench", "质量对照工具不可用"), qualityStorageError);
    return;
  }
  const auto pythonEnvironment = pythonProcessEnvironment(python);
  if (!pythonEnvironment.ready()) {
    showError(QCoreApplication::translate("Workbench", "Python 运行环境不可用"), runtimeComponentEnvironmentError(pythonEnvironment));
    return;
  }
  mQualityComparisonDialog = new QualityComparisonDialog(
      python, root, qualityStorage, pythonEnvironment.environment, this);
  mQualityComparisonDialog->setAttribute(Qt::WA_DeleteOnClose);
  mQualityComparisonDialog->show(); // Only the explicit workflow-menu action opens it.
}

void MainWindow::showScaleConstraints(const bool modelSource) {
  if (mScaleConstraintsDialog) return; // Explicit action never raises an existing dialog.
  if ((!modelSource && mWorkspace.cameraDatasetPath().isEmpty()) ||
      (modelSource && (mWorkspace.scenePath().isEmpty() ||
          QFileInfo(mWorkspace.scenePath()).suffix().compare(QStringLiteral("ply"), Qt::CaseInsensitive) != 0))) {
    showError(QCoreApplication::translate("Workbench", "定尺度工具不可用"),
        modelSource ? QCoreApplication::translate("Workbench", "请先在场景中选中一个 PLY 模型。定尺度使用原始坐标，不使用视口显示偏移。")
                    : QCoreApplication::translate("Workbench", "请先导入已知相机数据集；定尺度不会重新求解相机。"));
    return;
  }
  if (!ensureProjectRecoveryReady()) return;
  const QString root = BackendLocator::findRepositoryRoot(
      QCoreApplication::applicationDirPath(), qEnvironmentVariable("GSW_BACKEND_ROOT"));
  const QString python = findTrainingPython(root);
  const QString helper = QDir(root).filePath(QStringLiteral("native/worker/scale_constraints.py"));
  if (root.isEmpty() || python.isEmpty() || !QFileInfo(helper).isFile()) {
    showError(QCoreApplication::translate("Workbench", "定尺度工具不可用"),
        backendUnavailableMessage(root, helper, python));
    return;
  }
  const QString projectRoot = comparablePath(mWorkspace.rootPath());
  const QString sourceIdentity = mWorkspace.cameraDatasetIdentity();
  const QString sourceSceneId = mWorkspace.activeSceneId();
  const QString sourceModelPath = comparablePath(mWorkspace.scenePath());
  // Freeze the source at dialog creation. The active layer may change while
  // the modeless dialog stays open. Scene transforms are not source coordinates.
  QJsonObject recordContext;
  if (modelSource) {
    recordContext.insert(QStringLiteral("layer_id"), sourceSceneId);
    recordContext.insert(QStringLiteral("source_name"), QFileInfo(mWorkspace.scenePath()).fileName());
    const auto &coordinates = mViewport->sceneCoordinates();
    const QFileInfo file(mWorkspace.scenePath());
    const auto revision = mViewport->loadedSourceRevision();
    if (coordinates.valid && !coordinates.provenance.value(QStringLiteral("ply_sha256")).toString().isEmpty() &&
        mViewport->activeSceneId() == sourceSceneId &&
        comparablePath(mViewport->scenePath()) == sourceModelPath &&
        revision[0] == file.size() && revision[1] == file.lastModified().toMSecsSinceEpoch()) {
      if (const auto ratio = sceneMetresPerCoordinate(coordinates)) {
        recordContext.insert(QStringLiteral("ply_sha256"), coordinates.provenance.value(QStringLiteral("ply_sha256")));
        recordContext.insert(QStringLiteral("sidecar_sha256"), coordinates.provenance.value(QStringLiteral("native_sidecar_sha256")));
        recordContext.insert(QStringLiteral("meters_per_unit"), *ratio);
        recordContext.insert(QStringLiteral("source_unit"), sceneLengthUnitSymbol(coordinates.unit));
        recordContext.insert(QStringLiteral("status"), coordinates.scaleStatus.isEmpty()
            ? QStringLiteral("unit_declared") : coordinates.scaleStatus);
      }
    }
  } else {
    const auto info = mWorkspace.cameraDatasetInfo();
    if (info.value(QStringLiteral("dataIdentity")).toString() == sourceIdentity)
      recordContext = info.value(QStringLiteral("scale")).toObject();
    recordContext.insert(QStringLiteral("source_name"), managedDisplayName(mWorkspace.datasetPath()));
  }
  const QJsonObject descriptor{{QStringLiteral("recordContext"), recordContext},
      {QStringLiteral("kind"), modelSource ? QStringLiteral("model") : QStringLiteral("dataset")},
      {QStringLiteral("path"), modelSource ? mWorkspace.scenePath() : mWorkspace.cameraDatasetPath()},
      {QStringLiteral("frame"), QStringLiteral("source")},
      {QStringLiteral("identity"), modelSource ? QString() : sourceIdentity}};
  const auto pythonEnvironment = pythonProcessEnvironment(python);
  if (!pythonEnvironment.ready()) {
    showError(QCoreApplication::translate("Workbench", "Python 运行环境不可用"), runtimeComponentEnvironmentError(pythonEnvironment));
    return;
  }
  mScaleConstraintsDialog = new ScaleConstraintsDialog(python, root, mWorkspace.rootPath(),
      descriptor, pythonEnvironment.environment, this);
  mScaleConstraintsDialog->setAttribute(Qt::WA_DeleteOnClose);
  connect(mScaleConstraintsDialog, &ScaleConstraintsDialog::versionCreated, this,
      [this, projectRoot, sourceIdentity, sourceSceneId, sourceModelPath](
          const QString &kind, const QString &path, const QJsonObject &summary) {
    if (comparablePath(mWorkspace.rootPath()) != projectRoot) return; // Version remains in its original project.
    QString error;
    if (!mWorkspace.addWorkflowArtifact(QStringLiteral("scale_version"), path, &error)) {
      showError(QCoreApplication::translate("Workbench", "定尺度工具不可用"), error);
      return;
    }
    // Even a version not adopted because the selection changed is durable.
    // The registry stores a managed relative reference, never an instruction to
    // mutate the scene or resume a trainer when the project is opened.
    if (!mWorkspace.projectFilePath().isEmpty() && !mWorkspace.saveManifest({}, &error)) {
      showError(QCoreApplication::translate("Workbench", "定尺度工具不可用"), error);
      return;
    }
    if (mProcessSupervisor.isRunning()) {
      showError(QCoreApplication::translate("Workbench", "无法关联数据集"),
          QCoreApplication::translate("Workbench", "请先结束当前任务，再关联定尺度新版本。"));
      return;
    }
    if (kind == QStringLiteral("dataset") && mWorkspace.cameraDatasetIdentity() != sourceIdentity) {
      showError(QCoreApplication::translate("Workbench", "无法关联数据集"),
          QCoreApplication::translate("Workbench", "当前数据集已改变；新版本已保留，请确认后再手动关联。"));
      return;
    }
    if (kind == QStringLiteral("model")) {
      if (mWorkspace.activeSceneId() != sourceSceneId || comparablePath(mWorkspace.scenePath()) != sourceModelPath) {
        showError(QCoreApplication::translate("Workbench", "定尺度工具不可用"),
            QCoreApplication::translate("Workbench", "当前模型已改变；新版本已保留，请确认后再手动导入。"));
        return;
      }
      // A transform-only version is durable evidence, never a pretend baked PLY.
      const QString modelPath = summary.value(QStringLiteral("modelPath")).toString();
      if (summary.value(QStringLiteral("representation")).toString() == QStringLiteral("baked_model") &&
          !mWorkspace.addScenePath(modelPath, &error, !mViewport->hasUnsavedSceneEdits())) {
        showError(QCoreApplication::translate("Workbench", "定尺度工具不可用"), error);
        return;
      }
      appendTaskEvent(QCoreApplication::translate("Workbench", "已保存定尺度版本：%1；原模型与原检查点保持不变。")
          .arg(QDir::toNativeSeparators(path)));
    } else if (kind == QStringLiteral("dataset") && !mWorkspace.setDatasetPath(path, &error)) {
      showError(QCoreApplication::translate("Workbench", "无法关联数据集"), error);
      return;
    } else if (kind == QStringLiteral("dataset")) {
      appendTaskEvent(QCoreApplication::translate("Workbench", "已关联定尺度新版本：%1；原数据与原检查点保持不变。")
          .arg(QDir::toNativeSeparators(path)));
    }
    if (!mWorkspace.projectFilePath().isEmpty() && !mWorkspace.saveManifest({}, &error)) appendTaskEvent(error);
  });
  mScaleConstraintsDialog->show(); // Never automatic; no worker/model state is restarted.
}

bool MainWindow::adoptInitializationVersion(const QString &path, const QJsonObject &summary,
                                           const QString &inputIdentity, const QString &projectRoot) {
  if (comparablePath(mWorkspace.rootPath()) != projectRoot) return false;
  QString error;
  // Registration precedes every adoption guard, so completed versions survive
  // a busy task, changed selection, transient crop or a later project reopen.
  if (!mWorkspace.addWorkflowArtifact(QStringLiteral("initialization_version"), path, &error) ||
      (!mWorkspace.projectFilePath().isEmpty() && !mWorkspace.saveManifest({}, &error))) {
    showError(QCoreApplication::translate("Workbench", "初始化工具不可用"), error);
    return false;
  }
  if (mProcessSupervisor.isRunning() || mViewport->hasUnsavedSceneEdits()) {
    showError(QCoreApplication::translate("Workbench", "无法关联数据集"),
        QCoreApplication::translate("Workbench", "当前仍有任务或未保存的裁剪编辑；初始化新版本已保留，请稍后手动关联。"));
    return false;
  }
  if (mWorkspace.cameraDatasetIdentity() != inputIdentity) {
    showError(QCoreApplication::translate("Workbench", "无法关联数据集"),
        QCoreApplication::translate("Workbench", "当前数据集已改变；新版本已保留，请确认后再手动关联。"));
    return false;
  }
  const QString previousDataset = mWorkspace.datasetPath();
  if (!mWorkspace.setVerifiedCameraDatasetPath(path, summary, &error)) {
    showError(QCoreApplication::translate("Workbench", "无法关联数据集"), error);
    return false;
  }
  if (!mWorkspace.projectFilePath().isEmpty() && !mWorkspace.saveManifest({}, &error)) {
    // The old manifest already retains the new artifact before adoption. If
    // the reference update cannot be saved, keep the visible training dialog
    // and workspace on the same previous dataset instead of half-adopting it.
    QString restoreError;
    if (!previousDataset.isEmpty() && !mWorkspace.setDatasetPath(previousDataset, &restoreError))
      appendTaskEvent(restoreError);
    appendTaskEvent(error);
    return false;
  }
  appendTaskEvent(QCoreApplication::translate("Workbench", "已关联初始化新版本：%1；原数据、模型与检查点保持不变。")
      .arg(QDir::toNativeSeparators(path)));
  return true;
}

void MainWindow::showInitialization() {
  if (mInitializationDialog) return; // Never raise an existing user window.
  if (mWorkspace.cameraDatasetPath().isEmpty()) {
    showError(QCoreApplication::translate("Workbench", "初始化工具不可用"),
        QCoreApplication::translate("Workbench", "请先导入已知相机数据集；初始化不会重新求解相机。"));
    return;
  }
  if (!ensureProjectRecoveryReady()) return;
  const QString root = BackendLocator::findRepositoryRoot(
      QCoreApplication::applicationDirPath(), qEnvironmentVariable("GSW_BACKEND_ROOT"));
  const QString python = findTrainingPython(root);
  const QString helper = QDir(root).filePath(QStringLiteral("native/worker/initialization.py"));
  if (root.isEmpty() || python.isEmpty() || !QFileInfo(helper).isFile()) {
    showError(QCoreApplication::translate("Workbench", "初始化工具不可用"), backendUnavailableMessage(root, helper, python));
    return;
  }
  const QString projectRoot = comparablePath(mWorkspace.rootPath());
  const QString sourceIdentity = mWorkspace.cameraDatasetIdentity();
  const auto pythonEnvironment = pythonProcessEnvironment(python);
  if (!pythonEnvironment.ready()) {
    showError(QCoreApplication::translate("Workbench", "Python 运行环境不可用"), runtimeComponentEnvironmentError(pythonEnvironment));
    return;
  }
  mInitializationDialog = new InitializationDialog(python, root, mWorkspace.rootPath(),
      mWorkspace.cameraDatasetPath(), sourceIdentity,
      mWorkspace.cameraDatasetInfo().value(QStringLiteral("initialization")).toObject(),
      pythonEnvironment.environment, this);
  mInitializationDialog->setAttribute(Qt::WA_DeleteOnClose);
  connect(mInitializationDialog, &InitializationDialog::versionCreated, this,
      [this, projectRoot, sourceIdentity](const QString &path, const QJsonObject &summary) {
    adoptInitializationVersion(path, summary, sourceIdentity, projectRoot);
  });
  mInitializationDialog->show(); // Explicit action only; no trainer starts here.
}

void MainWindow::showTrainingBatch() {
  if (mTrainingBatchDialog || !ensureProjectRecoveryReady()) return;
  const QString root = BackendLocator::findRepositoryRoot(
      QCoreApplication::applicationDirPath(), qEnvironmentVariable("GSW_BACKEND_ROOT"));
  const QString python = findTrainingPython(root);
  const QString helper = QDir(root).filePath(QStringLiteral("native/worker/training_batch.py"));
  if (root.isEmpty() || python.isEmpty() || !QFileInfo(helper).isFile()) {
    showError(QCoreApplication::translate("Workbench", "批量训练工具不可用"), backendUnavailableMessage(root, helper, python));
    return;
  }
  const QString projectRoot = comparablePath(mWorkspace.rootPath());
  const QJsonObject descriptor{{QStringLiteral("id"), QStringLiteral("dataset-1")},
      {QStringLiteral("path"), mWorkspace.cameraDatasetPath()},
      {QStringLiteral("data_identity"), mWorkspace.cameraDatasetIdentity()},
      {QStringLiteral("display_name"), QFileInfo(mWorkspace.datasetPath()).fileName()}};
  const auto pythonEnvironment = pythonProcessEnvironment(python);
  if (!pythonEnvironment.ready()) {
    showError(QCoreApplication::translate("Workbench", "Python 运行环境不可用"), runtimeComponentEnvironmentError(pythonEnvironment));
    return;
  }
  mTrainingBatchDialog = new TrainingBatchDialog(python, root, mWorkspace.rootPath(),
      descriptor, pythonEnvironment.environment, this);
  mTrainingBatchDialog->setAttribute(Qt::WA_DeleteOnClose);
  connect(mTrainingBatchDialog, &TrainingBatchDialog::planningFinished, this, [this, projectRoot] {
    if (!mTrainingBatchDialog || comparablePath(mWorkspace.rootPath()) != projectRoot ||
        mTrainingBatchDialog->planPath().isEmpty()) return;
    QString error;
    if (!mWorkspace.addWorkflowArtifact(QStringLiteral("training_batch"),
        QFileInfo(mTrainingBatchDialog->planPath()).absolutePath(), &error)) appendTaskEvent(error);
    else if (!mWorkspace.projectFilePath().isEmpty() && !mWorkspace.saveManifest({}, &error)) appendTaskEvent(error);
  });
  connect(mTrainingBatchDialog, &TrainingBatchDialog::runRequested, this,
      [this, projectRoot](const QString &plan, const bool resume) {
    if (comparablePath(mWorkspace.rootPath()) == projectRoot) startTrainingBatch(plan, resume);
  });
  connect(mTrainingBatchDialog,&TrainingBatchDialog::observeRequested,this,[this,projectRoot](const QString &plan){
    if(comparablePath(mWorkspace.rootPath())==projectRoot)observeTrainingBatch(plan);
  });
  mTrainingBatchDialog->show(); // Explicit action only; opening history never launches training.
}

void MainWindow::startTrainingBatch(const QString &planPath, const bool resume) {
  if (mProcessSupervisor.isRunning() || !ensureProjectRecoveryReady()) return;
  const QString root = BackendLocator::findRepositoryRoot(
      QCoreApplication::applicationDirPath(), qEnvironmentVariable("GSW_BACKEND_ROOT"));
  const QString python = findTrainingPython(root);
  const QString helper = QDir(root).filePath(QStringLiteral("native/worker/training_batch_connection.py"));
  QString error;
  QFile planFile(planPath);
  QJsonObject plan;
  if (QFileInfo(planPath).fileName() == QStringLiteral("plan.json") && planFile.open(QIODevice::ReadOnly) &&
      planFile.size() <= 16 * 1024 * 1024) plan = QJsonDocument::fromJson(planFile.readAll()).object();
  const QString planSha = plan.value(QStringLiteral("plan_sha256")).toString();
  static const QRegularExpression shaExpression(QStringLiteral("^[0-9a-f]{64}$"));
  if (plan.value(QStringLiteral("schema")).toString() != QStringLiteral("gsw.training_batch/1") ||
      !shaExpression.match(planSha).hasMatch()) {
    showError(QCoreApplication::translate("Workbench", "批量训练工具不可用"),
        QCoreApplication::translate("Workbench", "Invalid project file: %1").arg(QDir::toNativeSeparators(planPath)));
    return;
  }
  if (resume) {
    QMessageBox trust(QMessageBox::Question, QCoreApplication::translate("Workbench", "继续训练"),
        QCoreApplication::translate("Workbench", "继续批量训练？\n\n批次可能加载 Python 序列化检查点，只能继续你信任且未被他人替换的本机训练文件。校验和只能检查损坏，不能证明来源；继续前将核验计划、数据、参数与完整检查点。"),
        QMessageBox::Yes | QMessageBox::No, this);
    trust.setDefaultButton(QMessageBox::No);
    if (trust.exec() != QMessageBox::Yes) return;
  }
  if (root.isEmpty() || python.isEmpty() || !QFileInfo(helper).isFile() ||
      !mWorkspace.addWorkflowArtifact(QStringLiteral("training_batch"), QFileInfo(planPath).absolutePath(), &error)) {
    showError(QCoreApplication::translate("Workbench", "批量训练工具不可用"),
        error.isEmpty() ? backendUnavailableMessage(root, helper, python) : error);
    return;
  }
  const auto pythonEnvironment = pythonProcessEnvironment(python);
  if (!pythonEnvironment.ready()) {
    showError(QCoreApplication::translate("Workbench", "Python 运行环境不可用"), runtimeComponentEnvironmentError(pythonEnvironment));
    return;
  }
  const QString name = QCoreApplication::translate("Workbench", "批量训练正在运行：%1")
      .arg(QFileInfo(QFileInfo(planPath).absolutePath()).fileName());
  mPendingTrainingBatch = PendingTrainingBatch{name, comparablePath(mWorkspace.rootPath()),
      QFileInfo(planPath).absoluteFilePath(), planSha};
  mPauseRequested = false;
  const QString logPath=QDir(QFileInfo(planPath).absolutePath()).filePath(
      QStringLiteral("coordinator-%1.log").arg(QUuid::createUuid().toString(QUuid::Id128)));
  if (!mProcessSupervisor.startPersistentBatch(name, python,
      {helper, QStringLiteral("--operation"), resume ? QStringLiteral("resume") : QStringLiteral("run"),
          QStringLiteral("--plan"), planPath}, root, pythonEnvironment.environment,logPath,planPath)) {
    mPendingTrainingBatch.reset();
  }
}

void MainWindow::observeTrainingBatch(const QString &planPath){
  const QString root=BackendLocator::findRepositoryRoot(QCoreApplication::applicationDirPath(),qEnvironmentVariable("GSW_BACKEND_ROOT"));
  const QString python=findTrainingPython(root);if(root.isEmpty()||python.isEmpty())return;
  const auto pythonEnvironment = pythonProcessEnvironment(python);
  if (!pythonEnvironment.ready()) {
    showError(QCoreApplication::translate("Workbench", "Python 运行环境不可用"), runtimeComponentEnvironmentError(pythonEnvironment));
    return;
  }
  ExistingTrainingDialog dialog(python,root,pythonEnvironment.environment,mWorkspace.rootPath(),this);
  QString resumePlan;connect(&dialog,&ExistingTrainingDialog::resumeBatchRequested,&dialog,[&](const QString &path){resumePlan=path;dialog.accept();});
  if(!dialog.connectBatch(planPath))return;dialog.exec();
  if(!resumePlan.isEmpty())startTrainingBatch(resumePlan,true);
}

void MainWindow::showExistingTraining() {
  const QString root = BackendLocator::findRepositoryRoot(
      QCoreApplication::applicationDirPath(), qEnvironmentVariable("GSW_BACKEND_ROOT"));
  const QString python = findTrainingPython(root);
  if (root.isEmpty() || python.isEmpty()) {
    showError(QCoreApplication::translate("Workbench", "训练后端不可用"),
              backendUnavailableMessage(root, QDir(root).filePath(QStringLiteral("native/worker/training_job_connection.py")), python));
    return;
  }
  const auto pythonEnvironment = pythonProcessEnvironment(python);
  if (!pythonEnvironment.ready()) {
    showError(QCoreApplication::translate("Workbench", "Python 运行环境不可用"), runtimeComponentEnvironmentError(pythonEnvironment));
    return;
  }
  ExistingTrainingDialog dialog(python, root, pythonEnvironment.environment,
      QDir(mWorkspace.rootPath()).filePath(QStringLiteral(".gsw/jobs/training")), this);
  QString resumeConfiguration, resumeOutput;
  connect(&dialog, &ExistingTrainingDialog::resumeRequested, &dialog,
      [&](const QString &configuration, const QString &output) {
        resumeConfiguration = configuration;
        resumeOutput = output;
        dialog.accept();
      });
  connect(&dialog, &ExistingTrainingDialog::resultRequested, this,
      [this](const QString &output) {
        const auto result = resolveTrainingPointCloud(output,std::nullopt);
        if (result) importSceneFile(result->path, SceneImportMode::Append);
      });
  dialog.exec();
  if (resumeConfiguration.isEmpty() || resumeOutput.isEmpty()) return;
  if (mProcessSupervisor.isRunning() || !ensureProjectRecoveryReady()) return;
  QFile source(resumeConfiguration);
  if (!source.open(QIODevice::ReadOnly) || source.size() > 1024 * 1024) return;
  QJsonParseError parseError;
  const auto document = QJsonDocument::fromJson(source.readAll(), &parseError);
  if (parseError.error != QJsonParseError::NoError || !document.isObject()) return;
  auto configuration = document.object();
  const QString output = QDir(configuration.value(QStringLiteral("outputRoot")).toString())
      .filePath(configuration.value(QStringLiteral("outputScene")).toString());
  if (!pathsReferToSameLocation(output, resumeOutput) || nativeResumeIteration(output) < 0 ||
      !configuration.value(QStringLiteral("nativeCheckpoint")).toBool()) return;
  const QString jobsRoot = QDir(mWorkspace.rootPath()).filePath(QStringLiteral(".gsw/jobs"));
  if (!QDir().mkpath(jobsRoot)) return;
  const QString copyPath = QDir(jobsRoot).filePath(QStringLiteral("r-%1.json")
      .arg(QUuid::createUuid().toString(QUuid::WithoutBraces)));
  configuration.insert(QStringLiteral("projectRoot"), mWorkspace.rootPath());
  configuration.insert(QStringLiteral("repositoryRoot"), root);
  configuration.insert(QStringLiteral("jobStore"), QDir(jobsRoot).filePath(QStringLiteral("training")));
  QSaveFile copy(copyPath);
  copy.setDirectWriteFallback(false);
  const auto bytes = QJsonDocument(configuration).toJson(QJsonDocument::Indented);
  if (!copy.open(QIODevice::WriteOnly) || copy.write(bytes) != bytes.size() || !copy.commit()) return;
  GenerationExperiment experiment;
  experiment.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
  experiment.pipeline = QStringLiteral("training");
  experiment.backend = configuration.value(QStringLiteral("backend")).toString();
  experiment.displayName = configuration.value(QStringLiteral("outputDisplayName")).toString(
      configuration.value(QStringLiteral("outputScene")).toString());
  experiment.datasetPath = configuration.value(QStringLiteral("datasetPath")).toString();
  experiment.configurationPath = copyPath;
  experiment.outputRoot = output;
  experiment.status = QStringLiteral("paused");
  experiment.parameters = configuration;
  if (!retainGenerationExperiment(experiment)) return;
  ActiveTrainingJob active;
  active.configurationPath = copyPath;
  active.outputSceneRoot = output;
  resumeTrainingJob(active, experiment.id);
}

void MainWindow::showGenerationHistory() {
  if (!mWorkspace.hasProject() || mProcessSupervisor.isRunning()) return;
  if (ProcessSupervisor::hasUnfinishedTraining(QDir(mWorkspace.rootPath())
          .filePath(QStringLiteral(".gsw/jobs/training")))) {
    showExistingTraining();
    return;
  }
  GenerationHistoryStore store(mWorkspace.rootPath());
  QString error;
  if (!store.migrateActiveTraining(&error)) {
    showError(QCoreApplication::translate("Workbench", "无法读取实验档案"), error);
  }
  // A persisted state is a record, not an instruction to restart a worker.
  for (auto record : store.records()) {
    if (record.status == QStringLiteral("queued") || record.status == QStringLiteral("running")) {
      record.status = QStringLiteral("interrupted");
      record.updatedAt = QDateTime::currentDateTimeUtc();
      if (!store.upsert(record, &error)) appendTaskEvent(error);
    }
  }
  GenerationHistoryDialog dialog(mWorkspace.rootPath(), this);
  if (dialog.exec() != QDialog::Accepted) return;
  const auto record = dialog.selectedRecord();
  if (!record.isValid()) return;
  if (dialog.selectedAction() == GenerationHistoryDialog::Action::Resume) {
    resumeGenerationExperiment(record.id);
    return;
  }
  if (dialog.selectedAction() != GenerationHistoryDialog::Action::ViewResult ||
      !confirmDiscardSceneEdits()) return;
  bool existing = false;
  bool identityInUse = false;
  for (const auto &object : mWorkspace.sceneObjects()) {
    if (object.id != record.resultSceneId) continue;
    identityInUse = true;
    if (pathsReferToSameLocation(object.path, record.resultPath)) {
      const QString objectId = object.id;
      existing = mWorkspace.activateSceneObject(objectId);
    }
    break;
  }
  if (!existing) {
    const QString id = record.resultSceneId.isEmpty() || identityInUse
        ? QUuid::createUuid().toString(QUuid::WithoutBraces) : record.resultSceneId;
    if (!mWorkspace.publishGeneratedScene(record.resultPath, id, &error)) {
      showError(QCoreApplication::translate("Workbench", "无法载入训练结果"), error);
      return;
    }
    updateGenerationExperiment(mWorkspace.rootPath(), record.id, record.status, record.resultPath, id);
  }
  mViewport->setProcessingPreviewVisible(false);
  updateWorkspaceUi();
}

void MainWindow::resumeGenerationExperiment(const QString &id) {
  if (mProcessSupervisor.isRunning() || !ensureProjectRecoveryReady()) return;
  GenerationHistoryStore store(mWorkspace.rootPath());
  QString error;
  const auto job = store.resumeJob(id, &error);
  if (!job.isValid()) {
    showError(QCoreApplication::translate("Workbench", "无法继续训练"), error);
    return;
  }
  resumeTrainingJob(job, id);
}

void MainWindow::updateTrainingActions() {
  const bool running = mProcessSupervisor.isRunning();
  const bool batchRunning = mPendingTrainingBatch.has_value();
  mPauseTrainingAction->setEnabled(running && !mPauseRequested && (batchRunning || (mPendingTraining &&
      (mPendingTraining->backend == QStringLiteral("3dgs") ||
       mPendingTraining->backend == QStringLiteral("2dgs")) && mLastWorkerStatus &&
      mLastWorkerStatus->stage == QStringLiteral("train"))) && !mProcessSupervisor.wasStopRequested());
  AppLanguage::bind(mPauseTrainingAction, "toolTip", running
      ? AppLanguage::source("保存完整训练状态后暂停并释放显存（3DGS / 2DGS 训练阶段）")
      : AppLanguage::source("没有正在运行的训练；开始训练后才能请求暂停。"));
  const auto active = !running && mWorkspace.hasProject()
      ? loadActiveTrainingJob(mWorkspace.rootPath()) : ActiveTrainingJob{};
  bool resumable = QFileInfo::exists(active.configurationPath) && nativeResumeIteration(active.outputSceneRoot) > 0;
  if (!running && !mResumeBatchPlan.isEmpty() &&
      QFileInfo::exists(QDir(mWorkspace.rootPath()).filePath(mResumeBatchPlan))) resumable = true;
  if (!running && !mRecoveryBlocked && mWorkspace.hasProject() && !resumable) {
    const GenerationHistoryStore store(mWorkspace.rootPath());
    for (const auto &record : store.records()) {
      if (store.resumeAvailability(record.id).available) { resumable = true; break; }
    }
  }
  mResumeTrainingAction->setEnabled(!running && !mRecoveryBlocked && resumable);
  AppLanguage::bind(mResumeTrainingAction, "toolTip", !running && !mRecoveryBlocked && !resumable
      ? AppLanguage::source("没有可用的完整训练检查点；PLY 预览不能恢复优化器状态。")
      : AppLanguage::source("从当前工程的完整训练检查点继续，保留优化器与迭代进度"));
}

void MainWindow::pauseTraining() {
  updateTrainingActions();
  if (!mPauseTrainingAction->isEnabled()) return;
  QString error;
  // A batch owns its children. Never write a pause request into the unrelated
  // historical single-run active-training record (including the 4407 checkpoint).
  const bool durableRequest = !mProcessSupervisor.isPersistentTask() &&
      !mPendingTrainingBatch && requestActiveTrainingPause(mWorkspace.rootPath(), &error);
  const bool stdinRequest = mProcessSupervisor.requestPause();
  if (durableRequest || stdinRequest) {
    mPauseRequested = true;
    updateTrainingActions();
    appendTaskEvent(mPendingTrainingBatch
        ? QCoreApplication::translate("Workbench", "正在请求批量任务在安全边界暂停；请勿强制关闭。")
        : QCoreApplication::translate("Workbench", "正在保存完整训练状态；保存完成后暂停，请勿强制关闭。"));
    if (!durableRequest && !error.isEmpty()) appendTaskEvent(error);
  }
}

void MainWindow::resumeTraining() {
  if (mProcessSupervisor.isRunning() || !ensureProjectRecoveryReady()) return;
  if (!mResumeBatchPlan.isEmpty()) {
    const QString plan = QDir(mWorkspace.rootPath()).filePath(mResumeBatchPlan);
    if (QFileInfo::exists(plan)) { startTrainingBatch(plan, true); return; }
    mResumeBatchPlan.clear();
  }
  const auto active = loadActiveTrainingJob(mWorkspace.rootPath());
  if (!active.isValid() || nativeResumeIteration(active.outputSceneRoot) < 0) {
    showGenerationHistory();
    return;
  }
  resumeTrainingJob(active);
}

void MainWindow::resumeTrainingJob(const ActiveTrainingJob &active, const QString &historyId) {
  if (mProcessSupervisor.isRunning() || !ensureProjectRecoveryReady()) return;
  const auto previous = loadActiveTrainingJob(mWorkspace.rootPath());
  const GenerationHistoryStore history(mWorkspace.rootPath());
  QString historyError;
  if (!history.migrateActiveTraining(&historyError)) {
    showError(QCoreApplication::translate("Workbench", "无法保存实验档案"), historyError);
    return;
  }
  const int iteration = nativeResumeIteration(active.outputSceneRoot);
  if (iteration < 0) return;
  QString selectedHistoryId = historyId;
  if (selectedHistoryId.isEmpty()) {
    for (const auto &record : history.records()) {
      if (pathsReferToSameLocation(record.outputRoot, active.outputSceneRoot)) {
        selectedHistoryId = record.id;
        break;
      }
    }
  }
  const auto archived = selectedHistoryId.isEmpty() ? GenerationExperiment{} : history.record(selectedHistoryId);
  const auto availability = history.resumeAvailability(selectedHistoryId);
  if (!archived.isValid() || !availability.available) {
    showError(QCoreApplication::translate("Workbench", "无法继续训练"), availability.reason);
    return;
  }
  QJsonObject config = archived.parameters;
  const QString backend = config.value(QStringLiteral("backend")).toString();
  if ((backend != QStringLiteral("3dgs") && backend != QStringLiteral("2dgs")) ||
      !config.value(QStringLiteral("nativeCheckpoint")).toBool()) return;
  QMessageBox resumePrompt(QMessageBox::Question, QCoreApplication::translate("Workbench", "继续训练"),
      QCoreApplication::translate("Workbench", "从迭代 %1 继续训练？\n\n检查点包含 Python 序列化数据，只能加载你信任且未被他人替换的本机训练文件。校验和仅检查损坏，不能证明来源。继续前将检查数据与训练参数是否一致。")
          .arg(iteration), QMessageBox::Yes | QMessageBox::No, this);
  resumePrompt.setDefaultButton(QMessageBox::No);
  QFile ready(QDir(active.outputSceneRoot).filePath(QStringLiteral(".gsw-resume/ready.json")));
  QJsonObject metadata;
  if (ready.open(QIODevice::ReadOnly) && ready.size() <= 16 * 1024 * 1024)
    metadata = QJsonDocument::fromJson(ready.readAll()).object();
  QJsonObject guard = metadata.value(QStringLiteral("runtime_options")).toObject()
      .value(QStringLiteral("resourceGuard")).toObject();
  if (guard.isEmpty()) {
    const auto legacy = metadata.value(QStringLiteral("performance")).toObject();
    guard = {{QStringLiteral("enabled"), legacy.value(QStringLiteral("resource_guard_enabled")).toBool(
                  legacy.value(QStringLiteral("enabled")).toBool(false))},
             {QStringLiteral("mode"), legacy.value(QStringLiteral("growth_mode")).toString(QStringLiteral("pause"))},
             {QStringLiteral("usage_fraction"), legacy.value(QStringLiteral("usage_fraction")).toDouble(0.9)},
             {QStringLiteral("minimum_spare_mib"), legacy.value(QStringLiteral("minimum_spare_mib")).toInt(512)},
             {QStringLiteral("max_consecutive_denials"), legacy.value(QStringLiteral("max_consecutive_denials")).toInt(3)}};
  }
  auto *guardButton = resumePrompt.addButton(
      QCoreApplication::translate("Workbench", "续训显存保护设置"), QMessageBox::ActionRole);
  bool guardEdited = false;
  while (true) {
    const int answer = resumePrompt.exec();
    if (resumePrompt.clickedButton() == guardButton) {
      RuntimeGuardDialog editor(guard, &resumePrompt);
      if (editor.exec() == QDialog::Accepted) {
        guard = editor.configuration();
        guardEdited = true;
      }
      continue;
    }
    if (answer != QMessageBox::Yes) return;
    break;
  }
  // The checkpoint, not the original launch JSON, owns the last execution
  // policy. Only an explicit guard edit overrides that verified state.
  config.remove(QStringLiteral("performanceOptions"));
  config.remove(QStringLiteral("runtimeOptions"));
  if (guardEdited) config.insert(QStringLiteral("runtimeOptions"), QJsonObject{
      {QStringLiteral("version"), 2}, {QStringLiteral("resourceGuard"), guard}});
  if (!confirmDiscardSceneEdits()) return;

  // Managed paths migrate with Save As. External datasets/output stay external.
  const QString oldRoot = config.value(QStringLiteral("projectRoot")).toString();
  for (const QString &key : {QStringLiteral("datasetPath"), QStringLiteral("outputRoot"), QStringLiteral("jobStore"), QStringLiteral("cameraDatasetPath")}) {
    const QString path = config.value(key).toString();
    if (path.isEmpty()) continue;
    const QString relative = QDir(oldRoot).relativeFilePath(path);
    if (!oldRoot.isEmpty() && !relative.startsWith(QStringLiteral("../")) && !QDir::isAbsolutePath(relative))
      config.insert(key, QDir(mWorkspace.rootPath()).absoluteFilePath(relative));
  }
  const QString dataset = config.value(QStringLiteral("datasetPath")).toString();
  const QString output = QDir(config.value(QStringLiteral("outputRoot")).toString())
      .filePath(config.value(QStringLiteral("outputScene")).toString());
  if (!pathsReferToSameLocation(output, active.outputSceneRoot) ||
      !QFileInfo(dataset).isDir()) {
    showError(QCoreApplication::translate("Workbench", "无法继续训练"),
        QCoreApplication::translate("Workbench", "当前数据集或输出位置与检查点不一致。请打开原工程并恢复对应的数据集。"));
    return;
  }
  if (!pathsReferToSameLocation(dataset, mWorkspace.datasetPath())) {
    if (QMessageBox::question(this, QCoreApplication::translate("Workbench", "切换实验数据集"),
        QCoreApplication::translate("Workbench", "所选实验使用另一数据集。续训将切换到：\n%1\n\n原模型及其他实验保留，是否继续？")
            .arg(QDir::toNativeSeparators(dataset)), QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No) != QMessageBox::Yes) return;
  }
  const QString root = BackendLocator::findRepositoryRoot(QCoreApplication::applicationDirPath(), qEnvironmentVariable("GSW_BACKEND_ROOT"));
  const QString worker = QDir(root).filePath(QStringLiteral("native/worker/gsw_worker.py"));
  const QString python = findTrainingPython(root);
  if (root.isEmpty() || !QFileInfo::exists(worker) || python.isEmpty()) {
    showError(QCoreApplication::translate("Workbench", "训练后端不可用"), backendUnavailableMessage(root, worker, python));
    return;
  }
  const auto pythonEnvironment = pythonProcessEnvironment(python);
  if (!pythonEnvironment.ready()) {
    showError(QCoreApplication::translate("Workbench", "Python 运行环境不可用"), runtimeComponentEnvironmentError(pythonEnvironment));
    return;
  }
  QApplication::setOverrideCursor(Qt::WaitCursor);
  const auto archivedTrainingOptions = config.value(QStringLiteral("trainOptions")).toObject();
  const TrainingCameraProbeOptions resumeCameraOptions{
      config.value(QStringLiteral("posePolicy")).toString(QStringLiteral("solve")),
      config.value(QStringLiteral("cameraDatasetPath")).toString(),
      config.value(QStringLiteral("cameraDatasetIdentity")).toString(),
      config.value(QStringLiteral("resolutionPolicy")).toString(QStringLiteral("manual")),
      archivedTrainingOptions.value(QStringLiteral("resolution")).toInt(2)};
  const auto preflight = TrainingEnvironmentProbe::run(python, root, dataset,
      backend, false, pythonEnvironment.environment, 60000, resumeCameraOptions);
  QApplication::restoreOverrideCursor();
  if (!preflight.ready) {
    showError(QCoreApplication::translate("Workbench", "无法继续训练"), preflight.errorMessage);
    return;
  }
  config.insert(QStringLiteral("projectRoot"), mWorkspace.rootPath());
  if (!preflight.hasReconstruction || preflight.colmapRequired) {
    showError(QCoreApplication::translate("Workbench", "无法继续训练"),
        QCoreApplication::translate("Workbench", "当前数据集或输出位置与检查点不一致。请打开原工程并恢复对应的数据集。"));
    return;
  }
  config.insert(QStringLiteral("repositoryRoot"), root);
  config.insert(QStringLiteral("overwrite"), false);
  config.insert(QStringLiteral("runColmap"), false);
  const QString previewRun = QUuid::createUuid().toString(QUuid::Id128);
  config.insert(QStringLiteral("observationRunId"), previewRun);
  const QString configPath = QDir(mWorkspace.rootPath()).filePath(
      QStringLiteral(".gsw/jobs/resume-%1.json").arg(QUuid::createUuid().toString(QUuid::WithoutBraces)));
  QSaveFile file(configPath);
  const QByteArray bytes = QJsonDocument(config).toJson();
  if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
    showError(QCoreApplication::translate("Workbench", "无法保存训练任务"), file.errorString());
    return;
  }
  QString error;
  QString resultId = archived.resultSceneId.isEmpty() ? archived.id : archived.resultSceneId;
  for (const auto &object : mWorkspace.sceneObjects()) {
    if (object.id == resultId && !pathsReferToSameLocation(object.path, archived.resultPath)) {
      resultId = QUuid::createUuid().toString(QUuid::WithoutBraces);
      break;
    }
  }
  if (!saveActiveTrainingJob(mWorkspace.rootPath(), {configPath, output, false, resultId}, &error)) {
    showError(QCoreApplication::translate("Workbench", "无法保存训练恢复信息"), error);
    return;
  }
  const int total = config.value(QStringLiteral("trainOptions")).toObject().value(QStringLiteral("iterations")).toInt();
  const QString taskName = config.value(QStringLiteral("outputDisplayName")).toString() + QStringLiteral(" | ") +
      QCoreApplication::translate("Workbench", "继续训练 · 迭代 %1 / %2").arg(iteration).arg(total);
  GenerationExperiment experiment = archived;
  experiment.id = archived.isValid() ? archived.id : resultId;
  experiment.pipeline = QStringLiteral("training");
  experiment.backend = backend;
  experiment.displayName = config.value(QStringLiteral("outputDisplayName")).toString();
  if (experiment.displayName.isEmpty()) experiment.displayName = config.value(QStringLiteral("outputScene")).toString();
  experiment.datasetPath = dataset;
  experiment.configurationPath = configPath;
  experiment.outputRoot = output;
  experiment.resultSceneId = resultId;
  experiment.status = QStringLiteral("queued");
  experiment.parameters = config;
  if (!retainGenerationExperiment(experiment)) {
    QString rollbackError;
    restoreActiveTrainingJobAfterLaunchFailure(mWorkspace.rootPath(), previous, &rollbackError);
    return;
  }
  mPendingTraining = PendingTraining{taskName, comparablePath(mWorkspace.rootPath()), comparablePath(dataset), output, backend, total, resultId, previous};
  mPendingTraining->photoCameraDatasetIdentity = resumeCameraOptions.posePolicy == QStringLiteral("locked")
      ? config.value(QStringLiteral("cameraDatasetIdentity")).toString() : QString();
  mPendingTraining->observation = TrainingObservationAdmission(previewRun, backend,
      mPendingTraining->photoCameraDatasetIdentity, output);
  mPendingTraining->historyId = experiment.id;
  mPauseRequested = false;
  mLiveReconstructionPreviewPath.clear();
  const QString logPath = QDir(QFileInfo(configPath).absolutePath()).filePath(
      QStringLiteral("l-%1.log").arg(QUuid::createUuid().toString(QUuid::WithoutBraces)));
  if (!mProcessSupervisor.startPersistentTraining(taskName, python,
          {worker, QStringLiteral("--config"), configPath, QStringLiteral("--resume-training")},
          root, pythonEnvironment.environment, logPath,
          config.value(QStringLiteral("jobStore")).toString())) {
    mPendingTraining.reset();
    QString rollbackError;
    updateGenerationExperiment(mWorkspace.rootPath(), experiment.id, QStringLiteral("failed"));
    if (!restoreActiveTrainingJobAfterLaunchFailure(mWorkspace.rootPath(), previous, &rollbackError))
      appendTaskEvent(rollbackError);
    updateTrainingActions();
  }
}

void MainWindow::refreshCameraPhotoBinding(const bool newTrajectory) {
  if (!mCameraPhotoCallbacks || !mCameraPhotoDock || !mShowCameraPhotosAction) return;
  auto dataset = mWorkspace.datasetPath();
  const auto scene = mViewport->scenePath();
  const auto modelIdentity = mViewport->cameraInputDataIdentity();
  const auto source = mCameraSourcePath.isEmpty() ? QString() : QFileInfo(mCameraSourcePath).canonicalFilePath();
  const bool preview = mViewport->displayingProcessingPreview();
  const auto task = mViewport->trainingPreviewPhotoScope();
  const bool overlay = mShowCalibratedPhotoAction && mShowCalibratedPhotoAction->isChecked();
  const bool requested = overlay || (mShowCamerasAction->isChecked() && mShowCameraPhotosAction->isChecked()) ||
                         mCameraPhotoDock->isVisible();
  bool taskOriginals = preview;
  bool inspect = false;
  QString taskIdentity;
  if (preview) {
    // Only the accepted training observation may bring along this scope.
    // A reference model (or the project dropdown) cannot supply its dataset.
    dataset.clear();
    const auto cameras = QDir(task.outputRoot).filePath(QStringLiteral("cameras.json"));
    if (!task.runId.isEmpty() && !task.datasetPath.isEmpty() && !source.isEmpty() &&
        pathsReferToSameLocation(task.projectRoot, mWorkspace.rootPath()) &&
        pathIsWithinDirectory(scene, task.outputRoot) && pathIsWithinDirectory(source, task.outputRoot) &&
        (modelIdentity.isEmpty() ? pathsReferToSameLocation(source, cameras)
                                : modelIdentity == task.cameraDatasetIdentity)) {
      dataset = task.datasetPath;
      taskIdentity = task.cameraDatasetIdentity;
      inspect = true;
    }
  } else if (requested && !scene.isEmpty() && !source.isEmpty() && mViewport->cameraCount() > 0 &&
             pathsReferToSameLocation(scene, mWorkspace.scenePath())) {
    qsizetype terminalOwners = 0;
    const auto checkpointRoot = QDir(mWorkspace.rootPath()).filePath(QStringLiteral(".gsw/checkpoints/training"));
    const bool inProtectedStorage = pathIsWithinDirectory(scene, checkpointRoot);
    const bool copiedCheckpoint = inProtectedStorage &&
        pathsReferToSameLocation(QFileInfo(source).absolutePath(), QFileInfo(scene).absolutePath());
    for (const auto &experiment : GenerationHistoryStore(mWorkspace.rootPath()).records()) {
      if (experiment.pipeline != QStringLiteral("training") ||
          experiment.resultSceneId != mWorkspace.activeSceneId() ||
          (experiment.backend != QStringLiteral("3dgs") && experiment.backend != QStringLiteral("2dgs")) ||
          !pathsReferToSameLocation(experiment.resultPath, scene)) continue;
      const bool completed = experiment.status == QStringLiteral("completed");
      const bool retained = experiment.status == QStringLiteral("paused") ||
                            experiment.status == QStringLiteral("cancelled");
      if (!completed && !retained) continue;
      ++terminalOwners;
      if (retained || inProtectedStorage) {
        taskOriginals = true;
        const bool ownOutput = pathIsWithinDirectory(scene, experiment.outputRoot) &&
            pathIsWithinDirectory(source, experiment.outputRoot);
        // A completed task can display its protected internal result when
        // export fails. Its camera list travels beside that exact result,
        // not below the normal training output root. Only use the task's
        // dataset after matching the same storage namespace as publication.
        const bool ownedCompletion = copiedCheckpoint && !experiment.outputRoot.isEmpty() &&
            experiment.parameters.value(QStringLiteral("nativeCheckpoint")).toBool() &&
            pathIsWithinDirectory(scene, QDir(checkpointRoot).filePath(
                publishedTrainingCheckpointGroup(experiment.outputRoot, experiment.resultSceneId)));
        if (!experiment.datasetPath.isEmpty() &&
            (completed ? ownedCompletion : (copiedCheckpoint || ownOutput))) {
          dataset = experiment.datasetPath;
          taskIdentity = experiment.parameters.value(QStringLiteral("posePolicy")) == QJsonValue(QStringLiteral("locked"))
              ? experiment.parameters.value(QStringLiteral("cameraDatasetIdentity")).toString() : QString();
          inspect = modelIdentity.isEmpty() || modelIdentity == taskIdentity;
        }
      } else if (modelIdentity.isEmpty() && !dataset.isEmpty() && !experiment.outputRoot.isEmpty() &&
                 pathsReferToSameLocation(experiment.datasetPath, dataset)) {
        const auto output = QDir(experiment.outputRoot).canonicalPath();
        inspect = !output.isEmpty() && source.startsWith(output + QLatin1Char('/'), localPathCaseSensitivity());
      }
    }
    inspect = terminalOwners == 1 && inspect;
  }
  const auto key = QStringList{mWorkspace.rootPath(), dataset,
      taskOriginals ? taskIdentity : mWorkspace.cameraDatasetIdentity(),
      preview ? task.runId : scene, preview ? QString() : mWorkspace.activeSceneId(),
      source, modelIdentity, taskOriginals ? QStringLiteral("originals") : QStringLiteral("result"),
      inspect ? QStringLiteral("owned") : QStringLiteral("unlinked"),
      taskOriginals && overlay ? QStringLiteral("registered-overlay") : QString(),
      requested ? QStringLiteral("photos") : QStringLiteral("cards")}.join(QLatin1Char('\n'));
  if (key == mCameraPhotoLookupKey && (!newTrajectory || preview)) {
    if (newTrajectory) {
      // Geometry files rotate during a task. Re-associate the already
      // verified report with the freshly published camera poses, not disk.
      bool namesChanged = false;
      if (mCameraPhotoDock->isVisible()) {
        namesChanged = mCameraPhotosList->count() != mViewport->cameraCount();
        for (int i = 0; !namesChanged && i < mCameraPhotosList->count(); ++i) {
          const auto name = mViewport->cameraPhotoName(i);
          namesChanged = mCameraPhotosList->item(i)->text() != (name.isEmpty()
              ? QCoreApplication::translate("Workbench", "相机 %1").arg(i+1) : name);
        }
        if (namesChanged) mCameraPhotoSelected = -1;
      }
      if (!mCameraPhotoTaskReport.isEmpty()) mViewport->setCameraPhotoReview(mCameraPhotoTaskReport, taskIdentity);
      if (namesChanged) rebuildCameraPhotoList();
      refreshCameraPhotoCaption();
    }
    return;
  }
  mCameraPhotoLookupKey = key;
  if (newTrajectory) mCameraPhotoSelected = -1;
  ++*mCameraPhotoViewEpoch;
  mCameraPhotoLegacy = false;
  mCameraPhotoTaskOriginals = taskOriginals;
  mCameraPhotoTaskReport = {};
  if (mCameraPhotoInspection) {
    auto *old = std::exchange(mCameraPhotoInspection, nullptr);
    old->disconnect(this);
    old->kill();
    old->deleteLater();
  }
  mViewport->setCameraPhotoDataset(taskOriginals ? QString() : dataset,
      taskOriginals ? QString() : mWorkspace.cameraDatasetIdentity());
  if (mCameraPhotoDock->isVisible()) rebuildCameraPhotoList();
  if (!requested || !inspect || dataset.isEmpty() || mViewport->cameraCount() <= 0) return;
  const auto root = BackendLocator::findRepositoryRoot(QCoreApplication::applicationDirPath(),
                                                       qEnvironmentVariable("GSW_BACKEND_ROOT"));
  const auto python = findTrainingPython(root);
  if (root.isEmpty() || python.isEmpty()) return;
  const auto env = pythonProcessEnvironment(python);
  if (!env.ready()) return;
  auto *process = new QProcess(this);
  mCameraPhotoInspection = process;
  auto stdoutBytes = std::make_shared<QByteArray>();
  process->setProgram(python);
  process->setWorkingDirectory(root);
  process->setProcessEnvironment(env.environment);
  QStringList arguments{QStringLiteral("-B"), QDir(root).filePath(QStringLiteral("native/worker/reconstruction_review.py")),
      QStringLiteral("--backend-root"), root, QStringLiteral("--dataset"), dataset};
  if (taskOriginals) {
    arguments.append(QStringLiteral("--task-originals"));
    if (overlay) arguments.append(QStringLiteral("--registered-overlay"));
    if (!taskIdentity.isEmpty()) arguments.append({QStringLiteral("--expected-identity"), taskIdentity});
  } else {
    arguments.append({QStringLiteral("--group"), QStringLiteral("sparse/0")});
  }
  process->setArguments(arguments);
  connect(process, &QProcess::readyReadStandardOutput, this, [process, stdoutBytes] {
    *stdoutBytes += process->readAllStandardOutput();
    if (stdoutBytes->size() > 32 * 1024 * 1024) process->kill();
  });
  connect(process, &QProcess::readyReadStandardError, this, [process] { process->readAllStandardError(); });
  connect(process, &QProcess::errorOccurred, this, [this,process](QProcess::ProcessError error) {
    if (error != QProcess::FailedToStart || mCameraPhotoInspection != process) return;
    mCameraPhotoInspection = nullptr;
    process->deleteLater();
    refreshCameraPhotoCaption();
  });
  connect(process, qOverload<int,QProcess::ExitStatus>(&QProcess::finished), this,
      [this,process,stdoutBytes,key,dataset,taskOriginals,taskIdentity](int code, QProcess::ExitStatus status) {
        if (mCameraPhotoInspection != process) return;
        mCameraPhotoInspection = nullptr;
        *stdoutBytes += process->readAllStandardOutput();
        process->deleteLater();
        if (mCameraPhotoLookupKey == key && status == QProcess::NormalExit && code == 0 &&
            stdoutBytes->size() <= 32 * 1024 * 1024) {
          const auto report = QJsonDocument::fromJson(*stdoutBytes).object();
          if (pathsReferToSameLocation(report.value(QStringLiteral("dataset")).toString(), dataset) &&
              (!taskOriginals || report.value(QStringLiteral("photoScope")) == QJsonValue(QStringLiteral("task_originals")))) {
            mCameraPhotoLegacy = !taskOriginals;
            if (taskOriginals) mCameraPhotoTaskReport = report;
            mViewport->setCameraPhotoReview(report, taskIdentity);
          }
        }
        refreshCameraPhotoCaption();
      });
  QTimer::singleShot(30000, process, [process] { if (process->state() != QProcess::NotRunning) process->kill(); });
  process->start();
  refreshCameraPhotoCaption();
}

void MainWindow::startMeshGeneration() {
  if (!ensureProjectRecoveryReady() || mProcessSupervisor.isRunning()) return;
  const QString root = BackendLocator::findRepositoryRoot(QCoreApplication::applicationDirPath(),
                                                          qEnvironmentVariable("GSW_BACKEND_ROOT"));
  const QString worker = QDir(root).filePath(QStringLiteral("native/worker/gsw_worker.py"));
  const QString python = findTrainingPython(root);
  if (root.isEmpty() || !QFileInfo::exists(worker) || python.isEmpty()) {
    showError(QCoreApplication::translate("Workbench", "训练后端不可用"), backendUnavailableMessage(root, worker, python));
    return;
  }
  QString source = loadActiveTrainingJob(mWorkspace.rootPath()).outputSceneRoot;
  const QDir jobs(QDir(mWorkspace.rootPath()).filePath(QStringLiteral(".gsw/jobs")));
  if (source.isEmpty()) {
    for (const auto &file : jobs.entryInfoList({QStringLiteral("training-*.json")}, QDir::Files, QDir::Time)) {
      QFile configFile(file.absoluteFilePath());
      if (!configFile.open(QIODevice::ReadOnly)) continue;
      const auto config = QJsonDocument::fromJson(configFile.readAll()).object();
      const QString candidate = QDir(config.value(QStringLiteral("outputRoot")).toString())
          .filePath(config.value(QStringLiteral("outputScene")).toString());
      if (QFileInfo::exists(QDir(candidate).filePath(QStringLiteral("cfg_args")))) { source = candidate; break; }
    }
  }
  MeshGenerationDialog dialog(source, this);
  dialog.setCameraDatasetPath(mWorkspace.cameraDatasetPath());
  const auto probeEnvironment = pythonProcessEnvironment(python);
  if (probeEnvironment.ready()) dialog.setReconstructionProbe(python,root,probeEnvironment.environment);
  connect(&dialog, &MeshGenerationDialog::reconstructionReviewRequested, this, [this, &dialog, python, root] {
    const auto environment = pythonProcessEnvironment(python);
    if (!environment.ready()) {
      showError(QCoreApplication::translate("Workbench", "Python 运行环境不可用"), runtimeComponentEnvironmentError(environment));
      return;
    }
    const auto config=dialog.configuration();
    ReconstructionReviewDialog review({}, python, root, environment.environment,
        config.value(QStringLiteral("cameraDatasetPath")).toString(), {}, &dialog);
    review.setModelDirectory(config.value(QStringLiteral("modelDirectory")).toString(),
                             config.value(QStringLiteral("iteration")).toInt());
    review.exec();
  });
  if (dialog.exec() != QDialog::Accepted) return;
  QJsonObject config = dialog.configuration();
  if (CameraDatasetInfo::meshGenerationBlocked(config)) {
    showError(QCoreApplication::translate("Workbench", "无法生成网格"),
        QCoreApplication::translate("Workbench", "所选已知相机训练产物尚未通过此网格后端的完整内参与尺度验收。已停止，原模型和编辑保持不变，不会重新求解相机。请使用受支持的原有流程。"));
    return;
  }
  const auto pythonEnvironment = pythonProcessEnvironment(python);
  if (!pythonEnvironment.ready()) {
    showError(QCoreApplication::translate("Workbench", "Python 运行环境不可用"), runtimeComponentEnvironmentError(pythonEnvironment));
    return;
  }
  const bool depthProduct = config.value(QStringLiteral("mode")) == QStringLiteral("gs_depth");
  if (!depthProduct && !confirmDiscardSceneEdits()) return;
  const QString run = QStringLiteral("mesh-%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
  const QString outputRoot = QDir(mWorkspace.rootPath()).filePath(QStringLiteral("output/meshes"));
  config.insert(QStringLiteral("task"), QStringLiteral("mesh"));
  config.insert(QStringLiteral("repositoryRoot"), root);
  config.insert(QStringLiteral("projectRoot"), mWorkspace.rootPath());
  config.insert(QStringLiteral("outputRoot"), outputRoot);
  config.insert(QStringLiteral("runName"), run);
  if (!QDir().mkpath(jobs.absolutePath())) return;
  const QString configurationPath = jobs.filePath(run + QStringLiteral(".json"));
  QSaveFile file(configurationPath);
  if (!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(config).toJson()) < 0 || !file.commit()) {
    showError(QCoreApplication::translate("Workbench", "无法保存生成任务"), file.errorString());
    return;
  }
  const QString name = QCoreApplication::translate("Workbench", depthProduct ? "提取深度几何" : "生成网格") + QStringLiteral(" | ") +
      config.value(QStringLiteral("mode")).toString();
  GenerationExperiment experiment;
  experiment.id = run;
  experiment.pipeline = QStringLiteral("mesh");
  experiment.backend = config.value(QStringLiteral("mode")).toString();
  experiment.displayName = name;
  experiment.configurationPath = configurationPath;
  experiment.outputRoot = QDir(outputRoot).filePath(run);
  experiment.status = QStringLiteral("queued");
  experiment.parameters = config;
  if (!retainGenerationExperiment(experiment)) return;
  mPendingMesh = PendingMesh{name, comparablePath(mWorkspace.rootPath()), QDir(outputRoot).filePath(run), {}};
  mPendingMesh->historyId = run;
  mShowGeneratedMesh = false;
  if (!mProcessSupervisor.start(name, python, {worker, QStringLiteral("--config"), configurationPath},
                                root, pythonEnvironment.environment, true)) {
    mPendingMesh.reset();
    updateGenerationExperiment(mWorkspace.rootPath(), experiment.id, QStringLiteral("failed"));
  }
}

void MainWindow::startTraining() {
  if (mProcessSupervisor.isRunning() || !ensureProjectRecoveryReady()) {
    return;
  }
  const auto previous = loadActiveTrainingJob(mWorkspace.rootPath());
  GenerationHistoryStore history(mWorkspace.rootPath());
  QString historyError;
  if (!history.migrateActiveTraining(&historyError)) {
    showError(QCoreApplication::translate("Workbench", "无法保存实验档案"), historyError);
    return;
  }
  if (mWorkspace.datasetPath().isEmpty()) {
    QMessageBox::information(
        this, QCoreApplication::translate("Workbench", "尚未导入数据集"),
        QCoreApplication::translate("Workbench", "请先导入包含 COLMAP 数据的图像工程。"));
    return;
  }
  const QString root = BackendLocator::findRepositoryRoot(
      QCoreApplication::applicationDirPath(),
      qEnvironmentVariable("GSW_BACKEND_ROOT"));
  const QString workerScript =
      QDir(root).filePath(QStringLiteral("native/worker/gsw_worker.py"));
  const QString python = findTrainingPython(root);
  if (root.isEmpty() || !QFileInfo::exists(workerScript) || python.isEmpty()) {
    showError(QCoreApplication::translate("Workbench", "训练后端不可用"),
              backendUnavailableMessage(root, workerScript, python));
    return;
  }

  const auto pythonEnvironment = pythonProcessEnvironment(python);
  if (!pythonEnvironment.ready()) {
    showError(QCoreApplication::translate("Workbench", "Python 运行环境不可用"), runtimeComponentEnvironmentError(pythonEnvironment));
    return;
  }
  const QString defaultOutputRoot =
      QDir(mWorkspace.rootPath()).filePath(QStringLiteral("output"));
  QString suggestedExperiment = mWorkspace.projectName();
  for (int number = 2; QFileInfo::exists(QDir(defaultOutputRoot).filePath(managedStorageName(suggestedExperiment))); ++number)
    suggestedExperiment = QCoreApplication::translate("Workbench", "%1 · 实验 %2").arg(mWorkspace.projectName(), QString::number(number));
  TrainingDialog dialog(mWorkspace.datasetPath(), suggestedExperiment,
                        defaultOutputRoot,
                        hasRecognizedTrainingScene(mWorkspace.datasetPath()),
                        twoDgsAvailable(root), this);
  if (!mWorkspace.cameraDatasetInfo().isEmpty()) dialog.setCameraDatasetReference(
      mWorkspace.cameraDatasetPath(), mWorkspace.cameraDatasetIdentity(), mWorkspace.cameraPosePolicy());
  QString requestError;
  const auto savedRequest = TrainingRequestStore(mWorkspace.rootPath(), mWorkspace.datasetPath(),
      mWorkspace.cameraDatasetIdentity()).load(&requestError);
  if (!requestError.isEmpty()) {
    appendTaskEvent(QCoreApplication::translate("Workbench", "无法读取此数据集保存的训练设置：%1；不会使用其他数据集的设置。")
        .arg(requestError));
  } else if (!savedRequest.isEmpty()) {
    const bool contextChanged = savedRequest.value(QStringLiteral("contextPosePolicy")).toString() !=
        dialog.configuration().posePolicy;
    if (!dialog.setConfigurationDocument(savedRequest, true))
      appendTaskEvent(QCoreApplication::translate("Workbench", "保存的训练设置不适用于当前相机策略或包含无效值；当前参数保持不变。"));
    else if (contextChanged)
      appendTaskEvent(QCoreApplication::translate("Workbench", "已恢复手动训练参数；当前输入的相机策略、分辨率策略与倍率保持不变，不会自动运行 SfM。"));
  }
  dialog.setReconstructionProbe(python, root, pythonEnvironment.environment);
  connect(&dialog, &TrainingDialog::reconstructionReviewRequested, this,
      [&dialog, python, root, environment = pythonEnvironment.environment](const QString &dataset,
          const QString &camera, const QString &identity) {
    ReconstructionReviewDialog review(dataset, python, root, environment, camera, identity, &dialog);
    review.exec();
  });
  dialog.setInitializationWorkspace(mWorkspace.rootPath());
  const QString initializationProjectRoot = comparablePath(mWorkspace.rootPath());
  connect(&dialog, &TrainingDialog::initializationVersionCreated, this,
      [this, &dialog, initializationProjectRoot](const QString &path, const QJsonObject &summary,
                                               const QString &inputIdentity) {
    if (adoptInitializationVersion(path, summary, inputIdentity, initializationProjectRoot))
      dialog.useInitializationDataset(path, summary.value(QStringLiteral("dataIdentity")).toString());
  });
  if (dialog.exec() != QDialog::Accepted) {
    return;
  }
  if (!TrainingRequestStore(mWorkspace.rootPath(), mWorkspace.datasetPath(),
      mWorkspace.cameraDatasetIdentity()).save(dialog.configurationDocument(), &requestError)) {
    showError(QCoreApplication::translate("Workbench", "无法保存训练设置"), requestError);
    return;
  }
  const TrainingConfiguration config = dialog.configuration();
  const QString outputDirectory = QDir(config.outputRoot).filePath(config.outputStorageName);
  for (const auto &existing : history.records()) {
    if (!pathsReferToSameLocation(existing.outputRoot, outputDirectory)) continue;
    showError(QCoreApplication::translate("Workbench", "实验输出位置已占用"),
        QCoreApplication::translate("Workbench", "此输出目录已关联实验“%1”。为保留它的参数、成果和完整续训状态，请为新实验使用不同名称或目录。")
            .arg(existing.displayName));
    return;
  }
  if (dialog.effectiveRunColmap()) {
    QStringList affected;
    for (const auto &existing : history.records()) {
      if (pathsReferToSameLocation(existing.datasetPath, mWorkspace.datasetPath()) &&
          history.resumeAvailability(existing.id).available)
        affected.append(existing.displayName);
    }
    if (!affected.isEmpty() && QMessageBox::warning(this,
        QCoreApplication::translate("Workbench", "重建变更影响旧实验续训"),
        QCoreApplication::translate("Workbench", "本次会更新同一数据集的图像或相机重建。以下实验的完整检查点将保留，但源数据改变后可能无法续训：\n%1\n\n如需保留可续训输入，请取消并使用独立数据集。仍要继续吗？")
            .arg(affected.join(QLatin1Char('\n'))),
        QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) return;
  }

  if (!confirmDiscardSceneEdits()) {
    return;
  }

  statusBar()->showMessage(
      QCoreApplication::translate("Workbench", "正在预检 %1 训练环境…").arg(config.backend.toUpper()));
  QApplication::setOverrideCursor(Qt::WaitCursor);
  const TrainingEnvironmentProbeResult preflight =
      TrainingEnvironmentProbe::run(python, root, mWorkspace.datasetPath(),
                                    config.backend, dialog.effectiveRunColmap(),
                                    pythonEnvironment.environment, 60000,
                                    {config.posePolicy, config.cameraDatasetPath, config.cameraDatasetIdentity,
                                     config.resolutionPolicy, config.resolution});
  QApplication::restoreOverrideCursor();
  statusBar()->clearMessage();
  if (!preflight.ready) {
    const QString guidance =
        preflight.policyBlocked
            ? QCoreApplication::translate("Workbench", "\n\n这是系统级企业应用控制限制，需要管理员允许或"
                             "签名被拦截的运行库；"
                             "桌面端不会绕过安全策略。")
            : QString();
    showError(QCoreApplication::translate("Workbench", "%1 训练环境不可用").arg(config.backend.toUpper()),
              QCoreApplication::translate("Workbench", "所选 Python：%1\n\n%2%3")
                  .arg(preflight.python, preflight.errorMessage, guidance));
    return;
  }
  if (!preflight.reconstructionWarning.isEmpty()) {
    appendTaskEvent(preflight.reconstructionWarning);
  }
  appendTaskEvent(QCoreApplication::translate("Workbench", "训练预检通过：%1 张图像，%2，CUDA：%3")
                      .arg(preflight.imageCount)
                      .arg(dialog.reconstructionDecisionText())
                      .arg(preflight.cudaDevice));

  const QString jobsRoot =
      QDir(mWorkspace.rootPath()).filePath(QStringLiteral(".gsw/jobs"));
  const QString trainingJobStore =
      QDir(jobsRoot).filePath(QStringLiteral("training"));
  if (!QDir().mkpath(trainingJobStore)) {
    showError(QCoreApplication::translate("Workbench", "无法创建任务目录"),
              QDir::toNativeSeparators(trainingJobStore));
    return;
  }

  QJsonObject trainOptions;
  trainOptions.insert(QStringLiteral("iterations"), config.iterations);
  trainOptions.insert(QStringLiteral("resolution"), config.resolution);
  QJsonObject workerConfig;
  workerConfig.insert(QStringLiteral("projectRoot"), mWorkspace.rootPath());
  workerConfig.insert(QStringLiteral("nativeCheckpoint"), true);
  const QString previewRun = QUuid::createUuid().toString(QUuid::Id128);
  workerConfig.insert(QStringLiteral("observationRunId"), previewRun);
  workerConfig.insert(QStringLiteral("repositoryRoot"), QDir::cleanPath(root));
  workerConfig.insert(QStringLiteral("datasetPath"),
                      QDir::cleanPath(mWorkspace.datasetPath()));
  workerConfig.insert(QStringLiteral("outputRoot"),
                      QDir::cleanPath(config.outputRoot));
  workerConfig.insert(QStringLiteral("outputScene"), config.outputStorageName);
  workerConfig.insert(QStringLiteral("outputDisplayName"), config.outputScene);
  workerConfig.insert(QStringLiteral("scene"),
                      QStringLiteral("native-project"));
  workerConfig.insert(QStringLiteral("backend"), config.backend);
  workerConfig.insert(QStringLiteral("quality"), config.quality);
  workerConfig.insert(QStringLiteral("runColmap"), config.runColmap);
  workerConfig.insert(QStringLiteral("posePolicy"), config.posePolicy);
  workerConfig.insert(QStringLiteral("cameraDatasetPath"), config.cameraDatasetPath);
  workerConfig.insert(QStringLiteral("cameraDatasetIdentity"), config.cameraDatasetIdentity);
  workerConfig.insert(QStringLiteral("resolutionPolicy"), config.resolutionPolicy);
  workerConfig.insert(QStringLiteral("overwrite"), config.overwrite);
  workerConfig.insert(QStringLiteral("jobStore"),
                      QDir::cleanPath(trainingJobStore));
  workerConfig.insert(QStringLiteral("colmapOptions"), QJsonObject());
  workerConfig.insert(QStringLiteral("trainOptions"), trainOptions);
  workerConfig.insert(QStringLiteral("runtimeOptions"), config.runtimeOptions);
  if (!config.qualityPlan.isEmpty())
    workerConfig.insert(QStringLiteral("qualityPlan"), config.qualityPlan);
  workerConfig.insert(QStringLiteral("reconstructionPreflight"), dialog.reconstructionSummary().report);

  const QString configPath = QDir(jobsRoot).filePath(
      QStringLiteral("training-%1.json")
          .arg(QUuid::createUuid().toString(QUuid::WithoutBraces)));
  QSaveFile configFile(configPath);
  if (!configFile.open(QIODevice::WriteOnly) ||
      configFile.write(
          QJsonDocument(workerConfig).toJson(QJsonDocument::Indented)) < 0 ||
      !configFile.commit()) {
    showError(QCoreApplication::translate("Workbench", "无法保存训练任务"), configFile.errorString());
    return;
  }

  const QString taskName = config.outputScene + QStringLiteral(" | ") + QCoreApplication::translate("Workbench", "%1 训练 | %2 | %3 次迭代")
                               .arg(config.backend.toUpper(), config.quality)
                               .arg(config.iterations);
  const QString resultId = QUuid::createUuid().toString(QUuid::WithoutBraces);
  GenerationExperiment experiment;
  experiment.id = resultId;
  experiment.pipeline = QStringLiteral("training");
  experiment.backend = config.backend;
  experiment.displayName = config.outputScene;
  experiment.datasetPath = mWorkspace.datasetPath();
  experiment.configurationPath = configPath;
  experiment.outputRoot = outputDirectory;
  experiment.resultSceneId = resultId;
  experiment.status = QStringLiteral("queued");
  experiment.parameters = workerConfig;
  if (!retainGenerationExperiment(experiment)) return;
  QString recoveryRecordError;
  if (!saveActiveTrainingJob(
          mWorkspace.rootPath(),
          ActiveTrainingJob{configPath, outputDirectory, false, resultId},
          &recoveryRecordError)) {
    updateGenerationExperiment(mWorkspace.rootPath(), experiment.id, QStringLiteral("failed"));
    showError(QCoreApplication::translate("Workbench", "无法保存训练恢复信息"), recoveryRecordError);
    return;
  }
  mPendingTraining = PendingTraining{
      taskName, comparablePath(mWorkspace.rootPath()),
      comparablePath(mWorkspace.datasetPath()), outputDirectory,
      config.backend, config.iterations, resultId, previous};
  mPendingTraining->photoCameraDatasetIdentity = config.posePolicy == QStringLiteral("locked")
      ? config.cameraDatasetIdentity : QString();
  mPendingTraining->observation = TrainingObservationAdmission(previewRun, config.backend,
      mPendingTraining->photoCameraDatasetIdentity, outputDirectory);
  mPendingTraining->historyId = experiment.id;
  mPauseRequested = false;
  mLiveReconstructionPreviewPath.clear();
  mLiveReconstructionDatasetPath.clear();
  mLiveReconstructionPointCount = 0;
  mLastReconstructionPreviewIteration = -1;
  const QString logPath = QDir(QFileInfo(configPath).absolutePath()).filePath(
      QStringLiteral("l-%1.log").arg(QUuid::createUuid().toString(QUuid::WithoutBraces)));
  const bool started = mProcessSupervisor.startPersistentTraining(
      taskName, python, {workerScript, QStringLiteral("--config"), configPath},
      root, pythonEnvironment.environment, logPath, trainingJobStore);
  if (!started) {
    mPendingTraining.reset();
    updateGenerationExperiment(mWorkspace.rootPath(), experiment.id, QStringLiteral("failed"));
    QString clearError;
    const bool rolledBack = restoreActiveTrainingJobAfterLaunchFailure(
        mWorkspace.rootPath(), previous, &clearError);
    if (!rolledBack) {
      appendTaskEvent(
          QCoreApplication::translate("Workbench", "训练未启动，恢复标记清理失败：%1").arg(clearError));
    }
    QMessageBox::information(this, QCoreApplication::translate("Workbench", "任务繁忙"),
                             QCoreApplication::translate("Workbench", "请等待当前任务结束后再试。"));
  } else {
    appendTaskEvent(QCoreApplication::translate("Workbench", "训练配置已保存：%1")
                        .arg(QDir::toNativeSeparators(configPath)));
  }
}

void MainWindow::updateWorkspaceUi() {
  // Visibility can also be restored by document/recovery commands. Preserve
  // the tree's independent selection while the viewport drops hidden IDs from
  // its transform selection, not just when a specific eye QAction is used.
  const auto objects = mWorkspace.sceneObjects();
  bool visibilityMutation = objects.size() == mViewport->sceneObjectCount();
  bool flagsChanged = false;
  for (const auto &object : objects) {
    bool existsInTree = false;
    for (QTreeWidgetItemIterator it(mProjectTree); *it; ++it)
      if ((*it)->data(0, Qt::UserRole + 2).toString() == object.id) { existsInTree = true; break; }
    visibilityMutation &= existsInTree;
    flagsChanged |= object.visible != mViewport->sceneObjectVisible(object.id);
  }
  visibilityMutation &= flagsChanged;
  QScopedValueRollback<bool> preserveTree(mPreserveProjectTree,
      mPreserveProjectTree || visibilityMutation);
  QScopedValueRollback<bool> preserveSelection(mPreserveSceneTreeSelection,
      mPreserveSceneTreeSelection || visibilityMutation);
  if (!mLiveReconstructionPreviewPath.isEmpty() &&
      !pathsReferToSameLocation(mWorkspace.datasetPath(),
                                mLiveReconstructionDatasetPath)) {
    mLiveReconstructionPreviewPath.clear();
    mLiveReconstructionDatasetPath.clear();
    mLiveReconstructionPointCount = 0;
    mLastReconstructionPreviewIteration = -1;
  }
  rebuildProjectTree();
  const QString projectName = mWorkspace.hasProject()
                                  ? mWorkspace.projectName()
                                  : QCoreApplication::translate("Workbench", "未打开工程");
  mViewport->setProjectLabel(projectName);
  if (mPendingTraining.has_value() && !mLiveTrainingPreviewPath.isEmpty()) {
    mViewport->setPreviewScene(mLiveTrainingPreviewPath,
                        mLiveTrainingGaussianCount, mLiveTrainingPreviewIntegrity);
  } else if (!mPendingTraining && mWorkspace.sceneObjects().isEmpty() &&
             !mLiveReconstructionPreviewPath.isEmpty() &&
             QFileInfo::exists(mLiveReconstructionPreviewPath) &&
             pathsReferToSameLocation(mWorkspace.datasetPath(),
                                      mLiveReconstructionDatasetPath)) {
    mViewport->setPreviewScene(mLiveReconstructionPreviewPath,
                        mLiveReconstructionPointCount);
  } else {
    mViewport->setSceneObjects(mWorkspace.sceneObjects(), mWorkspace.activeSceneId());
  }
  applyWorkspaceGridSettings();
  // A snapshot can change the transform without changing the active layer
  // or its path. Read the viewport only after it has applied the new pose.
  updateInspector();
  if (mWorkspace.sceneObjects().isEmpty() && mViewport->scenePath().isEmpty() &&
      !mViewport->trainingGpuPreviewActive()) {
    mRendererStatusPhase = RendererStatusPhase::Normal;
    mRendererPreviewPrimitiveCount = -1;
    mRendererShowGpuNotice = false;
  }
  refreshRendererStatus();
  mProjectStatus->setText(
      projectName +
      (mWorkspace.isModified() ? QStringLiteral(" *") : QString()) +
      (mWorkspace.hasPendingDataMigration()
           ? QCoreApplication::translate("Workbench", " · 数据迁移待完成")
           : QString()) +
      (mRecoveryBlocked ? QCoreApplication::translate("Workbench", " · 导入恢复待处理") : QString()));
  setWindowTitle(QStringLiteral("%1[*]").arg(projectName));
  updateActionAvailability();
}

void MainWindow::updateTaskLabels() {
  for (int row = 0; row < mTaskTable->rowCount(); ++row) {
    auto *state = mTaskTable->item(row, 0);
    if (!state) continue;
    const QString key = state->data(Qt::UserRole + 31).toString();
    if (!key.isEmpty()) state->setForeground(taskStateColor(key));
    if (!key.isEmpty()) state->setText(key == QStringLiteral("starting")
        ? QCoreApplication::translate("Workbench", "正在启动") : key == QStringLiteral("running")
        ? QCoreApplication::translate("Workbench", "运行中") : workerStageLabel(key));
    if (auto *name = mTaskTable->item(row, 1); name && name->data(Qt::UserRole + 32).isValid()) {
      const QString method = name->data(Qt::UserRole + 32).toString();
      name->setText(QCoreApplication::translate("Workbench", "生成网格") +
          (method.isEmpty() ? QString() : QStringLiteral(" | ") + method));
    }
    if (auto *name = mTaskTable->item(row, 1); name && name->data(Qt::UserRole + 37).isValid())
      name->setText(QCoreApplication::translate("Workbench", "批量训练正在运行：%1")
          .arg(name->data(Qt::UserRole + 37).toString()));
    if (auto record = taskRecordForRow(row)) {
      if (const auto *name = mTaskTable->item(row, 1)) record->setName(name->text());
    }
    if (auto *detail = mTaskTable->item(row, 3); detail && detail->data(Qt::UserRole + 34).isValid()) {
      QString text = QCoreApplication::translate("Workbench", detail->data(Qt::UserRole + 34).toString().toUtf8().constData());
      for (const auto &argument : detail->data(Qt::UserRole + 35).toList()) text = text.arg(argument.toString());
      detail->setText(text);
    }
    if (auto *detail = mTaskTable->item(row, 3); detail && detail->data(Qt::UserRole + 36).isValid())
      detail->setText(CameraDatasetInfo::importErrorText(detail->data(Qt::UserRole + 36).toString()));
  }
  if (mProcessSupervisor.isRunning() && mActiveTaskRow >= 0 && mLastWorkerStatus && mActiveTaskRow < mTaskTable->rowCount()) {
    const auto &status = *mLastWorkerStatus;
    QString detail = workerStageLabel(status.stage);
    if (status.previewKind == QStringLiteral("colmap_sparse") && status.gaussianCount)
      detail += QCoreApplication::translate("Workbench", " · 稀疏点 %1").arg(*status.gaussianCount);
    if (status.progressPercent) detail += QStringLiteral(" · %1%").arg(*status.progressPercent);
    if (auto *item = mTaskTable->item(mActiveTaskRow, 3)) item->setText(detail);
  }
}

void MainWindow::retranslateUi() {
  // Presentation only. Do not call updateWorkspaceUi(): it can replace a live
  // training scene and reset transforms. Preserve all tree interaction state.
  // Refresh the translated diagnostic without re-emitting camera/coordinate
  // data changes, which reapply saved transforms and rebuild interaction state.
  mCameraTrajectoryError = mViewport->cameraTrajectoryError();
  const QSignalBlocker treeSignals(mProjectTree);
  const int scroll = mProjectTree->verticalScrollBar()->value();
  const int horizontalScroll = mProjectTree->horizontalScrollBar()->value();
  const auto keyFor = [](QTreeWidgetItem *item) {
    QStringList rows;
    while (item) {
      auto *parent = item->parent();
      rows.prepend(QString::number(parent ? parent->indexOfChild(item) : 0));
      item = parent;
    }
    return rows.join(QLatin1Char('/'));
  };
  QSet<QString> expanded;
  QSet<QString> selected;
  const QString current = keyFor(mProjectTree->currentItem());
  for (QTreeWidgetItemIterator it(mProjectTree); *it; ++it) {
    if ((*it)->isExpanded()) expanded.insert(keyFor(*it));
    if ((*it)->isSelected()) selected.insert(keyFor(*it));
  }
  rebuildProjectTree();
  for (QTreeWidgetItemIterator it(mProjectTree); *it; ++it) {
    const QString key = keyFor(*it);
    (*it)->setExpanded(expanded.contains(key));
    (*it)->setSelected(selected.contains(key));
    if (key == current) mProjectTree->setCurrentItem(*it, 0, QItemSelectionModel::NoUpdate);
  }
  mProjectTree->verticalScrollBar()->setValue(scroll);
  mProjectTree->horizontalScrollBar()->setValue(horizontalScroll);
  updateInspector();
  updateTaskLabels();
  mShownHistoryPosition = -1;
  updateEditActions();
  refreshRendererStatus();
  updateScaleStatus();
  const QString name = mWorkspace.hasProject() ? mWorkspace.projectName()
      : QCoreApplication::translate("Workbench", "未打开工程");
  mProjectStatus->setText(name + (mWorkspace.isModified() ? QStringLiteral(" *") : QString())
      + (mWorkspace.hasPendingDataMigration() ? QCoreApplication::translate("Workbench", " · 数据迁移待完成") : QString())
      + (mRecoveryBlocked ? QCoreApplication::translate("Workbench", " · 导入恢复待处理") : QString()));
  setWindowTitle(QStringLiteral("%1[*]").arg(name));
  AppTheme::apply(*qApp, mUiScalePercent, false);
  updateDockMetrics();
  mViewport->update();
}

void MainWindow::updateActionAvailability() {
  const bool running = mProcessSupervisor.isRunning();
  const bool hasProject = mWorkspace.hasProject();
  const bool workspaceReady = hasProject && !mRecoveryBlocked;
  const bool externalWriter = !running && hasProject && (ProcessSupervisor::hasUnfinishedTraining(
      QDir(mWorkspace.rootPath()).filePath(QStringLiteral(".gsw/jobs/training"))) || ProcessSupervisor::hasUnfinishedBatches(mWorkspace.rootPath()));
  const bool dataEntryReady = !running && !externalWriter && (!hasProject || !mRecoveryBlocked);

  mNewProjectAction->setEnabled(!running);
  mOpenProjectAction->setEnabled(!running);
  mStopAction->setEnabled(running);
  updateTrainingActions();
  mSaveAction->setEnabled(workspaceReady);
  mSaveAsAction->setEnabled(
      workspaceReady && (!running || !mWorkspace.hasPendingDataMigration()));
  mSnapshotHistoryAction->setEnabled(
      workspaceReady && !mWorkspace.projectFilePath().isEmpty());
  mImportDatasetAction->setEnabled(dataEntryReady);
  mImportDatasetDirectoryAction->setEnabled(dataEntryReady);
  mImportCameraDatasetAction->setEnabled(dataEntryReady);
  mAttachDatasetAction->setEnabled(dataEntryReady);
  mImportSceneAction->setEnabled(dataEntryReady);
  mImportTextColumnsAction->setEnabled(dataEntryReady);
  mExportCoordinateReportAction->setEnabled(
      mViewport->sceneCoordinates().valid);
  mReloadModelMetadataAction->setEnabled(!mViewport->scenePath().isEmpty());
  mExportModelAction->setEnabled(!running && !mRecoveryBlocked && mViewport->canOpenModelExport());
  mSourceCloudCropAction->setEnabled(canCropSourceCloud());
  mModelBasePlaneAction->setEnabled(mViewport->sceneCoordinates().valid);
  mWorldZeroPlaneAction->setEnabled(mViewport->sceneCoordinates().valid);
  const bool cleanupReady =
      !running && !externalWriter && workspaceReady && !mWorkspace.hasPendingDataMigration();
  mClearDatasetAction->setEnabled(
      cleanupReady && !mWorkspace.datasetPath().isEmpty());
  const bool hasReconstruction =
      mWorkspace.hasManagedReconstructionData() ||
      hasColmapWorkingData(mWorkspace.datasetPath()) ||
      hasRecognizedColmapScene(mWorkspace.datasetPath());
  mClearReconstructionAction->setEnabled(cleanupReady && hasReconstruction);
  mClearSceneAction->setEnabled(
      cleanupReady && !mWorkspace.scenePath().isEmpty());
  mClearTasksAction->setEnabled(!running);
  mReconstructAction->setEnabled(!running && !externalWriter && workspaceReady &&
                                 !mWorkspace.datasetPath().isEmpty());
  mTrainAction->setEnabled(!running && !externalWriter && workspaceReady &&
                           !mWorkspace.datasetPath().isEmpty());
  mGenerateMeshAction->setEnabled(!running && !externalWriter && workspaceReady);
  mExistingTrainingAction->setEnabled(true);
  mGenerationHistoryAction->setEnabled(!running && workspaceReady);
  mPausePreviewAction->setEnabled(mViewport->hasProcessingPreview() ||
      (running && (mPendingTraining || mPendingReconstruction || mPendingMesh)));
  updateSceneVisibilityActions();
  updateEditActions();
}

QVector3D MainWindow::workspaceTranslationForViewport() const {
  const SceneCoordinateInfo &coordinates = mViewport->sceneCoordinates();
  const double scale = coordinates.valid &&
                               std::isfinite(coordinates.displayScale) &&
                               coordinates.displayScale > 0.0
                           ? coordinates.displayScale
                           : 1.0;
  return mWorkspace.sceneTranslation() * static_cast<float>(scale);
}

QVector3D MainWindow::viewportTranslationForWorkspace(
    const QVector3D &translation) const {
  const SceneCoordinateInfo &coordinates = mViewport->sceneCoordinates();
  const double scale = coordinates.valid &&
                               std::isfinite(coordinates.displayScale) &&
                               coordinates.displayScale > 0.0
                           ? coordinates.displayScale
                           : 1.0;
  return translation / static_cast<float>(scale);
}

void MainWindow::updateInspector() {
  mProjectNameValue->setText(mWorkspace.hasProject() ? mWorkspace.projectName()
                                                     : QStringLiteral("-"));
  mProjectRootValue->setText(
      mWorkspace.isUntitled() ? QCoreApplication::translate("Workbench", "尚未保存（首次保存时选择位置）")
                              : compactPath(mWorkspace.rootPath()));
  mDatasetValue->setText(compactPath(mWorkspace.datasetPath()));
  mDatasetNameValue->setText(mWorkspace.datasetPath().isEmpty() ? QStringLiteral("-")
      : managedDisplayName(mWorkspace.datasetPath()));
  mImageCountValue->setText(
      mWorkspace.datasetPath().isEmpty()
          ? QStringLiteral("-")
          : QCoreApplication::translate("Workbench", "%1 张").arg(mWorkspace.imageCount()));
  if (mCameraDatasetInfoValue) {
    const auto modelCoordinates=mViewport->sceneCoordinates();
    mCameraDatasetInfoValue->setText(mWorkspace.cameraDatasetInfo().isEmpty()
      ? !modelCoordinates.provenance.isEmpty() && modelCoordinates.valid
          ? QCoreApplication::translate("Workbench", "模型尺度：%1；%2（独立于未关联的数据集）")
              .arg(sceneLengthUnitDescription(modelCoordinates),modelCoordinates.scaleStatus)
          : QCoreApplication::translate("Workbench", "普通 SfM 流程；未声明绝对尺度")
      : CameraDatasetInfo::summaryText(mWorkspace.cameraDatasetInfo()));
  }
  mSceneValue->setText(compactPath(mWorkspace.scenePath()));
  const auto origin = glbImport::layers(mWorkspace).value(mWorkspace.activeSceneId()).toObject();
  mSceneValue->setToolTip(origin.isEmpty() ? QDir::toNativeSeparators(mWorkspace.scenePath())
      : glbImport::description(origin, mWorkspace.activeSceneId(), mWorkspace.scenePath()));
  const PlyMetadata metadata = mWorkspace.sceneMetadata();
  mGaussianCountValue->setText(
      metadata.valid
          ? metadata.looksLikeMesh()
                ? QCoreApplication::translate("Workbench", "%1 顶点 | %2 面")
                      .arg(metadata.vertexCount)
                      .arg(metadata.faceCount)
                : QStringLiteral("%1").arg(metadata.vertexCount)
          : QStringLiteral("-"));
  mPlyFormatValue->setText(metadata.valid
                               ? QStringLiteral("%1 | %2 | %3")
                                     .arg(metadata.format,
                                          metadata.looksLikeGaussianSplat()
                                              ? QCoreApplication::translate("Workbench", "Gaussian Splat")
                                              : metadata.looksLikeMesh()
                                                    ? QCoreApplication::translate("Workbench", "PLY 网格")
                                                    : QCoreApplication::translate("Workbench", "PLY 点云"),
                                          formatFileSize(metadata.fileSize))
                               : QStringLiteral("-"));
  const SceneCoordinateInfo &coordinates = mViewport->sceneCoordinates();
  mSceneCoordinateRelationValue->setText(mViewport->sceneCoordinateSummary());
  mSceneCoordinateRelationValue->setToolTip(mViewport->sceneCoordinateDetail());
  QVector3D translation = mWorkspace.sceneTranslation();
  QQuaternion rotation = mWorkspace.sceneRotation();
  QVector3D scale = mWorkspace.sceneScale();
  if (!mWorkspace.scenePath().isEmpty() &&
      pathsReferToSameLocation(mViewport->scenePath(),
                               mWorkspace.scenePath())) {
    translation = viewportTranslationForWorkspace(mViewport->modelTranslation());
    rotation = mViewport->modelRotation();
    scale = mViewport->modelScale();
  }
  const QVector3D euler = rotation.toEulerAngles();
  const QString rotationText =
      QCoreApplication::translate("Workbench", "旋转 X %1° | Y %2° | Z %3°")
          .arg(euler.x(), 0, 'f', 2)
          .arg(euler.y(), 0, 'f', 2)
          .arg(euler.z(), 0, 'f', 2);
  const QString scaleText = QCoreApplication::translate("Workbench", "缩放 X %1 | Y %2 | Z %3")
                                .arg(scale.x(), 0, 'g', 6)
                                .arg(scale.y(), 0, 'g', 6)
                                .arg(scale.z(), 0, 'g', 6);
  const QString selectionText = mViewport->selectedModelCount() > 1
      ? QCoreApplication::translate("Workbench", "\n已选中 %1 个模型 · 上方为当前模型属性").arg(mViewport->selectedModelCount())
      : mModelSelected ? QCoreApplication::translate("Workbench", " · 已选中") : QString();
  if (coordinates.valid) {
    mSceneTransformValue->setText(
        QCoreApplication::translate("Workbench", "位置 X %1 | Y %2 | Z %3\n%4\n%5%6")
            .arg(formatSceneLength(translation.x(), coordinates),
                  formatSceneLength(translation.y(), coordinates),
                  formatSceneLength(translation.z(), coordinates),
                  rotationText, scaleText,
                  selectionText));
  } else {
    mSceneTransformValue->setText(
        QCoreApplication::translate("Workbench", "位置 X %1 | Y %2 | Z %3\n%4\n%5%6")
            .arg(translation.x(), 0, 'g', 7)
            .arg(translation.y(), 0, 'g', 7)
            .arg(translation.z(), 0, 'g', 7)
            .arg(rotationText)
            .arg(scaleText)
            .arg(selectionText));
  }
  if (coordinates.valid) {
    mCoordinateSystemValue->setText(
        coordinates.coordinateReferenceSystem.isEmpty()
            ? QCoreApplication::translate("Workbench", "未声明（局部/任意坐标）")
            : coordinates.coordinateReferenceSystem);
    mCoordinateSystemValue->setToolTip(
        coordinates.coordinateReferenceSystem);
    mSceneUnitValue->setText(
        QCoreApplication::translate("Workbench", "%1 | 源坐标 %2")
            .arg(sceneLengthUnitDescription(coordinates),
                 coordinates.sourceUsesFloat64 ? QStringLiteral("float64")
                                               : QStringLiteral("float32")));
    mSceneUnitValue->setToolTip(
        !coordinates.provenance.isEmpty()
            ? (sceneMetresPerCoordinate(coordinates).has_value()
                ? QCoreApplication::translate("Workbench", "当前模型每坐标单位对应 %1 m；源单位 %2，尺度状态 %3，数据身份 %4。比例来自与此 PLY 校验和匹配的变换链，不把训练坐标直接当米。")
                    .arg(QString::number(*sceneMetresPerCoordinate(coordinates), 'g', 15),
                         coordinates.sourceUnit, coordinates.scaleStatus, coordinates.dataIdentity)
                : QCoreApplication::translate("Workbench", "当前模型保留任意单位；尺度状态 %1，数据身份 %2。记录存在不等于具有公制依据，不擅自换算为米。")
                    .arg(coordinates.scaleStatus, coordinates.dataIdentity))
            : coordinates.unitDeclared
            ? QCoreApplication::translate("Workbench", "单位由 PLY 元数据或同名 .prj 辅助信息识别。")
            : QCoreApplication::translate("Workbench", "PLY 标准没有强制单位字段；本文件未声明单位，数值按原始单位 u 显示，不擅自换算为米。"));
    mSceneCenterValue->setText(
        formatSceneVector(coordinates.globalCenter(), coordinates));
    mSceneSizeValue->setText(formatSceneSize(coordinates));
    mSceneBoundsValue->setText(
        QCoreApplication::translate("Workbench", "最小  %1\n最大  %2")
            .arg(formatSceneVector(coordinates.globalMinimum, coordinates),
                 formatSceneVector(coordinates.globalMaximum, coordinates)));
    const SceneCoordinate3D shift = coordinates.displayShift;
    const bool shifted = coordinates.automaticDisplayShift ||
                         shift.x != 0.0 || shift.y != 0.0 || shift.z != 0.0 ||
                         coordinates.displayScale != 1.0;
    mDisplayShiftValue->setText(
        shifted
            ? QStringLiteral("T=(%1, %2, %3), S=%4%5")
                  .arg(QString::number(shift.x, 'g', 12),
                       QString::number(shift.y, 'g', 12),
                       QString::number(shift.z, 'g', 12),
                       QString::number(coordinates.displayScale, 'g', 12),
                       coordinates.automaticDisplayShift
                           ? QCoreApplication::translate("Workbench", "（自动精度保护）")
                           : QString())
            : QCoreApplication::translate("Workbench", "无（原始坐标直接显示）"));
    AppLanguage::bind(mDisplayShiftValue, "toolTip", AppLanguage::source("仅影响 GPU 显示：local = (global + T) × S；原始文件与报告仍使用 global 坐标。"));
    mReferencePlaneValue->setText(mViewport->referencePlaneDescription());
  } else {
    for (QLabel *label :
         {mCoordinateSystemValue, mSceneUnitValue, mSceneCenterValue,
          mSceneSizeValue, mSceneBoundsValue, mDisplayShiftValue,
          mReferencePlaneValue}) {
      label->setText(QStringLiteral("-"));
      label->setToolTip(QString());
    }
  }
  if (mCameraCount > 0) {
    const QString sourceName = mCameraSourcePath.isEmpty()
                                   ? QStringLiteral("cameras.json")
                                   : QFileInfo(mCameraSourcePath).fileName();
    QStringList details;
    details.append(QCoreApplication::translate("Workbench", "%1 个").arg(mCameraCount));
    if (mInvalidCameraCount > 0) {
      details.append(QCoreApplication::translate("Workbench", "跳过 %1").arg(mInvalidCameraCount));
    }
    if (mCameraDisplayDecimated) {
      details.append(QCoreApplication::translate("Workbench", "抽稀显示"));
    }
    details.append(sourceName);
    mCameraCountValue->setText(details.join(QStringLiteral(" | ")));
    QString tooltip = QDir::toNativeSeparators(mCameraSourcePath);
    if (mInvalidCameraCount > 0) {
      tooltip +=
          QCoreApplication::translate("Workbench", "\n已跳过 %1 个无效相机条目").arg(mInvalidCameraCount);
    }
    mCameraCountValue->setToolTip(tooltip);
  } else if (!mCameraTrajectoryError.isEmpty()) {
    mCameraCountValue->setText(QCoreApplication::translate("Workbench", "不可用 | 查看日志"));
    mCameraCountValue->setToolTip(mCameraTrajectoryError);
  } else {
    mCameraCountValue->setText(QStringLiteral("-"));
    mCameraCountValue->setToolTip(QString());
  }
}

void MainWindow::appendLog(const QString &text) {
  // Keep raw logs intact. Import errors may come from either the worker
  // entrance or its staging transaction. Retain them for language changes.
  if (mPendingDatasetImport &&
      ((text.contains(QLatin1StringView("[worker] Fatal error:")) &&
        text.contains(QRegularExpression(QStringLiteral("\\btrajectory_[a-z_]+\\b")))) ||
       text.contains(QLatin1StringView("[worker] Media import failed: camera_invalid_output_path:")) ||
       text.contains(QLatin1StringView("[worker] Media import failed: trajectory_invalid_path:"))))
    mPendingDatasetImport->cameraImportError = text.trimmed();
  if (mActiveTaskRow >= 0 && mActiveTaskRow < mTaskTable->rowCount() &&
      text.contains(QRegularExpression(QStringLiteral("\\b(?:camera_solve|colmap)_path_budget_exceeded\\b")))) {
    // The source diagnostic remains unchanged in the log. Keep its separate
    // presentation binding so language changes can refresh actionable guidance.
    auto *detail = mTaskTable->item(mActiveTaskRow, 3);
    detail->setData(Qt::UserRole + 36, text.trimmed());
    detail->setText(CameraDatasetInfo::importErrorText(text.trimmed()));
  }
  const QString line = text.endsWith(QLatin1Char('\n')) ? text : text + QLatin1Char('\n');
  if (auto record = taskRecordForRow(mActiveTaskRow)) record->appendLog(line);
  TaskRecord::appendToLogView(mConsole, line, mFollowLogsAction->isChecked());
}

void MainWindow::appendTaskEvent(const QString &text) {
  appendLog(QStringLiteral("[%1] %2\n")
                .arg(QDateTime::currentDateTime().toString(
                         QStringLiteral("HH:mm:ss")),
                     text));
}

void MainWindow::showError(const QString &title, const QString &message) {
  const QString display = AppLanguage::diagnosticText(message);
  QMessageBox::critical(this, title, display);
  appendTaskEvent(QCoreApplication::translate("Workbench", "错误：%1").arg(display));
}

QString MainWindow::findTrainingPython(const QString &repositoryRoot) const {
  return BackendLocator::findGaussianPython(repositoryRoot);
}

QString MainWindow::suggestedProjectFilePath() const {
  if (!mWorkspace.projectFilePath().isEmpty()) {
    const QFileInfo current(mWorkspace.projectFilePath());
    if(mWorkspace.packageSession())return current.absoluteFilePath();
    if(portable::isFile(current.fileName()))return current.dir().filePath(current.completeBaseName()+QStringLiteral(" (2).gsw"));
    QString stem=current.fileName();
    if(stem.endsWith(QStringLiteral(".gsw.json"),Qt::CaseInsensitive))stem.chop(9);
    else stem=current.completeBaseName();
    return current.dir().filePath(stem+QStringLiteral(".gsw"));
  }

  QSettings settings;
  QString directory =
      settings.value(QStringLiteral("project/lastSaveDirectory")).toString();
  if (!QFileInfo(directory).isDir()) {
    const QStorageInfo storage(mWorkspace.rootPath());
    directory = storage.isValid() && storage.isReady()
                    ? storage.rootPath()
                    : QFileInfo(mWorkspace.rootPath()).absolutePath();
  }
  return QDir(directory).filePath(safeFileName(mWorkspace.projectName()) +
                                  QStringLiteral(".gsw"));
}

} // namespace gsw
