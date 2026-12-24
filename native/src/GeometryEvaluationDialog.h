#pragma once

#include "AppLanguage.h"

#include <QCheckBox>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QProcess>
#include <QPushButton>
#include <QUuid>
#include <QVBoxLayout>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace gsw {

// Explicit, independent evaluation. No project, comparison or trainer state.
class GeometryEvaluationDialog final : public QDialog {
public:
  GeometryEvaluationDialog(const QString &python, const QString &root,
                           const QProcessEnvironment &environment, QWidget *parent)
      : QDialog(parent), mScript(QDir(root).filePath(QStringLiteral("native/worker/geometry_evaluation.py"))) {
    setObjectName(QStringLiteral("geometryEvaluationDialog"));
    AppLanguage::bind(this, "windowTitle", AppLanguage::source("独立几何评价"));
    resize(660, 400);
    auto *layout = new QVBoxLayout(this);
    auto *inputs = new QVBoxLayout(mInputs);
    inputs->setContentsMargins(0, 0, 0, 0);
    inputs->addWidget(note(AppLanguage::source("选择已有的几何评价请求 JSON。每次运行会在所选位置新建结果目录，保留原请求、工程和旧报告。")));
    auto *form = new QFormLayout;
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    for (auto *field : {mRequest, mParent}) {
      const bool request = field == mRequest;
      field->setObjectName(request ? QStringLiteral("geometryRequest") : QStringLiteral("geometryOutputParent"));
      auto *row = new QHBoxLayout;
      auto *browse = AppLanguage::text(new QPushButton(mInputs), AppLanguage::source("浏览..."));
      row->addWidget(field, 1);
      row->addWidget(browse);
      const auto caption = request ? AppLanguage::source("评价请求（JSON）") : AppLanguage::source("结果保存位置");
      auto *label = AppLanguage::text(new QLabel(mInputs), caption);
      label->setBuddy(field);
      form->addRow(label, row);
      connect(browse, &QPushButton::clicked, this, [this, field, request, caption] {
        const auto path = request ? chooseJson(caption, field->text()) :
            QFileDialog::getExistingDirectory(this, translated(caption), field->text());
        if (!path.isEmpty()) field->setText(QDir::toNativeSeparators(path));
      });
    }
    inputs->addLayout(form);
    mBvh->setObjectName(QStringLiteral("geometryMeshBvh"));
    inputs->addWidget(AppLanguage::text(mBvh, AppLanguage::source("使用精确的 CPU BVH 三角面检索")));
    inputs->addWidget(note(AppLanguage::source("默认使用 NumPy 穷举三角面。BVH 计算相同的表面距离，保持采样和覆盖阈值。大型或重叠网格超出计算预算时会停止。")));
    layout->addWidget(mInputs);
    mStatus->setObjectName(QStringLiteral("geometryStatus"));
    mStatus->setTextFormat(Qt::PlainText);
    mStatus->setWordWrap(true);
    mStatus->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(mStatus, 1);
    mIndexNote->setObjectName(QStringLiteral("geometryIndexUsed"));
    mIndexNote->setWordWrap(true);
    AppLanguage::text(mIndexNote, AppLanguage::source("主结果中至少一个方向使用了 CPU BVH 三角面检索。"));
    mIndexNote->hide();
    layout->addWidget(mIndexNote);
    mPath->setObjectName(QStringLiteral("geometryReportPath"));
    mPath->setReadOnly(true);
    AppLanguage::bind(mPath, "placeholderText", AppLanguage::source("评价报告路径"));
    layout->addWidget(mPath);
    auto *buttons = new QHBoxLayout;
    mRead->setObjectName(QStringLiteral("geometryReadReport"));
    mRun->setObjectName(QStringLiteral("geometryRun"));
    mCancel->setObjectName(QStringLiteral("geometryCancel"));
    buttons->addWidget(AppLanguage::text(mRead, AppLanguage::source("查看已有报告…")));
    buttons->addStretch();
    buttons->addWidget(AppLanguage::text(mRun, AppLanguage::source("开始几何评价")));
    buttons->addWidget(mCancel);
    layout->addLayout(buttons);
    mWorker->setProgram(python);
    mWorker->setWorkingDirectory(root);
    mWorker->setProcessEnvironment(environment);
#ifdef Q_OS_WIN
    mWorker->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args) {
      args->flags |= CREATE_NO_WINDOW;
    });
