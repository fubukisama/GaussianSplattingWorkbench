#include "CameraUndistortDialog.h"
#include "AppLanguage.h"
#include "BackendLocator.h"
#include "PythonProcessEnvironment.h"
#include <QCloseEvent>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QGridLayout>
#include <QHeaderView>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QTableWidget>
#include <QVBoxLayout>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace gsw {
namespace {
QString text(const char *source) {
  return QCoreApplication::translate("Workbench", source);
}

bool within(const QString &root, const QString &parent) {
  if (root.isEmpty())
    return false;
  const auto canonical = QFileInfo(root).canonicalFilePath();
  if (canonical.isEmpty())
    return true;
  const QString relative = QDir(canonical).relativeFilePath(parent);
  return !QDir::isAbsolutePath(relative) && relative != QStringLiteral("..") &&
         !relative.startsWith(QStringLiteral("../"));
}

bool freshDirectory(const QString &project, const QString &photos,
                    const QString &parent, const QString &name) {
  static const QRegularExpression invalid(
      QStringLiteral("[\\x00-\\x1f<>:\"/\\\\|?*]|[. ]$|^(con|prn|aux|nul|com[1-9]|lpt[1-9])(\\.|$)"),
      QRegularExpression::CaseInsensitiveOption);
  const QString dir = QFileInfo(parent).canonicalFilePath();
  const QFileInfo target(QDir(parent).filePath(name));
  return !name.isEmpty() && name == name.trimmed() && !invalid.match(name).hasMatch() &&
         !dir.isEmpty() && !within(project, dir) && !within(photos, dir) &&
         !target.exists() && !target.isSymLink();
}

QLabel *note(QWidget *parent, const char *message = nullptr) {
  auto *label = new QLabel(parent);
  label->setTextFormat(Qt::PlainText);
  if (message) AppLanguage::bind(label, "text", message);
  label->setWordWrap(true);
  label->setTextInteractionFlags(Qt::TextSelectableByMouse);
  return label;
}

// Verify the whole version in the worker before explicitly opening this viewer.
// Only read the numbered PNG pair corresponding to a checked table row.
void preview(QWidget *parent, const QString &directory, const QJsonArray &rows,
             int selected) {
  QDialog dialog(parent);
  dialog.setObjectName(QStringLiteral("brownPreview"));
  AppLanguage::bind(&dialog, "windowTitle", AppLanguage::source("打开准备结果"));
  auto *layout = new QVBoxLayout(&dialog);
  auto *picker = new QComboBox(&dialog);
  picker->setObjectName(QStringLiteral("previewView"));
  picker->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
  for (const auto &item : rows) {
    const auto row = item.toArray();
    picker->addItem(row.at(0).toString() + QStringLiteral("  ·  ") +
                    row.at(1).toString() + QStringLiteral("  ·  ") + row.at(2).toString());
  }
  layout->addWidget(picker);
  auto *images = new QHBoxLayout;
  auto *photo = new QLabel(&dialog);
  auto *mask = new QLabel(&dialog);
  photo->setObjectName(QStringLiteral("previewPhoto"));
  mask->setObjectName(QStringLiteral("previewMask"));
  for (auto *label : {photo, mask}) {
    label->setAlignment(Qt::AlignCenter);
    images->addWidget(label, 1);
  }
  layout->addLayout(images);
  layout->addWidget(note(&dialog, AppLanguage::source("左侧为校正照片，右侧为有效掩码。白色 255 有效，黑色 0 无效。")));
  auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
  layout->addWidget(buttons);
  QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
  const auto show = [&](int index) {
    const auto row = rows.at(index).toArray();
    const QSize size(row.at(3).toInt(), row.at(4).toInt());
    const auto name = QStringLiteral("/v%1.png").arg(index, 8, 10, QLatin1Char('0'));
    for (auto *label : {photo, mask}) {
      const QString sub = label == photo ? QStringLiteral("rectified") : QStringLiteral("validity");
      const auto file = QFileInfo(QDir(directory).filePath(sub + name));
      label->setText(text(AppLanguage::source("无法读取预览，请检查结果目录。")));
      if (!file.isFile() || file.isSymLink() || QFileInfo(file.path()).isSymLink())
        continue;
      QImageReader reader(file.filePath(), "png");
      reader.setAutoDetectImageFormat(false);
      if (reader.size() != size)
        continue;
      const auto image = reader.read();
      if (!image.isNull()) {
        const auto reduced = size.width() > 400 || size.height() > 340
            ? image.scaled(400, 340, Qt::KeepAspectRatio,
                           label == mask ? Qt::FastTransformation : Qt::SmoothTransformation)
            : image;
        label->setPixmap(QPixmap::fromImage(reduced));
      }
    }
  };
  picker->setCurrentIndex(qMax(0, selected));
  QObject::connect(picker, &QComboBox::currentIndexChanged, &dialog, show);
  show(picker->currentIndex());
  dialog.resize(880, 420);
  dialog.exec();
}

class CameraUndistortDialog final : public QDialog {
public:
  CameraUndistortDialog(QWidget *parent, const QString &project, const QString &root,
                        const QString &python, const QString &script,
                        const QProcessEnvironment &environment)
      : QDialog(parent), mProject(project), mScript(script) {
    setObjectName(QStringLiteral("cameraUndistortDialog"));
    AppLanguage::bind(this, "windowTitle", AppLanguage::source("已知相机去畸变 · OpenCV Brown4"));
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(note(this, AppLanguage::source("仅用于原始畸变照片和 OpenCV 四参数标定 (k1, k2, p1, p2)。请勿照抄 Metashape XML 系数。同名同尺寸不能证明原片来源。")));
    layout->addWidget(note(this, AppLanguage::source("Metashape 已转为 PINHOLE 的 COLMAP 数据请连同同次导出的照片走“导入已知相机数据集”，避免重复校正。")));
    auto *grid = new QGridLayout(mInputs);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setColumnStretch(1, 1);
    layout->addWidget(mInputs);
    const auto addPath = [&](int row, const QString &key, const char *titleKey, QLineEdit *edit) {
      auto *browse = AppLanguage::text(new QPushButton(mInputs), titleKey);
      browse->setObjectName(key + QStringLiteral("Browse"));
      edit->setObjectName(key);
      edit->setReadOnly(true);
      grid->addWidget(browse, row, 0);
      grid->addWidget(edit, row, 1);
      connect(browse, &QPushButton::clicked, this, [this, titleKey, edit] {
        const QString title = text(titleKey);
        const QString where = mSource->text().isEmpty() ? QString()
            : QFileInfo(mSource->text()).absolutePath();
        const auto path = edit == mSource
            ? QFileDialog::getOpenFileName(this, title, where, QStringLiteral("JSON (*.json)"),
                                           nullptr, QFileDialog::DontResolveSymlinks)
            : QFileDialog::getExistingDirectory(this, title,
                edit == mPhotos ? where : QFileInfo(where).absolutePath(),
                QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
        if (path.isEmpty() || path == edit->text())
          return;
        if (edit == mSource) {
          mPhotos->clear();
          mPhotos->setToolTip({});
        }
        edit->setText(path);
        edit->setToolTip(path.toHtmlEscaped());
        invalidate();
      });
    };
    addPath(0, QStringLiteral("brownSource"), AppLanguage::source("选择 Brown4 标定合同 (JSON)"), mSource);
    addPath(1, QStringLiteral("brownPhotos"), AppLanguage::source("选择原片根目录（含该 JSON）"), mPhotos);
    addPath(2, QStringLiteral("brownParent"), AppLanguage::source("选择输出父目录"), mParent);
    mName->setObjectName(QStringLiteral("brownName"));
    AppLanguage::bind(mName, "placeholderText", AppLanguage::source("新建子目录名"));
    mName->setMaxLength(200);
    mPolicy->setObjectName(QStringLiteral("brownPolicy"));
    mPolicy->addItem(QString());
    AppLanguage::bindComboItem(mPolicy, 0, AppLanguage::source("请选择输出内参策略"));
    mPolicy->addItem(QString(), QStringLiteral("keep-k"));
    AppLanguage::bindComboItem(mPolicy, 1, AppLanguage::source("保留 K 和原尺寸"));
    mPolicy->addItem(QString(), QStringLiteral("explicit-k"));
    AppLanguage::bindComboItem(mPolicy, 2, AppLanguage::source("使用逐帧 output_K 和原尺寸"));
    grid->addWidget(mPolicy, 3, 0);
    grid->addWidget(mName, 3, 1);
    connect(mPolicy, &QComboBox::currentIndexChanged, this, [this] { invalidate(); });
    connect(mName, &QLineEdit::textChanged, this, [this] { invalidate(); });

    mTable->setObjectName(QStringLiteral("brownViews"));
    mTable->setColumnCount(7);
    const auto refreshLanguage = [this] {
      mTable->setHorizontalHeaderLabels({text(AppLanguage::source("视图 ID")), text(AppLanguage::source("分组")), text(AppLanguage::source("原片路径")), text(AppLanguage::source("输出尺寸")), text(AppLanguage::source("像素约定")), text(AppLanguage::source("输出 K (fx, fy, cx, cy)")), text(AppLanguage::source("有效像素 / 总数"))});
      refreshStatus();
    };
    AppLanguage::onChanged(this, refreshLanguage);
    refreshLanguage();
    mTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    mTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    mTable->setSelectionMode(QAbstractItemView::SingleSelection);
    mTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    mTable->horizontalHeader()->setResizeContentsPrecision(50);
    layout->addWidget(mTable, 1);
    layout->addWidget(note(this, AppLanguage::source("所有视图的掩码须全有效才可另行导入锁定训练。此处只准备新目录，保留原图、位姿和分组。")));
    mStatus->setObjectName(QStringLiteral("brownStatus"));
    layout->addWidget(mStatus);
    mReceipt->setObjectName(QStringLiteral("brownReceipt"));
    mReceipt->setReadOnly(true);
    AppLanguage::bind(mReceipt, "accessibleName", AppLanguage::source("输出目录与版本"));
    layout->addWidget(mReceipt);
    auto *actions = new QHBoxLayout;
    layout->addLayout(actions);
    mCheck->setObjectName(QStringLiteral("brownCheck"));
    mRun->setObjectName(QStringLiteral("brownPrepare"));
    mView->setObjectName(QStringLiteral("brownView"));
    mCancel->setObjectName(QStringLiteral("brownCancel"));
    mClose->setObjectName(QStringLiteral("brownClose"));
    for (auto *button : {mCheck, mRun, mView, mCancel, mClose}) {
      actions->addWidget(button);
      button->setAutoDefault(false);
    }
    connect(mClose, &QPushButton::clicked, this, &CameraUndistortDialog::reject);
    connect(mCancel, &QPushButton::clicked, this, [this] { cancel(); });
    connect(mCheck, &QPushButton::clicked, this, [this] { start(Task::Check); });
    connect(mRun, &QPushButton::clicked, this, [this] { confirm(); });
    connect(mView, &QPushButton::clicked, this, [this] { start(Task::Verify); });

    mWorker.setObjectName(QStringLiteral("brownWorker"));
    mWorker.setProgram(python);
    mWorker.setWorkingDirectory(root);
    mWorker.setProcessEnvironment(environment);
#ifdef Q_OS_WIN
    mWorker.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args) {
      args->flags |= CREATE_NO_WINDOW;
      args->startupInfo->dwFlags |= STARTF_USESHOWWINDOW;
      args->startupInfo->wShowWindow = SW_HIDE;
    });
#endif
    connect(&mWorker, &QProcess::started, this, [this] {
      if (mStopping)
        mWorker.write("cancel\n");
    });
    connect(&mWorker, &QProcess::readyReadStandardOutput, this, [this] { drain(); });
    connect(&mWorker, &QProcess::readyReadStandardError, this, [this] { drain(); });
    connect(&mWorker, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
      if (error == QProcess::FailedToStart)
        fail(QStringLiteral("worker_start_failed"), mWorker.errorString());
    });
    connect(&mWorker, &QProcess::finished, this, &CameraUndistortDialog::finished);
    invalidate();
    resize(1040, 660);
  }

