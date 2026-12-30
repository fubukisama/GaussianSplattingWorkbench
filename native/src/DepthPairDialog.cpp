#include "DepthPairDialog.h"

#include "AppLanguage.h"
#include "BackendLocator.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QFileDialog>
#include <QGridLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFileInfo>
#include <utility>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QUrl>
#include <QUuid>
#include <QVBoxLayout>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace gsw {
namespace {
QString translated(const char *key) { return QCoreApplication::translate("Workbench", key); }

QString explain(const QString &code) {
  if (code == "location")
    return translated(AppLanguage::source("请在当前工程和两份输入目录之外选择已有文件夹。目标子目录必须是新的。"));
  if (code.startsWith("runtime"))
    return translated(AppLanguage::source("无法运行比较工具。请检查后端中的 compare_depth_frames.py、Python 环境及依赖。"));
  if (code == "unconfirmed")
    return translated(AppLanguage::source("未能确认保存结果。请先检查下方新目录，勿重复写入。"));
  if (code == "desktop")
    return translated(AppLanguage::source("无法打开文件夹。请复制下方工程路径。"));
  if (code == "camera_scale_export_invalid_geometry_provenance")
    return translated(AppLanguage::source("坐标记录复核失败。大原点的反算差异可能超出导出容差。请检查原始变换及单位。"));
  if (code == "depth_pair_declared_metric_required" || code == "camera_conflicting_units")
    return translated(AppLanguage::source("缺少一致的尺度依据。来源单位须明确声明为 m、cm 或 mm。"));
  if (code == "depth_pair_already_in_target" || code == "depth_pair_wrong_target")
    return translated(AppLanguage::source("目标须与参考点云的框架一致，并与来源点云的框架不同。"));
  if (code == "depth_pair_different_data" || code == "depth_pair_different_contract")
    return translated(AppLanguage::source("两份点云的数据身份、训练合同、模型或迭代不一致。"));
  if (code.contains("xyz") || code == "depth_pair_bad_point_count" || code == "depth_pair_ply_hash")
    return translated(AppLanguage::source("请检查原始纯 XYZ 点云及其摘要。缺失、损坏或含高斯属性的 PLY 无法比较。"));
  if (code == "depth_pair_plan_changed" || code == "depth_pair_source_changed")
    return translated(AppLanguage::source("输入在预览后发生变化。请核对原件并重新预览。"));
  if (code == "depth_pair_fresh_output_required" || code == "depth_pair_source_overlap" ||
      code == "geometry_unsafe_path")
    return translated(AppLanguage::source("路径冲突、含链接或目录已存在。请选择独立的本地路径。"));
  return translated(AppLanguage::source("无法核实原始深度成果。请检查 manifest.json、坐标记录、完整训练合同和已应用状态。"));
}

QString json(const QJsonValue &value) {
  auto data = QJsonDocument(QJsonArray{value}).toJson(QJsonDocument::Compact);
  return QString::fromUtf8(data.mid(1, data.size() - 2));
}

QString describe(const QJsonObject &plan, const QString &digest, bool saved) {
  const auto layer = plan["layer"].toObject(), reference = plan["reference"].toObject();
  const auto t = plan["transform"].toObject();
  const auto line = [](const QJsonObject &item) {
    return translated(AppLanguage::source("%1 · %2 点 · %3 · 每单位 %4 m · 提取变换已应用"))
        .arg(item["frame"].toString(), json(item["point_count"]), item["unit"].toString(),
             json(item["meters_per_unit"]));
  };
  return QStringList{
      translated(AppLanguage::source("来源  %1")).arg(line(layer)),
      translated(AppLanguage::source("参考  %1")).arg(line(reference)), {},
      saved ? translated(AppLanguage::source("副本已转换一次。原始图层已保留并隐藏。"))
            : translated(AppLanguage::source("待应用于副本的变换（尚未写入）")),
      QStringLiteral("p′ = s R p + t     s = %1").arg(json(t["s"])),
      QStringLiteral("R = %1").arg(json(t["R"])), QStringLiteral("t = %1").arg(json(t["t"])),
      translated(AppLanguage::source("来源首点  %1 → %2")).arg(json(layer["first_xyz"]), json(plan["first_mapped_xyz"])),
      {}, translated(AppLanguage::source("训练合同  %1")).arg(plan["training_contract_sha256"].toString()),
      translated(AppLanguage::source("计划摘要  %1")).arg(digest),
      translated(AppLanguage::source("只读预览记录（含提取状态、尺度依据和完整坐标链）")),
      QString::fromUtf8(QJsonDocument(plan).toJson(QJsonDocument::Indented))}.join('\n');
}

bool validPreview(const QJsonObject &plan, const QString &digest, const QString &target) {
  static const QRegularExpression sha(QStringLiteral("\\A[0-9a-f]{64}\\z"));
  const auto a = plan["layer"].toObject(), b = plan["reference"].toObject(), t = plan["transform"].toObject();
  const auto rotation = t["R"].toArray();
  return plan["schema"] == "gsw.depth_pair_plan/1" && sha.match(digest).hasMatch() &&
      sha.match(plan["training_contract_sha256"].toString()).hasMatch() &&
      a["extraction_applied"] == true && b["extraction_applied"] == true &&
      a["frame"].isString() && a["frame"] != target && b["frame"] == target &&
      t["applied"] == false && t["input_frame"] == a["frame"] && t["output_frame"] == target &&
      t["s"].toDouble() > 0 && t["t"].toArray().size() == 3 && rotation.size() == 3 &&
      rotation[0].toArray().size() == 3 && rotation[1].toArray().size() == 3 && rotation[2].toArray().size() == 3;
}

class DepthPairDialog final : public QDialog {
  enum State { Idle, Reading, Ready, Writing, Saved, Stopping };
  State state = Idle;
  QLineEdit *layer, *reference, *destination;
  QComboBox *target;
  QCheckBox *confirm;
  QPlainTextEdit *details;
  QPushButton *preview, *choose, *create, *folder, *closeButton;
  QWidget *inputs;
  QLabel *status;
  QProcess process;
  QByteArray output;
  QJsonObject plan;
  QString digest, error, directory, script, python;
  std::function<QString()> projectRoot;
  RuntimeComponentEnvironmentResult (*environment)(const QString &);

public:
  DepthPairDialog(QWidget *owner, std::function<QString()> currentRoot,
                  RuntimeComponentEnvironmentResult (*factory)(const QString &))
      : QDialog(owner), projectRoot(std::move(currentRoot)), environment(factory) {
    setObjectName(QStringLiteral("depthPairDialog"));
    setAttribute(Qt::WA_DeleteOnClose);
    resize(780, 590);
    AppLanguage::bind(this, "windowTitle", AppLanguage::source("比较深度点云"));
    auto *body = new QVBoxLayout(this);
    auto *hint = AppLanguage::text(new QLabel(this), AppLanguage::source("选择同一训练合同的两份原始 XYZ 深度成果（3DGS 或 2DGS）。不处理高斯模型，不做自动配准，不更改当前工程。"));
    hint->setWordWrap(true);
    body->addWidget(hint);
    inputs = new QWidget(this);
    auto *form = new QGridLayout(inputs);
    form->setContentsMargins(0, 0, 0, 0);
    const auto pathRow = [this, form](int row, const char *key, const QString &name) {
      auto *field = new QLineEdit(inputs);
      field->setObjectName(name);
      field->setPlaceholderText(QStringLiteral("manifest.json"));
      auto *label = AppLanguage::text(new QLabel(inputs), key);
      label->setBuddy(field);
      auto *browse = AppLanguage::text(new QPushButton(inputs), AppLanguage::source("浏览…"));
      browse->setObjectName(name + QStringLiteral("Browse"));
      AppLanguage::bind(browse, "accessibleName", key);
      form->addWidget(label, row, 0);
      form->addWidget(field, row, 1);
      form->addWidget(browse, row, 2);
      connect(browse, &QPushButton::clicked, this, [this, key, field] {
        const QString path = QFileDialog::getOpenFileName(this, translated(key), field->text(),
            QStringLiteral("manifest.json (manifest.json)"), nullptr, QFileDialog::ReadOnly | QFileDialog::DontResolveSymlinks);
        if (!path.isEmpty()) field->setText(QDir::toNativeSeparators(path));
      });
      connect(field, &QLineEdit::textChanged, this, [this] { resetPlan(); });
      return field;
    };
    layer = pathRow(0, AppLanguage::source("来源清单"), QStringLiteral("depthLayer"));
    reference = pathRow(1, AppLanguage::source("参考清单"), QStringLiteral("depthReference"));
    target = new QComboBox(inputs);
    target->setObjectName(QStringLiteral("depthTarget"));
    const auto item = [this](const char *text, const QString &frame) {
      target->addItem(QString(), frame);
      AppLanguage::bindComboItem(target, target->count() - 1, text);
    };
    item(AppLanguage::source("请选择参考框架"), {});
    item(AppLanguage::source("来源框架 (source)"), QStringLiteral("source"));
    item(AppLanguage::source("规范框架 (canonical)"), QStringLiteral("canonical"));
    item(AppLanguage::source("训练框架 (training)"), QStringLiteral("training"));
    form->addWidget(AppLanguage::text(new QLabel(inputs), AppLanguage::source("目标框架")), 2, 0);
    form->addWidget(target, 2, 1);
    preview = AppLanguage::text(new QPushButton(inputs), AppLanguage::source("只读预览"));
    preview->setObjectName(QStringLiteral("depthPreview"));
    form->addWidget(preview, 2, 2);
    body->addWidget(inputs);
    status = new QLabel(this);
    status->setObjectName(QStringLiteral("depthStatus"));
    status->setTextFormat(Qt::PlainText);
    status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    status->setWordWrap(true);
    body->addWidget(status);
    details = new QPlainTextEdit(this);
    details->setReadOnly(true);
    details->setObjectName(QStringLiteral("depthEvidence"));
    body->addWidget(details, 1);
    auto *out = new QHBoxLayout;
    choose = AppLanguage::text(new QPushButton(this), AppLanguage::source("选择保存位置…"));
    choose->setObjectName(QStringLiteral("depthChoose"));
    destination = new QLineEdit(this);
    destination->setReadOnly(true);
    destination->setObjectName(QStringLiteral("depthDestination"));
    AppLanguage::bind(destination, "placeholderText", AppLanguage::source("在所选文件夹内创建全新的独立工程"));
    out->addWidget(choose);
    out->addWidget(destination, 1);
    folder = AppLanguage::text(new QPushButton(this), AppLanguage::source("打开所在文件夹"));
    folder->setObjectName(QStringLiteral("depthOpenFolder"));
    out->addWidget(folder);
    body->addLayout(out);
    confirm = AppLanguage::text(new QCheckBox(this), AppLanguage::source("我已核对变换和保存位置，确认仅转换来源副本一次。"));
    confirm->setObjectName(QStringLiteral("depthConfirm"));
    body->addWidget(confirm);
    auto *buttons = new QHBoxLayout;
    buttons->addStretch();
    create = AppLanguage::text(new QPushButton(this), AppLanguage::source("创建独立比较工程"));
    create->setObjectName(QStringLiteral("depthCreate"));
    buttons->addWidget(create);
    closeButton = new QPushButton(this);
    closeButton->setObjectName(QStringLiteral("depthClose"));
    buttons->addWidget(closeButton);
    body->addLayout(buttons);
    for (auto *button : findChildren<QPushButton *>()) button->setAutoDefault(false);
    connect(target, &QComboBox::currentIndexChanged, this, [this] { resetPlan(); });
    connect(preview, &QPushButton::clicked, this, [this] { start(false); });
    connect(create, &QPushButton::clicked, this, [this] { start(true); });
    connect(confirm, &QCheckBox::toggled, this, [this](bool checked) {
      create->setEnabled(state == Ready && !directory.isEmpty() && checked);
    });
    connect(choose, &QPushButton::clicked, this, [this] {
      const QString parent = QFileDialog::getExistingDirectory(this, choose->text(), {},
          QFileDialog::ReadOnly | QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
      if (parent.isEmpty()) return;
      confirm->setChecked(false);
      directory = QDir(parent).filePath(QStringLiteral("GSW-depth-") + QUuid::createUuid().toString(QUuid::Id128));
      if (!safeDestination()) {
        directory.clear();
        error = QStringLiteral("location");
      } else error.clear();
      refresh();
    });
    connect(folder, &QPushButton::clicked, this, [this] {
      if (!QFileInfo(directory).isDir() || !QDesktopServices::openUrl(QUrl::fromLocalFile(directory))) {
        error = QStringLiteral("desktop");
        refresh();
      }
    });
    connect(closeButton, &QPushButton::clicked, this, &DepthPairDialog::reject);
    process.setParent(this);
    process.setStandardErrorFile(QProcess::nullDevice());
#ifdef Q_OS_WIN
    process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args) {
      args->flags |= CREATE_NO_WINDOW;
    });
#endif
    connect(&process, &QProcess::started, this, [this] {
      if (state == Stopping) process.kill();
    });
    connect(&process, &QProcess::readyReadStandardOutput, this, [this] { readOutput(); });
    connect(&process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus exit) {
      if (state == Stopping) return QDialog::reject();
      if (state != Reading && state != Writing) return;
      readOutput();
      finish(code, exit);
    });
    connect(&process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError reason) {
      if (reason != QProcess::FailedToStart) return;
      if (state == Stopping) return QDialog::reject();
      resetPlan(QStringLiteral("runtime"));
    });
    AppLanguage::onChanged(this, [this] { refresh(); });
    refresh();
  }