#endif
    connect(mRead, &QPushButton::clicked, this, [this] {
      const auto path = chooseJson(AppLanguage::source("查看已有报告…"), mPath->text());
      if (!path.isEmpty()) showReport(path);
    });
    const auto edited = [this] {
      if (mBusy) return;
      mIndexNote->hide();
      mPath->clear();
      finish(readyMessage());
    };
    connect(mRequest, &QLineEdit::textChanged, this, edited);
    connect(mParent, &QLineEdit::textChanged, this, edited);
    connect(mBvh, &QCheckBox::toggled, this, edited);
    connect(mRun, &QPushButton::clicked, this, [this] { start(); });
    connect(mCancel, &QPushButton::clicked, this, [this] { reject(); });
    connect(mWorker, &QProcess::started, this, [this] {
      if (mCancelling) mWorker->write("cancel\n");
    });
    connect(mWorker, &QProcess::readyReadStandardOutput, this, [this] { drain(); });
    connect(mWorker, &QProcess::readyReadStandardError, this, [this] { drain(); });
    connect(mWorker, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
      if (error == QProcess::FailedToStart)
        finish(AppLanguage::source("无法启动几何评价。请检查 Python 和评价脚本。"), mWorker->errorString());
    });
    connect(mWorker, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
      drain();
      const auto receipt = QJsonDocument::fromJson(mOutput).object();
      const auto reason = receipt.value(QStringLiteral("code")).toString();
      if (status == QProcess::NormalExit && code == 130 && reason == QStringLiteral("geometry_evaluation_cancelled"))
        return finish(AppLanguage::source("几何评价已取消。"));
      if (status != QProcess::NormalExit || code != 0 || !receipt.value(QStringLiteral("success")).toBool()) {
        if (reason == QStringLiteral("geometry_distance_resource_limit"))
          return finish(AppLanguage::source("超出几何检索预算，评价已停止。请检查网格规模与检索模式。"), reason);
        const auto detail = reason.isEmpty() ? QString::fromUtf8(mError) :
            reason + QLatin1Char('\n') + receipt.value(QStringLiteral("detail")).toString();
        return finish(AppLanguage::source("几何评价失败。请检查请求、输入文件和运行环境。"), detail);
      }
      const auto matches = [&](const QString &key, const QString &name) {
        const QFileInfo file(QDir(mDestination).filePath(name));
        return file.isFile() && !file.isSymLink() && file.size() > 0 &&
            file.absoluteFilePath() == QDir::fromNativeSeparators(receipt.value(key).toString());
      };
      const auto summary = receipt.value(QStringLiteral("summary")).toString();
      if (summary.isEmpty() || QFileInfo(mDestination).isSymLink() ||
          !matches(QStringLiteral("reportPath"), QStringLiteral("report.json")) ||
          !matches(QStringLiteral("distancesPath"), QStringLiteral("distances.npz")))
        return finish(AppLanguage::source("无法核对本次评价的输出文件。"), mDestination);
      showReport(receipt.value(QStringLiteral("reportPath")).toString(), summary);
    });
    AppLanguage::onChanged(this, [this] { refresh(); });
    refresh();
  }

  ~GeometryEvaluationDialog() override {
    mWorker->disconnect(this);
    if (mWorker->state() != QProcess::NotRunning) {
      mWorker->write("cancel\n");
      if (!mWorker->waitForFinished(1500)) mWorker->kill(); // Parent destruction only.
    }
  }

protected:
  void reject() override {
    if (!mBusy) return QDialog::reject();
    if (mCancelling) return;
    mCancelling = true;
    if (mWorker->state() == QProcess::Running) mWorker->write("cancel\n");
    mMessage = AppLanguage::source("正在等待评价进程取消…");
    refresh();
  }
  void closeEvent(QCloseEvent *event) override {
    if (!mBusy) return QDialog::closeEvent(event);
    event->ignore();
    reject();
  }

