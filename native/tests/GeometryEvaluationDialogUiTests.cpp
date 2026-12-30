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
  const auto firstSummary = status->text();
  const auto relaxed = root.filePath("relaxed.json");
  save(relaxed, QByteArray(json).replace("\"coverage_threshold\":0.125", "\"coverage_threshold\":0.25"));
  request->setText(relaxed);
  const auto second = start(false);
  wait();
  const auto secondData = QJsonDocument::fromJson(read(QDir(second).filePath("report.json"))).object();
  check(secondData["completeness"].toObject()["threshold"].toDouble() == .25 &&
        secondData["completeness"].toObject()["covered_count"].toInt() == 32 &&
        digest(QDir(second).filePath("distances.npz")) == digest(QFileInfo(old).dir().filePath("distances.npz")),
        "only threshold changed, equal geometry, samples, distances and coverage");
  std::fprintf(stderr, "Strict\n%s\nRelaxed\n%s\n", qPrintable(firstSummary), qPrintable(status->text()));
  check(firstSummary != status->text() && firstSummary.contains("≤ 0.125 m") && status->text().contains("≤ 0.25 m") &&
        status->text().contains("32 / 32") && status->text().contains("470219") &&
        status->text().count("RMSE 0.125 m") == 2 && status->text().contains(initialGrid.left(12)),
        "equal coverage still shows the actual threshold, seed, both errors and recorded input ID");
  request->setText(config);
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
  check(status->text().contains("measured_unknown_units") && status->text().contains(QString::fromUtf8("物理単位")) &&
        status->text().count("0.125 （単位不明）") == 3 && !status->text().contains("0.125 m"),
        "unknown units are explicit in the Japanese summary");
  request->setText(outside);
  start(false);
  wait();
  check(status->text().contains("no_reference_samples_in_roi") && status->text().contains("0 / 0") &&
        status->text().contains(QString::fromUtf8("欠測")) && !indexNote->isVisible() &&
        status->text().count("RMSE 利用できません") == 2 && status->text().contains("ROI 外（候補 / 参照）32 / 32"),
        "empty ROI remains missing, with no stale index note");
  // Three strips frame an opening in a 4 m by 3 m facade. The separate
  // reference is the entire plane, with one cell centre per square metre.
  check(gsw::AppLanguage::apply("en_US", false), "switch to English before measuring the opening");
  const auto wall = root.filePath("opening.ply"), opening = root.filePath("opening.json");
  save(wall, "ply\nformat ascii 1.0\nelement vertex 12\nproperty double x\nproperty double y\nproperty double z\n"
      "element face 6\nproperty list uchar int vertex_indices\nend_header\n"
      "0 0 125\n1000 0 125\n1000 3000 125\n0 3000 125\n"
      "3000 0 125\n4000 0 125\n4000 3000 125\n3000 3000 125\n"
      "1000 2000 125\n3000 2000 125\n3000 3000 125\n1000 3000 125\n"
      "3 0 1 2\n3 0 2 3\n3 4 5 6\n3 4 6 7\n3 8 9 10\n3 8 10 11\n");
  const QByteArray openingJson = R"({
    "schema":"gsw.geometry_evaluation_request/1","evaluation_frame":{"id":"survey","unit":"m"},
    "candidate":{"path":"opening.ply","frame":"a","unit":"mm",
      "to_evaluation":{"s":0.001,"R":[[1,0,0],[0,1,0],[0,0,1]],"t":[0,0,0],"input_frame":"a","output_frame":"survey"}},
    "reference":{"kind":"plane_patch","origin":[0,0,0],"axis_u":[1,0,0],"axis_v":[0,1,0],
      "range_u":[0,4],"range_v":[0,3],"frame":"b","unit":"m",
      "to_evaluation":{"s":1,"R":[[1,0,0],[0,1,0],[0,0,1]],"t":[0,0,0],"input_frame":"b","output_frame":"survey"},
      "provenance":{"role":"independent_reference","source":"complete analytic facade"}},
    "sampling":{"count":12,"seed":4294967295,"reference_grid_shape":[4,3]},"coverage_threshold":0.125})";
  save(opening, openingJson);
  request->setText(opening);
  const auto openingDir = start(false);
  wait();
  const auto openingText = status->text();
  const auto wallHash = digest(wall), openingHash = digest(QDir(openingDir).filePath("report.json"));
  std::fprintf(stderr, "Opening\n%s\n", qPrintable(openingText));
  check(openingText.contains("8 / 12") && openingText.contains("Above threshold 4 · Missing 0") &&
        openingText.contains("Candidate → Reference · Distance to bounded plane patch · RMSE 0.125 m") &&
        openingText.contains("Reference → Candidate · Distance to triangle surface · RMSE 0.3145764348 m") &&
        openingText.count("Finite 12 / 12") == 2 && openingText.contains("Seed 4294967295") &&
        openingText.contains("4 × 3") && openingText.contains(wallHash.left(12)),
        "opening shows both finite RMSEs in evaluation units, grid, full seed and finite uncovered samples");
  const auto empty = root.filePath("empty.json");
  save(root.filePath("empty.ply"), "ply\nformat ascii 1.0\nelement vertex 0\nproperty double x\n"
      "property double y\nproperty double z\nend_header\n");
  save(empty, QByteArray(openingJson).replace("opening.ply", "empty.ply"));
  request->setText(empty);
  check(!status->text().contains("RMSE") && !status->text().contains(wallHash.left(12)),
        "changing request clears all prior measurement details");
  start(false);
  wait();
  check(status->text().contains("no_reconstruction") && status->text().contains("0 / 12") &&
        status->text().contains("Above threshold 0 · Missing 12") && status->text().count("RMSE Unavailable") == 2,
        "empty candidate has missing distances, no finite outliers and no invented zero RMSE");
  // Fitting the three anchors removes their 1 cm offset only in the optional
  // diagnostic. Neither a differing point count nor the fit changes the main result.
  const auto points = root.filePath("points.json");
  const auto sourcePoints = root.filePath("points.ply"), controlPoints = root.filePath("control.ply");
  const QByteArray header("ply\nformat ascii 1.0\nelement vertex N\nproperty double x\n"
                          "property double y\nproperty double z\nend_header\n");
  save(sourcePoints, QByteArray(header).replace("N", "3") + "0 0 10\n1000 0 10\n0 1000 10\n");
  save(controlPoints, QByteArray(header).replace("N", "4") + "0 0 0\n100 0 0\n0 100 0\n100 100 0\n");
  save(points, R"({
    "schema":"gsw.geometry_evaluation_request/1","evaluation_frame":{"id":"survey","unit":"cm"},
    "candidate":{"path":"points.ply","frame":"a","unit":"mm",
      "to_evaluation":{"s":0.1,"R":[[1,0,0],[0,1,0],[0,0,1]],"t":[0,0,0],"input_frame":"a","output_frame":"survey"}},
    "reference":{"path":"control.ply","frame":"b","unit":"cm",
      "to_evaluation":{"s":1,"R":[[1,0,0],[0,1,0],[0,0,1]],"t":[0,0,0],"input_frame":"b","output_frame":"survey"},
      "provenance":{"role":"independent_reference","source":"independent square control points"}},
    "sampling":{"count":12,"seed":0},"coverage_threshold":1,
    "diagnostic_registration":{"kind":"rigid","candidate_indices":[0,1,2],"reference_indices":[0,1,2],
      "region":{"min":[0,0,0],"max":[100,100,1],"frame":"survey","unit":"cm"}}})");
  request->setText(points);
  const auto pointsDir = start(false);
  wait();
  const auto after = QJsonDocument::fromJson(read(QDir(pointsDir).filePath("report.json"))).object()
      ["diagnostic_registration"].toObject()["after"].toObject();
  check(after["candidate_to_reference"].toObject()["statistics"].toObject()["rmse"].toDouble(1.) < 1.e-10 &&
        status->text().contains("3 / 4") && status->text().contains("Requested per side 12 · Seed 0") &&
        status->text().contains("Nearest-point distance · RMSE 1 cm · Finite 3 / 3") &&
        status->text().contains("Finite 4 / 4") && status->text().contains("Candidate SHA-256 " + digest(sourcePoints).left(12)) &&
        status->text().contains("Reference SHA-256 " + digest(controlPoints).left(12)),
        "point counts, both input roles and original centimetre error survive a separate diagnostic fit");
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
  const auto readSaved = [&](const QString &path) {
    QTimer::singleShot(100, dialog, [path] {
      auto *picker = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
      check(picker, "native Qt report picker");
      auto *edit = picker->findChild<QLineEdit *>("fileNameEdit");
      check(edit, "Qt report picker filename field");
      edit->setFocus();
      edit->setText(path);
      QTimer::singleShot(250, picker, [picker] { QMetaObject::invokeMethod(picker, "accept"); });
      QTimer::singleShot(5000, picker, [picker] { picker->reject(); });
    });
    dialog->findChild<QPushButton *>("geometryReadReport")->click();
    return dialog->findChild<QLabel *>("geometryStatus")->text();
  };
  const auto moved = QDir(out).filePath("moved"), movedReport = QDir(moved).filePath("report.json");
  check(QDir().rename(openingDir, moved) && QFile::rename(wall, root.filePath("moved.ply")) &&
        digest(movedReport) == openingHash && digest(root.filePath("moved.ply")) == wallHash,
        "move saved output and original mesh without changing either");
  dialog->findChild<QLineEdit *>("geometryRequest")->setText(config);
  check(readSaved(movedReport) == openingText && dialog->findChild<QProcess *>()->arguments().isEmpty(),
        "moved report uses recorded facts despite stale original path and different current request");
  const auto partial = root.filePath("partial.json");
  auto partialData = QJsonDocument::fromJson(read(movedReport)).object();
  partialData.remove("sampling");
  save(partial, QJsonDocument(partialData).toJson());
  const auto fallback = readSaved(partial);
  check(fallback.contains("8 / 12") && fallback.contains("missing or inconsistent") && !fallback.contains("RMSE"),
        "incomplete v1 report retains basic counts without stale details");
  readSaved(old);
  check(dialog->findChild<QLabel *>("geometryStatus")->text().contains("32 / 32") &&
        dialog->findChild<QProcess *>()->arguments().isEmpty(), "saved original report reopened without evaluation");
  check(gsw::AppLanguage::apply("zh_CN", false) && dialog->windowTitle() == chinese &&
        dialog->findChild<QLabel *>("geometryStatus")->text() == firstSummary, "all original facts retranslated in place");
  auto *rerun = dialog->findChild<QPushButton *>("geometryReplay");
  auto *replayNote = dialog->findChild<QLabel *>("geometryReplayNote");
  auto *replayPath = dialog->findChild<QLineEdit *>("geometryReportPath");
  auto *process = dialog->findChild<QProcess *>();
  auto *replayStatus = dialog->findChild<QLabel *>("geometryStatus");
  check(rerun && rerun->isEnabled() && replayNote && replayNote->text().contains("回看未核对原件"),
        "reopening a complete report is view only until explicit file selection");
  const auto legacy = root.filePath("legacy.json");
  auto legacyData = QJsonDocument::fromJson(read(movedReport)).object();
  auto legacyCandidate = legacyData["candidate"].toObject();
  legacyCandidate.remove("sha256");
  legacyData["candidate"] = legacyCandidate;
  save(legacy, QJsonDocument(legacyData).toJson());
  check(readSaved(legacy).contains("8 / 12") && !rerun->isEnabled() && replayNote->text().contains("身份未知") &&
        process->arguments().isEmpty(), "legacy report without a hash remains readable and cannot verify the candidate");
  check(gsw::AppLanguage::apply("ja_JP", false) && replayNote->text().contains("閲覧のみ") &&
        gsw::AppLanguage::apply("en_US", false) && replayNote->text().contains("View only"),
        "read-only notice follows language changes");
  const auto movedMesh = root.filePath("moved.ply"), replayOut = root.filePath("recomputed");
  const auto countRuns = [&] { return QDir(replayOut).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size(); };
  check(root.mkdir(replayOut) && readSaved(movedReport) == openingText && rerun->isEnabled(),
        "moved report permits explicit replay with a different current request");
  const auto pick = [&](const QStringList &paths) {
    int index = 0;
    std::function<void()> select;
    select = [&] {
      auto *picker = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
      check(picker && index < paths.size(), "Qt replay file or destination picker");
      const auto path = paths[index++];
      if (path.isEmpty()) return picker->reject();
      if (picker->fileMode() == QFileDialog::Directory) {
        picker->setDirectory(path);
      } else {
        auto *edit = picker->findChild<QLineEdit *>("fileNameEdit");
        check(edit && picker->windowTitle().contains(index == 1 ? "candidate" : "reference"),
              "file picker explicitly names the input role");
        edit->setFocus();
        edit->setText(path);
      }
      if (index < paths.size())
        QObject::connect(picker, &QDialog::accepted, dialog, [&] { QTimer::singleShot(100, dialog, select); });
      QTimer::singleShot(200, picker, [picker] { QMetaObject::invokeMethod(picker, "accept"); });
      QTimer::singleShot(5000, picker, [picker] { picker->reject(); });
    };
    check(rerun->isVisible() && rerun->isEnabled(), "replay action available");
    QTimer::singleShot(100, dialog, select);
    rerun->click();
    check(index == paths.size(), "replay prompts completed");
  };
  const auto waitReplay = [&] {
    check(until([&] { return rerun->isVisible() && process->state() == QProcess::NotRunning; }),
          "replay returned to report view");
  };
  pick({movedMesh, QString()});
  check(process->arguments().isEmpty() && replayStatus->text() == openingText && countRuns() == 0,
        "cancelling the destination picker leaves the old report and launches nothing");
  const auto other = root.filePath("opening.ply");
  save(other, grid());
  pick({other, replayOut});
  waitReplay();
  check(process->exitCode() == 2 && replayNote->text().contains("Candidate hash mismatch") &&
        QDir::fromNativeSeparators(replayPath->text()) == movedReport && replayStatus->text() == openingText &&
        countRuns() == 0, "different valid mesh under the old name cannot pass verification");
  pick({movedMesh, replayOut});
  dialog->findChild<QPushButton *>("geometryCancel")->click();
  waitReplay();
  check(process->exitCode() == 130 && replayNote->text().contains("original report") &&
        replayStatus->text() == openingText && countRuns() == 0, "worker cancellation preserves the report without publishing");
  const auto samples = digest(QDir(moved).filePath("distances.npz"));
  QString lastPath;
  for (int attempt = 1; attempt <= 2; ++attempt) {
    pick({movedMesh, replayOut});
    waitReplay();
    const auto path = QDir::fromNativeSeparators(replayPath->text());
    check(process->exitCode() == 0 && process->arguments().contains("--replay-report") &&
          !process->arguments().contains("--config") && !process->arguments().contains("--mesh-search") &&
          replayNote->text().contains("Inputs matched") && replayStatus->text() == openingText &&
          path.startsWith(replayOut + "/") && path != lastPath && countRuns() == attempt &&
          digest(QFileInfo(path).dir().filePath("distances.npz")) == samples,
          "renamed mesh and analytic plane reproduce identical samples in a fresh folder");
    lastPath = path;
  }
  const auto pointReport = QDir(pointsDir).filePath("report.json");
  const auto pointText = readSaved(pointReport);
  const auto renamed = root.filePath(QString::fromUtf8("参考 点.ply"));
  const auto controlHash = digest(controlPoints);
  check(QFile::rename(controlPoints, renamed) && pointText.contains("3 / 4") &&
        !replayNote->text().contains("Inputs matched"), "verification state belongs only to the completed rerun");
  const auto lastArgs = process->arguments();
  pick({sourcePoints, QString()});
  check(process->arguments() == lastArgs && replayStatus->text() == pointText && countRuns() == 2,
        "unavailable reference can be left unresolved for read-only viewing");
  save(controlPoints, QByteArray(header).replace("N", "4") + "0 0 1\n100 0 1\n0 100 1\n100 100 1\n");
  pick({sourcePoints, controlPoints, replayOut});
  waitReplay();
  check(process->exitCode() == 2 && replayNote->text().contains("Reference hash mismatch") &&
        replayStatus->text() == pointText && countRuns() == 2, "same-name different reference retains the original report");
  pick({sourcePoints, renamed, replayOut});
  waitReplay();
  check(process->exitCode() == 0 && replayNote->text().contains("Inputs matched") &&
        replayStatus->text() == pointText && countRuns() == 3 && digest(renamed) == controlHash &&
        digest(movedMesh) == wallHash && digest(movedReport) == openingHash &&
        digest(QFileInfo(replayPath->text()).dir().filePath("distances.npz")) == digest(QDir(pointsDir).filePath("distances.npz")),
        "reselected independent reference restores identical main and diagnostic samples and preserves inputs");
  // A moved depth manifest is readable even when the cloud it names is
  // unavailable. The picker can still select it, so exercise the worker error.
  const auto manifest = root.filePath("reference.json"), isolated = QDir(moved).filePath("reference.json");
  const QJsonObject geometry{{"kind", "depth_point_cloud"}, {"path", QFileInfo(renamed).fileName()},
      {"sha256", QString::fromLatin1(controlHash)}, {"point_count", 4}, {"frame", "b"}, {"unit", "cm"},
      {"meters_per_unit", 0.01}, {"surface_semantics", "appearance_proxy_not_material_boundary"}};
  save(manifest, QJsonDocument(QJsonObject{{"schema", "gsw.gs_geometry/1"}, {"geometry", geometry}}).toJson());
  save(isolated, read(manifest));
  auto requestData = QJsonDocument::fromJson(read(points)).object();
  auto ref = requestData["reference"].toObject();
  ref.remove("path");
  ref.insert("manifest_path", QFileInfo(manifest).fileName());
  requestData["reference"] = ref;
  const auto productRequest = root.filePath("product-request.json");
  save(productRequest, QJsonDocument(requestData).toJson());
  dialog->findChild<QLineEdit *>("geometryRequest")->setText(productRequest);
  dialog->findChild<QLineEdit *>("geometryOutputParent")->setText(replayOut);
  auto *productRun = dialog->findChild<QPushButton *>("geometryRun");
  productRun->click();
  check(until([&] { return productRun->isEnabled() && process->state() == QProcess::NotRunning; }) &&
        process->exitCode() == 0 && replayStatus->text() == pointText && countRuns() == 4,
        "reference manifest produces the same synthetic control geometry");
  const auto previousPath = replayPath->text();
  pick({sourcePoints, isolated, replayOut});
  waitReplay();
  check(process->exitCode() == 2 && replayNote->text().contains("Cannot read the reference") &&
        !replayNote->text().contains(root.path()) && replayPath->text() == previousPath &&
        replayStatus->text() == pointText && countRuns() == 4,
        "missing linked reference is explained without a path or fallback to the original location");
  pick({sourcePoints, manifest, replayOut});
  waitReplay();
  check(process->exitCode() == 0 && replayNote->text().contains("Inputs matched") &&
        replayStatus->text() == pointText && countRuns() == 5 && digest(renamed) == controlHash,
        "selecting the original reference manifest with its cloud allows a fresh rerun");
  dialog->close();
  check(digest(old) == original && read(config) == json && digest(ply) == initialGrid &&
        read(sentinel) == "project sentinel" && comparison.contract() == contract &&
        comparison.findChild<QLineEdit *>("qualityBaselinePath")->text() == baseline &&
        comparison.findChild<QLineEdit *>("qualityCandidatePath")->text() == candidate &&
        comparison.comparisonReport() == previous && read(baseline) == quality && QDir(out).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size() == 9,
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