private:
  void reject() override {
    // Read-only previews may be interrupted. Keep the writer in the visible
    // dialog through its atomic publication or cleanup, never detach it.
    if (state == Writing || state == Stopping) return;
    if (state == Reading && process.state() != QProcess::NotRunning) {
      state = Stopping;
      setEnabled(false);
      process.kill();
      return;
    }
    QDialog::reject();
  }

  void resetPlan(const QString &reason = {}) {
    plan = {};
    digest.clear();
    directory.clear();
    confirm->setChecked(false);
    error = reason;
    state = Idle;
    refresh();
  }

  QString project() const {
    return directory.isEmpty() ? QString() : QDir(directory).filePath(QStringLiteral("comparison.gsw.json"));
  }

  bool safeDestination() const {
    const QFileInfo result(directory);
    const auto parent = result.dir().canonicalPath();
    if (directory.isEmpty() || !result.isAbsolute() || result.exists() || parent.isEmpty()) return false;
    for (const auto &path : {projectRoot(), QFileInfo(layer->text()).absolutePath(), QFileInfo(reference->text()).absolutePath()}) {
      if (path.isEmpty()) continue;
      const auto root = QDir(path).canonicalPath();
      if (root.isEmpty()) return false;
      const auto relative = QDir(root).relativeFilePath(parent);
      if (!QDir::isAbsolutePath(relative) && relative != ".." && !relative.startsWith("../")) return false;
    }
    return true;
  }

  void refresh() {
    const bool ready = state == Ready, saved = state == Saved;
    inputs->setEnabled(ready || state == Idle);
    preview->setEnabled(!layer->text().isEmpty() && !reference->text().isEmpty() && target->currentIndex() > 0);
    choose->setEnabled(ready);
    destination->setText(QDir::toNativeSeparators(project()));
    destination->setToolTip(destination->text().toHtmlEscaped());
    confirm->setEnabled(ready && !directory.isEmpty());
    create->setEnabled(confirm->isEnabled() && confirm->isChecked());
    closeButton->setEnabled(state != Writing);
    closeButton->setText(state == Reading ? translated(AppLanguage::source("取消预览")) : translated(AppLanguage::source("关闭")));
    folder->setVisible(saved);
    details->setPlainText(plan.isEmpty() ? QString() : describe(plan, digest, saved));
    if (!error.isEmpty()) status->setText(explain(error) + QStringLiteral("  [") + error + ']');
    else if (state == Reading) status->setText(translated(AppLanguage::source("正在只读核对两份清单和点云…")));
    else if (state == Writing) status->setText(translated(AppLanguage::source("正在复核并写入独立工程。请等待完成后再关闭。")));
    else if (saved) status->setText(translated(AppLanguage::source("已创建独立工程。可在工作台中手动打开下方 comparison.gsw.json。")));
    else if (ready) status->setText(translated(AppLanguage::source("核对下方记录后选择保存位置。视口可能已有显示映射，无需再做图层变换。")));
    else status->setText(translated(AppLanguage::source("请选择两份 manifest.json 和参考框架，再点击只读预览。")));
  }

  void start(bool write) {
    if (write) {
      if (state != Ready || !confirm->isChecked() || digest.isEmpty()) return;
      if (!safeDestination()) {
        confirm->setChecked(false);
        directory.clear();
        error = QStringLiteral("location");
        refresh();
        return;
      }
    } else {
      if ((state != Idle && state != Ready) || !preview->isEnabled()) return;
      resetPlan();
      const auto root = BackendLocator::findRepositoryRoot(QCoreApplication::applicationDirPath(),
                                                          qEnvironmentVariable("GSW_BACKEND_ROOT"));
      python = root.isEmpty() ? QString() : BackendLocator::findGaussianPython(root);
      script = QDir(root).filePath(QStringLiteral("scripts/compare_depth_frames.py"));
      if (python.isEmpty() || !QFileInfo(script).isFile()) return resetPlan(QStringLiteral("runtime"));
      process.setWorkingDirectory(root);
    }
    const auto env = environment(python);
    if (!env.ready()) return resetPlan(env.errorCode);
    process.setProcessEnvironment(env.environment);
    QStringList args{QStringLiteral("-B"), script,
                     QStringLiteral("--layer"), layer->text(),
                     QStringLiteral("--reference"), reference->text(),
                     QStringLiteral("--target-frame"), target->currentData().toString()};
    if (write) args << QStringLiteral("--apply") << digest << QStringLiteral("--output-directory") << directory;
    state = write ? Writing : Reading;
    output.clear();
    error.clear();
    refresh();
    process.start(python, args);
  }

  void readOutput() {
    constexpr auto limit = 16 * 1024 * 1024;
    const auto block = process.readAllStandardOutput();
    if (output.size() + block.size() <= limit) output += block;
    else {
      output.clear();
      process.closeReadChannel(QProcess::StandardOutput);
    }
  }

  void finish(int code, QProcess::ExitStatus exit) {
    const bool writing = state == Writing;
    const auto result = QJsonDocument::fromJson(output).object();
    output.clear();
    const auto received = result["plan"].toObject();
    const auto sha = result["plan_sha256"].toString();
    if (exit == QProcess::NormalExit && code == 2 && result["success"] == false &&
        !result["code"].toString().isEmpty()) return resetPlan(result["code"].toString());
    const bool ok = exit == QProcess::NormalExit && !code && result["success"] == true &&
                    result["applied"] == writing && validPreview(received, sha, target->currentData().toString());
    if (!writing) {
      if (!ok) return resetPlan(QStringLiteral("runtime"));
      plan = received;
      digest = sha;
      state = Ready;
    } else {
      auto applied = plan["transform"].toObject();
      applied["applied"] = true;
      if (!ok || sha != digest || received != plan || result["applied_transform"].toObject() != applied ||
          QDir::fromNativeSeparators(result["project"].toString()) != project() || !QFileInfo(project()).isFile() ||
          !QFileInfo(QDir(directory).filePath(QStringLiteral("comparison.files/application.json"))).isFile()) {
        // A lost reply cannot prove whether the atomic rename happened.
        // Preserve the path for inspection and never offer an automatic retry.
        state = Idle;
        plan = {};
        confirm->setChecked(false);
        error = QStringLiteral("unconfirmed");
      } else state = Saved;
    }
    refresh();
  }
};
} // namespace

void addDepthPairAction(QMenu *menu, QWidget *owner, std::function<QString()> currentProjectRoot,
                        RuntimeComponentEnvironmentResult (*environment)(const QString &)) {
  auto *action = AppLanguage::text(menu->addAction(QString()), AppLanguage::source("比较深度点云…"));
  action->setObjectName(QStringLiteral("depthPairAction"));
  QObject::connect(action, &QAction::triggered, owner, [=] {
    auto *dialog = new DepthPairDialog(owner, currentProjectRoot, environment);
    action->setEnabled(false);
    QObject::connect(dialog, &QObject::destroyed, action, [action] { action->setEnabled(true); });
    dialog->open();
  });
}
} // namespace gsw
