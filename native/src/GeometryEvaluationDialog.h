#pragma once

#include "AppLanguage.h"

#include <QCheckBox>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QProcess>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QStringList>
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
    resize(760, 500);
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
    mStatus->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    mStatus->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    mSummaryArea->setFrameShape(QFrame::NoFrame);
    mSummaryArea->setWidgetResizable(true);
    mSummaryArea->setWidget(mStatus);
    layout->addWidget(mSummaryArea, 1);
    mIndexNote->setObjectName(QStringLiteral("geometryIndexUsed"));
    mIndexNote->setWordWrap(true);
    AppLanguage::text(mIndexNote, AppLanguage::source("主结果中至少一个方向使用了 CPU BVH 三角面检索。"));
    mIndexNote->hide();
    layout->addWidget(mIndexNote);
    auto *replayRow = new QHBoxLayout;
    mReplayNote->setObjectName(QStringLiteral("geometryReplayNote"));
    mReplayNote->setWordWrap(true);
    mReplayNote->setTextFormat(Qt::PlainText);
    mReplay->setObjectName(QStringLiteral("geometryReplay"));
    replayRow->addWidget(mReplayNote, 1);
    replayRow->addWidget(AppLanguage::text(mReplay, AppLanguage::source("核对输入并复算…")));
    layout->addLayout(replayRow);
    connect(mReplay, &QPushButton::clicked, this, [this] { replay(); });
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
        if (mReplaying) {
          const bool candidate = receipt.value(QStringLiteral("detail")) == QStringLiteral("candidate");
          if (reason == QStringLiteral("geometry_replay_input_mismatch"))
            return finish(candidate ? AppLanguage::source("候选文件与报告中的哈希不符。请重选原件。") :
                                      AppLanguage::source("参考文件与报告中的哈希不符。请重选原件。"));
          if (reason == QStringLiteral("geometry_replay_input_unavailable"))
            return finish(candidate ? AppLanguage::source("无法读取候选输入。请重选原件并检查清单关联的文件。") :
                                      AppLanguage::source("无法读取参考输入。请重选原件并检查清单关联的文件。"));
          if (reason == QStringLiteral("geometry_replay_identity_unknown"))
            return finish(AppLanguage::source("缺少请求或完整哈希，输入身份未知。仅可回看。"));
          if (reason == QStringLiteral("geometry_replay_report_changed") ||
              reason == QStringLiteral("geometry_evaluation_request_missing_or_too_large"))
            return finish(AppLanguage::source("报告已更改或无法读取。请重新打开报告。"));
        }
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
      if ((mReplaying && !receipt.value(QStringLiteral("replayInputsVerified")).toBool()) ||
          summary.isEmpty() || QFileInfo(mDestination).isSymLink() ||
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
    launch({QStringLiteral("-B"), mScript, QStringLiteral("--config"), request.absoluteFilePath()},
           parent.absoluteFilePath(), false);
  }
  static bool hasDigest(const QJsonObject &record) {
    const auto hash = record.value(QStringLiteral("sha256")).toString().toLatin1();
    return hash.size() == 64 && QByteArray::fromHex(hash).toHex() == hash;
  }
  // Gate only the file pickers here. The worker validates the original report
  // bytes and both input identities before it publishes a fresh result.
  bool canReplay() const {
    const auto request = mReport.value(QStringLiteral("request")).toObject();
    if (request.value(QStringLiteral("schema")) != QStringLiteral("gsw.geometry_evaluation_request/1")) return false;
    for (const auto &role : {QStringLiteral("candidate"), QStringLiteral("reference")}) {
      const auto input = request.value(role).toObject(), source = mReport.value(role).toObject();
      const bool manifest = input.contains(QStringLiteral("manifest_path")), file = input.contains(QStringLiteral("path"));
      if (input.value(QStringLiteral("kind")) == QStringLiteral("plane_patch")) {
        if (manifest || file || source.value(QStringLiteral("kind")) != QStringLiteral("bounded_analytic_plane") ||
            input != source.value(QStringLiteral("definition")).toObject()) return false;
      } else {
        if (manifest == file || !hasDigest(source)) return false;
        const auto product = source.value(QStringLiteral("geometry_manifest")).toObject();
        const auto digest = source.value(QStringLiteral("sha256"));
        if (manifest && (!hasDigest(product) ||
            product.value(QStringLiteral("geometry")).toObject().value(QStringLiteral("sha256")) != digest)) return false;
        if (file && (source.contains(QStringLiteral("geometry_manifest")) ||
            (input.contains(QStringLiteral("sha256")) && input.value(QStringLiteral("sha256")) != digest))) return false;
      }
    }
    return true;
  }
  void replay() {
    if (mBusy || !canReplay()) return;
    QStringList args{QStringLiteral("-B"), mScript, QStringLiteral("--replay-report"),
                     QDir::fromNativeSeparators(mPath->text()), QStringLiteral("--report-sha256"), mReportHash};
    const auto request = mReport.value(QStringLiteral("request")).toObject();
    for (const auto &role : {QStringLiteral("candidate"), QStringLiteral("reference")}) {
      const auto input = request.value(role).toObject();
      if (input.value(QStringLiteral("kind")) == QStringLiteral("plane_patch")) continue;
      const bool candidate = role == QStringLiteral("candidate");
      const auto file = input.contains(QStringLiteral("manifest_path")) ?
          chooseJson(candidate ? AppLanguage::source("选择与报告匹配的候选清单") :
                                 AppLanguage::source("选择与报告匹配的参考清单"), {}) :
          QFileDialog::getOpenFileName(this, translated(candidate ? AppLanguage::source("选择与报告匹配的候选 PLY") :
                                                                   AppLanguage::source("选择与报告匹配的参考 PLY")),
                                       {}, QStringLiteral("PLY (*.ply)"));
      if (file.isEmpty()) return;
      args << (candidate ? QStringLiteral("--candidate-input") : QStringLiteral("--reference-input")) << file;
    }
    const auto parent = QFileDialog::getExistingDirectory(this,
        translated(AppLanguage::source("选择复算结果的父目录，将新建子目录")));
    if (!parent.isEmpty()) launch(args, parent, true);
  }
  void launch(QStringList args, const QString &parent, bool replay) {
    mReplaying = replay;
    mReplayVerified = false;
    mReplayNotice = nullptr;
    if (!QFileInfo(mScript).isFile())
      return finish(AppLanguage::source("无法启动几何评价。请检查 Python 和评价脚本。"), mScript);
    mDestination = QDir(parent).filePath(
        QStringLiteral("geometry-") + QUuid::createUuid().toString(QUuid::WithoutBraces));
    args << QStringLiteral("--output-directory") << mDestination;
    if (!replay && mBvh->isChecked()) args << QStringLiteral("--mesh-search") << QStringLiteral("bvh");
    mOutput.clear();
    mError.clear();
    if (!replay) {
      mDetail.clear();
      mReport = {};
    }
    mBusy = true;
    refresh();
    mWorker->setArguments(args);
    mWorker->start();
  }
  void drain() {
    mOutput += mWorker->readAllStandardOutput().left(65536 - mOutput.size());
    mError += mWorker->readAllStandardError().left(4096 - mError.size());
  }
  // Only describe the main result stored in this report. The controls can point
  // at a different request, and the original files need not be present.
  static QString distanceDefinition(const QString &key) {
    if (key == QStringLiteral("point_to_bounded_analytic_plane"))
      return translated(AppLanguage::source("到有限平面片"));
    if (key == QStringLiteral("point_to_triangle_surface_unsigned_float64") ||
        key == QStringLiteral("point_to_triangle_surface_unsigned_float64_bvh_v1"))
      return translated(AppLanguage::source("到三角面"));
    if (key == QStringLiteral("nearest_point_euclidean_scipy") || key == QStringLiteral("nearest_point_euclidean_numpy"))
      return translated(AppLanguage::source("到最近点"));
    if (key == QStringLiteral("no_query_samples")) return translated(AppLanguage::source("无查询样本"));
    if (key == QStringLiteral("empty_target")) return translated(AppLanguage::source("目标为空"));
    return {};
  }
  static QString inputId(const QJsonObject &source) {
    if (source.value(QStringLiteral("kind")) == QStringLiteral("bounded_analytic_plane"))
      return translated(AppLanguage::source("有限解析平面"));
    const auto hash = source.value(QStringLiteral("sha256")).toString().toLatin1();
    if (!hasDigest(source))
      return translated(AppLanguage::source("未提供"));
    return QStringLiteral("SHA-256 %1…").arg(QString::fromLatin1(hash.left(12)));
  }
  static QString reportDetails(const QJsonObject &report) {
    const auto totals = report.value(QStringLiteral("completeness")).toObject();
    const int covered = totals.value(QStringLiteral("covered_count")).toInt(-1);
    const int count = totals.value(QStringLiteral("reference_sample_count")).toInt(-1);
    const double threshold = totals.value(QStringLiteral("threshold")).toDouble(-1.);
    const auto unit = totals.value(QStringLiteral("unit")).toString();
    const auto sampling = report.value(QStringLiteral("sampling")).toObject();
    const int requested = sampling.value(QStringLiteral("requested_count")).toInt(-1);
    const qint64 seed = sampling.value(QStringLiteral("seed")).toInteger(-1);
    const int outsideA = sampling.value(QStringLiteral("candidate_outside_roi")).toInt(-1);
    const int outsideB = sampling.value(QStringLiteral("reference_outside_roi")).toInt(-1);
    if (requested < 1 || requested > 1'000'000 || seed < 0 || seed > 0xffffffffLL ||
        outsideA < 0 || outsideB < 0 || threshold <= 0 ||
        totals.value(QStringLiteral("missing_count")).toInt(-1) != count - covered ||
        unit != report.value(QStringLiteral("evaluation_frame")).toObject().value(QStringLiteral("unit")).toString() ||
        (unit != QStringLiteral("m") && unit != QStringLiteral("cm") && unit != QStringLiteral("mm") &&
         unit != QStringLiteral("unknown"))) return {};

    const auto suffix = QLatin1Char(' ') + (unit == QStringLiteral("unknown") ?
        translated(AppLanguage::source("（单位未知）")) : unit);
    const auto forward = report.value(QStringLiteral("candidate_to_reference")).toObject();
    const auto reverse = report.value(QStringLiteral("reference_to_candidate")).toObject();
    const auto describe = [&](const QJsonObject &direction, const char *label, int outside) -> QString {
      const auto method = distanceDefinition(direction.value(QStringLiteral("definition")).toString());
      const auto stats = direction.value(QStringLiteral("statistics")).toObject();
      const int samples = stats.value(QStringLiteral("sample_count")).toInt(-1);
      const int finite = stats.value(QStringLiteral("finite_count")).toInt(-1);
      const int missing = stats.value(QStringLiteral("missing_or_nonfinite_count")).toInt(-1);
      const auto rmse = stats.value(QStringLiteral("rmse"));
      if (method.isEmpty() || finite < 0 || finite > samples || samples > requested - outside ||
          missing != samples - finite || (finite ? rmse.toDouble(-1.) < 0 : !rmse.isNull())) return {};
      const auto error = finite ? QString::number(rmse.toDouble(), 'g', 10) + suffix : translated(AppLanguage::source("不可用"));
      return translated(AppLanguage::source("%1 · %2 · RMSE %3 · 有效 %4 / %5 · 缺测 %6"))
          .arg(translated(label), method, error).arg(finite).arg(samples).arg(missing);
    };
    const auto a = describe(forward, AppLanguage::source("候选 → 参考"), outsideA);
    const auto b = describe(reverse, AppLanguage::source("参考 → 候选"), outsideB);
    const auto stats = reverse.value(QStringLiteral("statistics")).toObject();
    const int finite = stats.value(QStringLiteral("finite_count")).toInt(-1);
    if (a.isEmpty() || b.isEmpty() || count != stats.value(QStringLiteral("sample_count")).toInt(-1) ||
        covered > finite) return {};
    auto samplingText = translated(AppLanguage::source("每侧请求 %1 · 随机种子 %2 · ROI 外（候选 / 参考）%3 / %4"))
        .arg(requested).arg(seed).arg(outsideA).arg(outsideB);
    const auto shape = sampling.value(QStringLiteral("reference_grid_shape"));
    if (!shape.isNull() && !shape.isUndefined()) {
      const auto grid = shape.toArray();
      if (grid.size() != 2) return {};
      const int u = grid.at(0).toInt(-1), v = grid.at(1).toInt(-1);
      if (u <= 0 || v <= 0 || qint64(u) * v != requested) return {};
      samplingText += QLatin1Char('\n') + translated(AppLanguage::source("参考网格 %1 × %2（单元中心）")).arg(u).arg(v);
    }
    // Uncovered includes finite distances above threshold AND missing distances.
    return QStringList{
        translated(AppLanguage::source("参考 → 候选的覆盖条件为距离 ≤ %1 · 超阈值 %2 · 缺测 %3"))
            .arg(QString::number(threshold, 'g', QLocale::FloatingPointShortest) + suffix)
            .arg(finite - covered).arg(count - finite),
        a, b, samplingText,
        translated(AppLanguage::source("候选 %1 · 参考 %2"))
            .arg(inputId(report.value(QStringLiteral("candidate")).toObject()),
                 inputId(report.value(QStringLiteral("reference")).toObject())),
        translated(AppLanguage::source("仅显示主结果。参考的独立性由用户声明。"))
    }.join(QLatin1Char('\n'));
  }
  void showReport(const QString &path, const QString &expectedStatus = {}) {
    if (!mReplaying) {
      mIndexNote->hide();
      mPath->clear();
    }
    QFile file(path);
    if (QFileInfo(path).isFile() && file.open(QIODevice::ReadOnly) && file.size() <= 16 * 1024 * 1024) {
      const auto bytes = file.read(16 * 1024 * 1024);
      const auto report = QJsonDocument::fromJson(bytes).object();
      const auto status = report.value(QStringLiteral("status")).toString();
      if (!expectedStatus.isEmpty() && status != expectedStatus)
        return finish(AppLanguage::source("无法核对本次评价的输出文件。"), mDestination);
      const auto totals = report.value(QStringLiteral("completeness")).toObject();
      const int covered = totals.value(QStringLiteral("covered_count")).toInt(-1);
      const int count = totals.value(QStringLiteral("reference_sample_count")).toInt(-1);
      if (report.value(QStringLiteral("schema")) == QStringLiteral("gsw.geometry_evaluation/1") &&
          !status.isEmpty() && covered >= 0 && count >= covered) {
        mPath->setText(QDir::toNativeSeparators(path));
        mReportHash = QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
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
        return finish(message, counts + QStringLiteral(" · ") + status, report);
      }
    }
    finish(AppLanguage::source("无法显示报告摘要。请选择不超过 16 MiB 的几何评价报告。"));
  }
  void finish(const char *message, const QString &detail = {}, const QJsonObject &report = {}) {
    mBusy = mCancelling = false;
    mReplayNotice = mReplaying && report.isEmpty() ? message : nullptr;
    mReplayVerified = mReplaying && !report.isEmpty();
    mReplaying = false;
    if (!mReplayNotice) {
      mReport = report;
      mMessage = message;
      mDetail = detail.left(1024);
    }
    refresh();
  }
  void refresh() {
    mInputs->setEnabled(!mBusy);
    mRun->setEnabled(!mBusy);
    mRead->setEnabled(!mBusy);
    mCancel->setEnabled(!mCancelling);
    mCancel->setText(translated(mBusy ? AppLanguage::source("取消评价") : AppLanguage::source("关闭")));
    const bool viewed = !mBusy && !mReport.isEmpty();
    mReplay->setVisible(viewed);
    mReplayNote->setVisible(viewed);
    if (viewed) {
      const bool available = canReplay();
      mReplay->setEnabled(available);
      if (mReplayNotice)
        mReplayNote->setText(translated(mReplayNotice) + QLatin1Char(' ') +
                             translated(AppLanguage::source("仍在回看原报告。")));
      else
        mReplayNote->setText(translated(!available ? AppLanguage::source("缺少请求或完整哈希，输入身份未知。仅可回看。") :
            mReplayVerified ? AppLanguage::source("已按报告核对输入并复算。下方路径指向新报告。") :
                              AppLanguage::source("回看未核对原件。复算使用报告中的请求，需重新选择文件。上方设置仅用于新评价。")));
    }
    const auto busyText = mCancelling ? AppLanguage::source("正在等待评价进程取消…") :
        mReplaying ? AppLanguage::source("正在核对输入并复算…") : AppLanguage::source("正在计算双向几何距离…");
    QStringList lines{translated(mBusy ? busyText : mMessage)};
    if (!mBusy && !mDetail.isEmpty()) lines.append(mDetail);
    if (viewed) {
      const auto details = reportDetails(mReport);
      lines.append(details.isEmpty() ? translated(AppLanguage::source("详细统计缺失或不一致，仅显示原报告的覆盖计数和状态。")) : details);
    }
    mStatus->setText(lines.join(QLatin1Char('\n')));
    mSummaryArea->verticalScrollBar()->setValue(0);
  }

  QString mScript, mDestination, mDetail, mReportHash;
  QJsonObject mReport;
  QByteArray mOutput, mError;
  bool mBusy = false, mCancelling = false, mReplaying = false, mReplayVerified = false;
  const char *mReplayNotice = nullptr;
  static const char *readyMessage() {
    return AppLanguage::source("本次评价使用独立参考，不启动训练，也不写入质量对照。");
  }
  const char *mMessage = readyMessage();
  QWidget *mInputs = new QWidget(this);
  QLineEdit *mRequest = new QLineEdit(mInputs), *mParent = new QLineEdit(mInputs), *mPath = new QLineEdit(this);
  QCheckBox *mBvh = new QCheckBox(mInputs);
  QScrollArea *mSummaryArea = new QScrollArea(this);
  QLabel *mStatus = new QLabel(this), *mIndexNote = new QLabel(this);
  QPushButton *mRun = new QPushButton(this), *mRead = new QPushButton(this), *mCancel = new QPushButton(this);
  QPushButton *mReplay = new QPushButton(this);
  QLabel *mReplayNote = new QLabel(this);
  QProcess *mWorker = new QProcess(this);
};

} // namespace gsw