protected:
  void reject() override {
    if (mTask == Task::Idle)
      QDialog::reject();
    else
      cancel();
  }
  void closeEvent(QCloseEvent *event) override {
    if (mTask == Task::Idle)
      QDialog::closeEvent(event);
    else {
      event->ignore();
      cancel();
    }
  }

private:
  enum class Task { Idle, Check, Prepare, Verify };

  QString target() const { return QDir(mParent->text()).filePath(mName->text()); }

  void controls() {
    const bool idle = mTask == Task::Idle;
    mInputs->setEnabled(idle);
    mClose->setEnabled(idle);
    mCancel->setEnabled(!idle && !mStopping);
    mRun->setEnabled(idle && !mPlan.isEmpty() && mVersion.isEmpty());
    mView->setEnabled(idle && !mVersion.isEmpty());
    mCheck->setEnabled(idle && mVersion.isEmpty() && !mSource->text().isEmpty() &&
                       !mPhotos->text().isEmpty() && !mParent->text().isEmpty() &&
                       !mName->text().isEmpty() && mPolicy->currentIndex() > 0);
  }

  void refreshStatus() {
    if (!mStatusKey) {
      mStatus->clear();
      return;
    }
    QString message = text(mStatusKey);
    if (mWithSummary) {
      const auto summary = text(AppLanguage::source("训练 %1 · 验证 %2 · 测试 %3 · 单位 %4 · 无效像素 %5"))
          .arg(mSplits.value("train").toArray().size()).arg(mSplits.value("val").toArray().size())
          .arg(mSplits.value("test").toArray().size()).arg(mUnit).arg(mInvalid);
      message.prepend(summary + QLatin1Char('\n'));
    }
    mStatus->setText(message + mStatusSuffix);
  }

  void showStatus(const char *key, bool summary = false, const QString &suffix = {}) {
    mStatusKey = key;
    mWithSummary = summary;
    mStatusSuffix = suffix;
    refreshStatus();
  }

  void invalidate() {
    mRows = {};
    mPlan.clear();
    mVersion.clear();
    mIdentity.clear();
    mUnit.clear();
    mTable->setRowCount(0);
    mReceipt->clear();
    mReceipt->hide();
    showStatus(nullptr);
    controls();
  }

  void confirm() {
    if (!mRun->isEnabled())
      return;
    QMessageBox box(QMessageBox::Question, windowTitle(), text(AppLanguage::source("请确认这些原片与标定匹配。将新建 %1，不会导入工程或开始训练。")).arg(target()),
                    QMessageBox::Yes | QMessageBox::No, this);
    box.setTextFormat(Qt::PlainText);
    box.setInformativeText(mStatus->text());
    box.setDefaultButton(QMessageBox::No);
    if (box.exec() == QMessageBox::Yes)
      start(Task::Prepare);
  }

  void start(Task task) {
    if (mTask != Task::Idle)
      return;
    QStringList args{QStringLiteral("-B"), mScript};
    if (task == Task::Verify) {
      args << QStringLiteral("--verify") << target() << QStringLiteral("--expected-version") << mVersion;
    } else {
      if (task == Task::Check)
        invalidate();
      if (!freshDirectory(mProject, mPhotos->text(), mParent->text(), mName->text())) {
        fail(QStringLiteral("undistort_destination_not_fresh"));
        return;
      }
      args << (task == Task::Check ? QStringLiteral("--inspect") : QStringLiteral("--source"))
           << mSource->text() << QStringLiteral("--photo-root") << mPhotos->text()
           << QStringLiteral("--output-directory") << target()
           << QStringLiteral("--policy") << mPolicy->currentData().toString();
      if (task == Task::Prepare)
        args << QStringLiteral("--expected-plan") << mPlan;
    }
    mTask = task;
    mStopping = false;
    mOutput.clear();
    mErrors.clear();
    mOverflow = false;
    showStatus(task == Task::Check ? AppLanguage::source("正在只读核对照片、标定和掩码覆盖范围…") : task == Task::Prepare ? AppLanguage::source("正在准备并核对新版本…") : AppLanguage::source("正在重读并核对准备结果…"));
    controls();
    mWorker.setArguments(args);
    mWorker.start();
  }

  void cancel() {
    if (mTask == Task::Idle || mStopping)
      return;
    mStopping = true;
    if (mWorker.state() == QProcess::Running)
      mWorker.write("cancel\n");
    showStatus(AppLanguage::source("已请求取消，正在等待后台完成清理…"));
    controls();
  }

  void drain() {
    constexpr qsizetype limit = 96 * 1024 * 1024;
    const auto chunk = mWorker.readAllStandardOutput();
    if (chunk.size() > limit - mOutput.size())
      mOverflow = true;
    if (!mOverflow)
      mOutput += chunk;
    mErrors += mWorker.readAllStandardError().left(2048 - mErrors.size());
  }

  // Consume the worker's checked metadata, never derive new intrinsics in Qt.
  bool inspected(const QJsonObject &reply) {
    mPlan = reply.value("plan").toString();
    mRows = reply.value("views").toArray();
    if (reply.value("scope") != QStringLiteral("inspection") || mPlan.size() != 128 ||
        mRows.isEmpty() || mRows.size() > 10000)
      return false;
    mInvalid = 0;
    QJsonArray train, val, test;
    mTable->setRowCount(mRows.size());
    for (int i = 0; i < mRows.size(); ++i) {
      const auto row = mRows.at(i).toArray();
      if (row.size() != 11)
        return false;
      const auto split = row.at(1).toString();
      if (split == QStringLiteral("train"))
        train.append(row.at(0));
      else if (split == QStringLiteral("val"))
        val.append(row.at(0));
      else if (split == QStringLiteral("test"))
        test.append(row.at(0));
      else
        return false;
      const auto w = row.at(3).toInt(), h = row.at(4).toInt();
      const auto valid = row.at(10).toInteger();
      const qint64 total = qint64(w) * h;
      if (w < 2 || h < 2 || total > 32000000 || valid <= 0 || valid > total)
        return false;
      mInvalid += total - valid;
      QStringList k;
      for (int j = 6; j <= 9; ++j) {
        if (!row.at(j).isDouble())
          return false;
        k << QString::number(row.at(j).toDouble(), 'g', QLocale::FloatingPointShortest);
      }
      const QStringList columns{row.at(0).toString(), split, row.at(2).toString(),
          QStringLiteral("%1 × %2").arg(w).arg(h), row.at(5).toString(), k.join(QStringLiteral(", ")),
          QStringLiteral("%1 / %2").arg(valid).arg(total)};
      for (int j = 0; j < columns.size(); ++j) {
        auto *item = new QTableWidgetItem(columns.at(j));
        item->setToolTip(columns.at(j).toHtmlEscaped());
        mTable->setItem(i, j, item);
      }
    }
    mSplits = QJsonObject{{"train", train}, {"val", val}, {"test", test}};
    mTable->resizeColumnsToContents();
    mTable->selectRow(0);
    mUnit = reply.value("source_unit").toString();
    showStatus(mInvalid ? AppLanguage::source("存在无效像素。仅供带掩码导出，不可作为锁定相机数据集导入。") : AppLanguage::source("所有掩码均有效。准备成功后可另行导入 camera_dataset.json。"), true);
    return true;
  }

  bool matches(const QJsonObject &reply) const {
    static const QRegularExpression hash(QStringLiteral("^[0-9a-f]{64}$"));
    const auto identity = reply.value("data_identity");
    return reply.value("scope") == (mInvalid ? QStringLiteral("masked_export_only")
                                            : QStringLiteral("locked_import")) &&
           reply.value("invalid_pixels").toInteger(-1) == mInvalid &&
           reply.value("splits").toObject() == mSplits &&
           hash.match(reply.value("version").toString()).hasMatch() &&
           (mInvalid ? identity.isNull() : hash.match(identity.toString()).hasMatch());
  }

  void finished(int rc, QProcess::ExitStatus status) {
    drain();
    const Task task = mTask;
    const QJsonObject reply = mOverflow ? QJsonObject() : QJsonDocument::fromJson(mOutput).object();
    const auto code = reply.value("code").toString();
    mOutput.clear();
    if (status != QProcess::NormalExit || rc != 0 || !reply.value("success").toBool()) {
      if (status == QProcess::NormalExit && rc == 130 && code == QStringLiteral("camera_import_cancelled")) {
        mTask = Task::Idle;
        if (task != Task::Verify)
          invalidate();
        showStatus(AppLanguage::source("相机数据准备已取消。"));
        controls();
      } else {
        fail(code.isEmpty() ? QStringLiteral("undistort_worker_failed") : code,
             reply.value("detail").toString(QString::fromUtf8(mErrors)));
      }
      return;
    }
    mTask = Task::Idle;
    if (task == Task::Check) {
      if (!inspected(reply)) {
        fail(QStringLiteral("undistort_invalid_inspection"));
        return;
      }
    } else {
      const auto version = reply.value("version").toString();
      const auto identity = reply.value("data_identity").toString();
      if (!matches(reply) || (task == Task::Verify && (version != mVersion || identity != mIdentity))) {
        fail(QStringLiteral("undistort_receipt_mismatch"));
        return;
      }
      mPlan.clear();
      mVersion = version;
      mIdentity = identity;
      showStatus(mInvalid ? AppLanguage::source("已完成带掩码导出。存在无效像素，不能导入锁定训练。") : AppLanguage::source("已完成。可用“导入已知相机数据集”单独选择 camera_dataset.json。"), true);
      mReceipt->setText(target() + QStringLiteral("  ·  ") + version);
      mReceipt->setCursorPosition(0);
      mReceipt->show();
    }
    controls();
    if (task == Task::Verify)
      preview(this, target(), mRows, mTable->currentRow());
  }

  void fail(const QString &code, const QString &detail = {}) {
    mTask = Task::Idle;
    // A failed recheck must not keep an earlier "ready for import" message.
    invalidate();
    const char *reason = AppLanguage::source("无法准备或核对相机数据。请检查错误代码和输入。");
    if (code == QStringLiteral("undistort_selection_changed"))
      reason = AppLanguage::source("合同、照片或路径已改变。请重新核对。");
    else if (code == QStringLiteral("undistort_photo_root_mismatch"))
      reason = AppLanguage::source("原片目录须与所选 JSON 的所在目录一致。");
    else if (code == QStringLiteral("undistort_destination_not_fresh"))
      reason = AppLanguage::source("请在原片和当前工程以外选择父目录，并输入可用的新目录名。");
    else if (code == QStringLiteral("undistort_fields") || code == QStringLiteral("undistort_source_contract") ||
             code == QStringLiteral("camera_unsupported_projection") || code == QStringLiteral("camera_invalid_intrinsics"))
      reason = AppLanguage::source("请确认输入符合 OpenCV 四参数合同，且已为每张照片明确指定所需内参。");
    showStatus(reason, false, QLatin1Char('\n') + code + QLatin1Char(' ') + detail.simplified().left(240));
  }

  const QString mProject, mScript;
  QWidget *mInputs = new QWidget(this);
  QLineEdit *mSource = new QLineEdit(mInputs);
  QLineEdit *mPhotos = new QLineEdit(mInputs);
  QLineEdit *mParent = new QLineEdit(mInputs);
  QLineEdit *mName = new QLineEdit(mInputs);
  QComboBox *mPolicy = new QComboBox(mInputs);
  QTableWidget *mTable = new QTableWidget(this);
  QLabel *mStatus = note(this);
  QLineEdit *mReceipt = new QLineEdit(this);
  QPushButton *mCheck = AppLanguage::text(new QPushButton(this), AppLanguage::source("核对原片"));
  QPushButton *mRun = AppLanguage::text(new QPushButton(this), AppLanguage::source("确认并准备"));
  QPushButton *mView = AppLanguage::text(new QPushButton(this), AppLanguage::source("打开准备结果"));
  QPushButton *mCancel = AppLanguage::text(new QPushButton(this), AppLanguage::source("取消任务"));
  QPushButton *mClose = AppLanguage::text(new QPushButton(this), AppLanguage::source("关闭"));
  QProcess mWorker{this};
  Task mTask = Task::Idle;
  bool mStopping = false, mOverflow = false;
  QByteArray mOutput, mErrors;
  QJsonArray mRows;
  QJsonObject mSplits;
  QString mPlan, mUnit, mVersion, mIdentity, mStatusSuffix;
  const char *mStatusKey = nullptr;
  bool mWithSummary = false;
  qint64 mInvalid = 0;
};
} // namespace

void showCameraUndistortDialog(QWidget *parent, const QString &projectRoot) {
  const auto root = BackendLocator::findRepositoryRoot(QCoreApplication::applicationDirPath(),
                                                       qEnvironmentVariable("GSW_BACKEND_ROOT"));
  const auto script = QDir(root).filePath(QStringLiteral("native/worker/camera_undistort.py"));
  const auto python = BackendLocator::findGaussianPython(root);
  if (root.isEmpty() || !QFileInfo(script).isFile() || python.isEmpty()) {
    QMessageBox::warning(parent, text(AppLanguage::source("已知相机去畸变 · OpenCV Brown4")), text(AppLanguage::source("当前后端缺少相机准备工具或可用的 Python 环境。")));
    return;
  }
  const auto environment = pythonProcessEnvironment(python);
  if (!environment.ready()) {
    QMessageBox::warning(parent, text(AppLanguage::source("已知相机去畸变 · OpenCV Brown4")), runtimeComponentEnvironmentError(environment));
    return;
  }
  CameraUndistortDialog dialog(parent, projectRoot, root, python, script, environment.environment);
  dialog.exec();
}
} // namespace gsw