private:
  static QString translated(const char *source) { return QCoreApplication::translate("Workbench", source); }
  QLabel *note(const char *source) {
    auto *label = AppLanguage::text(new QLabel(mInputs), source);
    label->setWordWrap(true);
    return label;
  }
  QString chooseJson(const char *caption, const QString &path) {
    return QFileDialog::getOpenFileName(this, translated(caption), path,
        translated(AppLanguage::source("JSON 文件 (*.json);;所有文件 (*)")));
  }
  void start() {
    if (mBusy) return;
    mIndexNote->hide();
    mPath->clear();
    const QFileInfo request(mRequest->text()), parent(mParent->text());
    if (!request.isAbsolute() || !request.isFile() || !parent.isAbsolute() || !parent.isDir())
      return finish(AppLanguage::source("请选择现有的评价请求文件和结果父目录。"));
    if (!QFileInfo(mScript).isFile())
      return finish(AppLanguage::source("无法启动几何评价。请检查 Python 和评价脚本。"), mScript);
    mDestination = QDir(parent.absoluteFilePath()).filePath(
        QStringLiteral("geometry-") + QUuid::createUuid().toString(QUuid::WithoutBraces));
    QStringList args{QStringLiteral("-B"), mScript, QStringLiteral("--config"), request.absoluteFilePath(),
                     QStringLiteral("--output-directory"), mDestination};
    if (mBvh->isChecked()) args << QStringLiteral("--mesh-search") << QStringLiteral("bvh");
    mOutput.clear();
    mError.clear();
    mDetail.clear();
    mBusy = true;
    mMessage = AppLanguage::source("正在计算双向几何距离…");
    refresh();
    mWorker->setArguments(args);
    mWorker->start();
  }
  void drain() {
    mOutput += mWorker->readAllStandardOutput().left(65536 - mOutput.size());
    mError += mWorker->readAllStandardError().left(4096 - mError.size());
  }
  void showReport(const QString &path, const QString &expectedStatus = {}) {
    mIndexNote->hide();
    mPath->setText(QDir::toNativeSeparators(path));
    QFile file(path);
    if (QFileInfo(path).isFile() && file.open(QIODevice::ReadOnly) && file.size() <= 16 * 1024 * 1024) {
      const auto report = QJsonDocument::fromJson(file.read(16 * 1024 * 1024)).object();
      const auto status = report.value(QStringLiteral("status")).toString();
      if (!expectedStatus.isEmpty() && status != expectedStatus)
        return finish(AppLanguage::source("无法核对本次评价的输出文件。"), mDestination);
      const auto totals = report.value(QStringLiteral("completeness")).toObject();
      const int covered = totals.value(QStringLiteral("covered_count")).toInt(-1);
      const int count = totals.value(QStringLiteral("reference_sample_count")).toInt(-1);
      if (report.value(QStringLiteral("schema")) == QStringLiteral("gsw.geometry_evaluation/1") &&
          !status.isEmpty() && covered >= 0 && count >= covered) {
        const auto indexed = [&](const QString &direction) {
          return report.value(direction).toObject().value(QStringLiteral("definition")).toString() ==
              QStringLiteral("point_to_triangle_surface_unsigned_float64_bvh_v1");
        };
        mIndexNote->setVisible(indexed(QStringLiteral("candidate_to_reference")) ||
                               indexed(QStringLiteral("reference_to_candidate")));
        const auto counts = QString::number(covered) + QStringLiteral(" / ") + QString::number(count);
        const auto message = status == QStringLiteral("measured_unknown_units") ?
            AppLanguage::source("物理单位未知。下方为报告中的覆盖数 / 参考样本数。") :
            status == QStringLiteral("measured") ?
            AppLanguage::source("报告中的覆盖数 / 参考样本数。此摘要不判定质量是否合格。") :
            AppLanguage::source("请检查报告状态和样本数。缺失的距离不能视作零误差。");
        return finish(message, counts + QLatin1Char('\n') + status);
      }
    }
    finish(AppLanguage::source("无法显示报告摘要。请选择不超过 16 MiB 的几何评价报告。"));
  }
  void finish(const char *message, const QString &detail = {}) {
    mBusy = mCancelling = false;
    mMessage = message;
    mDetail = detail.left(1024);
    refresh();
  }
  void refresh() {
    mInputs->setEnabled(!mBusy);
    mRun->setEnabled(!mBusy);
    mRead->setEnabled(!mBusy);
    mCancel->setEnabled(!mCancelling);
    mCancel->setText(translated(mBusy ? AppLanguage::source("取消评价") : AppLanguage::source("关闭")));
    mStatus->setText(translated(mMessage) + (mDetail.isEmpty() ? QString() : QLatin1Char('\n') + mDetail));
  }

  QString mScript, mDestination, mDetail;
  QByteArray mOutput, mError;
  bool mBusy = false, mCancelling = false;
  static const char *readyMessage() {
    return AppLanguage::source("本次评价使用独立参考，不启动训练，也不写入质量对照。");
  }
  const char *mMessage = readyMessage();
  QWidget *mInputs = new QWidget(this);
  QLineEdit *mRequest = new QLineEdit(mInputs), *mParent = new QLineEdit(mInputs), *mPath = new QLineEdit(this);
  QCheckBox *mBvh = new QCheckBox(mInputs);
  QLabel *mStatus = new QLabel(this), *mIndexNote = new QLabel(this);
  QPushButton *mRun = new QPushButton(this), *mRead = new QPushButton(this), *mCancel = new QPushButton(this);
  QProcess *mWorker = new QProcess(this);
};

} // namespace gsw
