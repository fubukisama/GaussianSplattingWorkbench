// Small Qt integration probe. Pass Python, backend root and compiled catalog.rcc.
#include "AppLanguage.h"
#include "QualityComparisonDialog.h"
#include <QApplication>
#include <QCheckBox>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileDialog>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QResource>
#include <QTemporaryDir>
#include <QTimer>
#include <cstdio>
#include <cstdlib>
#include <functional>

namespace {
void check(bool ok, const char *name) {
  std::fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", name);
  if (!ok) std::exit(1);
}
bool until(const std::function<bool()> &ready) {
  QElapsedTimer elapsed;
  elapsed.start();
  while (!ready() && elapsed.elapsed() < 45000) {
    QEventLoop loop;
    QTimer::singleShot(10, &loop, &QEventLoop::quit);
    loop.exec();
  }
  return ready();
}
void save(const QString &path, const QByteArray &data) {
  QFile f(path);
  if (!f.open(QIODevice::WriteOnly | QIODevice::NewOnly) || f.write(data) != data.size()) std::exit(2);
}
QByteArray read(const QString &path) {
  QFile f(path);
  return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
QByteArray digest(const QString &path) {
  return QCryptographicHash::hash(read(path), QCryptographicHash::Sha256).toHex();
}
QByteArray grid() {
  QByteArray ply("ply\nformat ascii 1.0\nelement vertex 10201\nproperty double x\nproperty double y\n"
                 "property double z\nelement face 20000\nproperty list uchar int vertex_indices\nend_header\n");
  for (int y = 0; y <= 100; ++y)
    for (int x = 0; x <= 100; ++x)
      ply += QByteArray::number(x) + " " + QByteArray::number(y) + " 0\n";
  for (int y = 0; y < 100; ++y)
    for (int x = 0; x < 100; ++x) {
      const int i = y * 101 + x;
      const auto a = QByteArray::number(i), c = QByteArray::number(i + 102);
      ply += "3 " + a + " " + QByteArray::number(i+1) + " " + c + "\n";
      ply += "3 " + a + " " + c + " " + QByteArray::number(i+101) + "\n";
    }
  return ply;
}
} // namespace

int main(int argc, char **argv) {
  QApplication app(argc, argv);
  const auto args = app.arguments();
  check(args.size() == 4 && QResource::registerResource(args[3]) && gsw::AppLanguage::initialize("zh_CN"),
        "real Qt catalogs loaded");
  QTemporaryDir fixture;
  const QDir root(fixture.path());
  const auto out = root.filePath(QString::fromUtf8("新结果 01"));
  check(fixture.isValid() && root.mkdir(out), "isolated synthetic output directory");
  const auto config = root.filePath(QString::fromUtf8("评价 请求.json"));
  const auto big = root.filePath("large.json"), bad = root.filePath("bad.json");
  const auto sentinel = root.filePath("unchanged.gswproject"), ply = root.filePath("grid.ply");
  const QByteArray json = R"({
    "schema":"gsw.geometry_evaluation_request/1","evaluation_frame":{"id":"survey","unit":"m"},
    "candidate":{"kind":"mesh","path":"grid.ply","frame":"a","unit":"m",
      "to_evaluation":{"s":1,"R":[[1,0,0],[0,1,0],[0,0,1]],"t":[0,0,0],"input_frame":"a","output_frame":"survey"}},
    "reference":{"kind":"plane_patch","origin":[0,0,0.125],"axis_u":[1,0,0],"axis_v":[0,1,0],
      "range_u":[0,100],"range_v":[0,100],"frame":"b","unit":"m",
      "to_evaluation":{"s":1,"R":[[1,0,0],[0,1,0],[0,0,1]],"t":[0,0,0],"input_frame":"b","output_frame":"survey"},
      "provenance":{"role":"independent_reference","source":"analytic test plane"}},
    "sampling":{"count":32,"seed":470219},"coverage_threshold":0.125})";
  save(ply, grid());
  save(config, json);
  save(big, QByteArray(json).replace("\"count\":32", "\"count\":10001"));
  save(bad, QByteArray(json).replace("independent_reference", "unverified"));
  save(sentinel, "project sentinel");
  const auto initialGrid = digest(ply);
  const auto env = QProcessEnvironment::systemEnvironment();
  gsw::QualityComparisonDialog comparison(args[1], args[2], root.path(), env);
  const auto baseline = root.filePath("kept-baseline.json"), candidate = root.filePath("kept-candidate.json");
  const QByteArray quality = R"({"version":1,"identity":{"dataset_id":"synthetic","viewset_id":"held-out",
    "resolution_id":"test","mask_id":"none","metric_protocol_id":"fixture"},"split":"held_out",
    "metrics":{"psnr":30.0,"ssim":0.92,"lpips":0.12},"settings":{"iterations":90}})";
  save(baseline, quality);
  save(candidate, QByteArray(quality).replace("30.0", "29.9"));
  comparison.setReportPaths(baseline, candidate);
  const auto contract = comparison.contract();
  comparison.show();
  const auto entry = comparison.findChild<QPushButton *>("geometryEvaluationButton");
  check(entry && entry->isVisible(), "actual comparison window exposes independent entry");
  comparison.findChild<QPushButton *>("qualityCompareButton")->click();
  check(comparison.isRunning() && !entry->isEnabled(), "geometry entry disabled during comparison");
  check(until([&]{ return !comparison.isRunning(); }) && entry->isEnabled(), "real comparison completed");
  const auto previous = comparison.comparisonReport();
  check(previous["status"] == "unverified", "existing quality comparison keeps its own verdict");
  auto open = [&]() {
    entry->click();
    return comparison.findChild<QDialog *>("geometryEvaluationDialog");
  };
  QPointer<QDialog> dialog = open();
  check(dialog && dialog->isVisible() && dialog->isModal(), "opens one window-modal evaluator");
  auto *request = dialog->findChild<QLineEdit *>("geometryRequest");
  auto *parent = dialog->findChild<QLineEdit *>("geometryOutputParent");
  auto *bvh = dialog->findChild<QCheckBox *>("geometryMeshBvh");
  auto *run = dialog->findChild<QPushButton *>("geometryRun");
  auto *cancel = dialog->findChild<QPushButton *>("geometryCancel");
  auto *status = dialog->findChild<QLabel *>("geometryStatus");
  auto *report = dialog->findChild<QLineEdit *>("geometryReportPath");
  auto *worker = dialog->findChild<QProcess *>();
  auto *indexNote = dialog->findChild<QLabel *>("geometryIndexUsed");
  check(request && parent && bvh && run && cancel && status && report && worker && indexNote &&
        !bvh->isChecked() && worker->state() == QProcess::NotRunning, "default unchecked without launch");
  run->click();
  check(run->isEnabled() && !status->text().isEmpty() && worker->arguments().isEmpty(), "missing inputs do not launch");
  request->setText(config);
  parent->setText(out);
  auto start = [&](bool indexed) {
    bvh->setChecked(indexed);
    run->click();
    const auto command = worker->arguments();
    const auto script = QDir(args[2]).filePath("native/worker/geometry_evaluation.py");
    check(command.size() == (indexed ? 8 : 6) && command.mid(0,5) ==
          QStringList{"-B",script,"--config",request->text(),"--output-directory"} &&
          QFileInfo(command[5]).absolutePath() == out &&
          (!indexed || command.mid(6) == QStringList{"--mesh-search","bvh"}) &&
          !run->isEnabled() && !bvh->isEnabled(), indexed ? "exact optional BVH arguments" : "legacy command unchanged");
    return command[5];
  };
  auto wait = [&] {
    check(until([&] { return run->isEnabled() && worker->state() == QProcess::NotRunning; }), "asynchronous completion");
  };
  auto verify = [&](const QString &folder, int count, bool indexed) {
    wait();
    const auto path = QDir(folder).filePath("report.json"), distances = QDir(folder).filePath("distances.npz");
    const auto data = QJsonDocument::fromJson(read(path)).object();
    const auto totals = data["completeness"].toObject();
    const auto expected = QStringLiteral("point_to_triangle_surface_unsigned_float64") + (indexed ? "_bvh_v1" : "");
    check(QDir::fromNativeSeparators(report->text()) == path && data["schema"] == "gsw.geometry_evaluation/1" &&
        data["request"].toObject() == QJsonDocument::fromJson(read(request->text())).object() &&
        data["reference_to_candidate"].toObject()["definition"] == expected &&
        totals["covered_count"].toInt() == count && totals["reference_sample_count"].toInt() == count &&
        totals["threshold"].toDouble() == .125 && status->text().contains(QString::number(count) + " / " + QString::number(count)) &&
        data["physical_model_accuracy_certified"].toBool(true) == false && QFileInfo(distances).size() > 0 &&
        data["artifacts"].toObject()["distances"].toObject()["sha256"].toString().toLatin1() == digest(distances),
        "real report, request, search mode, coverage, physical disclaimer and NPZ digest");
    check(indexNote->isVisible() == indexed, "summary identifies actual indexed directions");
    std::fprintf(stderr, "NPZ count=%d bvh=%d sha256=%s\n", count, indexed, digest(distances).constData());
    return path;
  };
  const auto old = verify(start(false), 32, false);
  const auto original = digest(old);
  const auto fresh = start(true);
  const auto command = worker->arguments();
  const auto chinese = dialog->windowTitle();
  check(gsw::AppLanguage::apply("en_US", false) && dialog->windowTitle() == "Independent Geometry Evaluation" &&
        bvh->text().contains("CPU BVH") && chinese != dialog->windowTitle(), "English updates during execution");
  check(gsw::AppLanguage::apply("ja_JP", false) && dialog->windowTitle() == QString::fromUtf8("形状の独立評価") &&
        worker->arguments() == command && bvh->isChecked(), "Japanese switch preserves exact run");
  verify(fresh, 32, true);
  check(digest(QDir(fresh).filePath("distances.npz")) == digest(QFileInfo(old).dir().filePath("distances.npz")),
        "default and BVH archives byte-identical");
  const auto unknown = root.filePath("unknown.json"), outside = root.filePath("outside.json");
  save(unknown, QByteArray(json).replace("\"unit\":\"m\"", "\"unit\":\"unknown\""));
  save(outside, QByteArray(json).replace("\"sampling\":",
      "\"roi\":{\"min\":[0,0,2],\"max\":[100,100,3],\"frame\":\"survey\",\"unit\":\"m\"},\"sampling\":"));
  request->setText(unknown);
  check(report->text().isEmpty() && !indexNote->isVisible(), "editing inputs clears the previous summary path and search note");
  start(true);
  wait();
  check(status->text().contains("measured_unknown_units") && status->text().contains(QString::fromUtf8("物理単位")),
        "unknown units are explicit in the Japanese summary");
  request->setText(outside);
  start(false);
  wait();
  check(status->text().contains("no_reference_samples_in_roi") && status->text().contains("0 / 0") &&
        status->text().contains(QString::fromUtf8("欠測")) && !indexNote->isVisible(),
        "empty ROI remains missing, with no stale index note");
  request->setText(bad);
  const auto invalid = start(true);
  wait();
  check(status->text().contains("geometry_independent_reference_declaration_required") &&
        report->text().isEmpty() && !QFileInfo::exists(invalid), "failure displayed, no stale success or partial output");
  request->setText(big);
  const auto limit = start(false);
  wait();
  check(status->text().contains("geometry_distance_resource_limit") && !QFileInfo::exists(limit),
        "default rejects 200020000 pairs");
  const auto cancelled = start(true);
  check(until([&]{ return worker->state() == QProcess::Running; }), "cancel targets a running worker");
  cancel->click();
  wait();
  check(worker->exitCode() == 130 && !QFileInfo::exists(cancelled) && report->text().isEmpty(),
        "cooperative stdin cancellation, exit 130, no result");
  const auto closing = start(true);
  dialog->close();
  wait();
  check(dialog && dialog->isVisible() && worker->exitCode() == 130 && !QFileInfo::exists(closing),
        "closing during launch requests cancellation and keeps the result visible");
  verify(start(true), 10001, true);
  dialog->close();
  check(until([&] { return dialog.isNull(); }), "dialog destroyed cleanly");
  dialog = open();
  check(dialog && !dialog->findChild<QCheckBox *>("geometryMeshBvh")->isChecked(),
        "reopen resets optional mode");
  QTimer::singleShot(100, dialog, [old] {
    auto *picker = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
    check(picker, "native Qt report picker");
    auto *edit = picker->findChild<QLineEdit *>("fileNameEdit");
    check(edit, "Qt report picker filename field");
    edit->setFocus();
    edit->setText(old);
    QTimer::singleShot(250, picker, [picker] { QMetaObject::invokeMethod(picker, "accept"); });
    QTimer::singleShot(5000, picker, [picker] { picker->reject(); });
  });
  dialog->findChild<QPushButton *>("geometryReadReport")->click();
  check(dialog->findChild<QLabel *>("geometryStatus")->text().contains("32 / 32") &&
        dialog->findChild<QProcess *>()->arguments().isEmpty(), "saved original report reopened without evaluation");
  check(gsw::AppLanguage::apply("zh_CN", false) && dialog->windowTitle() == chinese &&
        dialog->findChild<QLabel *>("geometryStatus")->text().contains("32 / 32"), "Chinese summary refreshed");
  dialog->close();
  check(digest(old) == original && read(config) == json && digest(ply) == initialGrid &&
        read(sentinel) == "project sentinel" && comparison.contract() == contract &&
        comparison.findChild<QLineEdit *>("qualityBaselinePath")->text() == baseline &&
        comparison.findChild<QLineEdit *>("qualityCandidatePath")->text() == candidate &&
        comparison.comparisonReport() == previous && read(baseline) == quality && QDir(out).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size() == 5,
        "inputs, previous result, project sentinel and comparison contract unchanged");
  gsw::QualityComparisonDialog broken(root.filePath("missing-python"), args[2], root.path(), env);
  broken.show();
  broken.findChild<QPushButton *>("geometryEvaluationButton")->click();
  auto *failed = broken.findChild<QDialog *>("geometryEvaluationDialog");
  failed->findChild<QLineEdit *>("geometryRequest")->setText(config);
  failed->findChild<QLineEdit *>("geometryOutputParent")->setText(out);
  auto *launch = failed->findChild<QPushButton *>("geometryRun");
  launch->click();
  check(until([&]{ return launch->isEnabled(); }) &&
        failed->findChild<QLabel *>("geometryStatus")->text().contains("Python") &&
        failed->findChild<QLineEdit *>("geometryReportPath")->text().isEmpty(),
        "missing Python reports a launch failure and restores controls");
  return 0;
}
