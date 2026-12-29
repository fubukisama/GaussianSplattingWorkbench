// Standalone Qt offscreen check. Use only the synthetic mixed / good fixtures
// documented with this test, a trusted source root and its Python interpreter.
#include "AppLanguage.h"
#include "InitializationDialog.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QProcess>
#include <QPushButton>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QThread>
#include <cstdio>

#define CHECK(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "check failed at line %d: %s\n", __LINE__, #condition); return 1; \
  } } while (false)

static QJsonObject readObject(const QString &path) {
  QFile f(path);
  return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject{};
}

int main(int argc, char **argv) {
  QApplication app(argc, argv);
  const auto args = app.arguments();
  CHECK(app.platformName() == "offscreen" && args.size() == 7);
  CHECK(args.at(6) == "3dgs" || args.at(6) == "2dgs");
  const bool mixed = args.at(4) == "mixed";
  const bool legacy = args.at(5) == "legacy";
  CHECK((mixed || args.at(4) == "good") && (legacy || args.at(5) == "details"));
  const auto manifest = readObject(QDir(args.at(3)).filePath("camera_dataset.json"));
  const auto catalog = readObject(QDir(args.at(1)).filePath("native/i18n/catalog.json"));
  QTemporaryDir workspace;
  CHECK(workspace.isValid() && !manifest.isEmpty() && !catalog.isEmpty());
  CHECK(gsw::AppLanguage::apply("zh_CN", false));
  gsw::InitializationDialog dialog(args.at(2), args.at(1), workspace.path(), args.at(3),
      manifest["data_identity"].toString(), manifest["initialization"].toObject(),
      QProcessEnvironment::systemEnvironment());
  auto *inspect = dialog.findChild<QPushButton *>("initializationInspect");
  auto *create = dialog.findChild<QPushButton *>("initializationCreateVersion");
  auto *table = dialog.findChild<QTableWidget *>("initializationCoverageTable");
  auto *status = dialog.findChild<QLabel *>("initializationSummary");
  auto *worker = dialog.findChild<QProcess *>();
  CHECK(inspect && create && table && status && worker);
  int starts = 0, finishes = 0;
  QObject::connect(worker, &QProcess::started, [&] { ++starts; });
  QObject::connect(&dialog, &gsw::InitializationDialog::inspectionFinished, [&] { ++finishes; });
  auto selected = dialog.requestDocument();
  selected.insert("backend", args.at(6));
  CHECK(dialog.setRequestDocument(selected));
  dialog.show();
  app.processEvents();
  const auto request = dialog.requestDocument();
  CHECK(!create->isEnabled());
  inspect->click();
  CHECK(dialog.isRunning());
  const auto wait = [&] {
    QElapsedTimer timer;
    timer.start();
    while (dialog.isRunning() && timer.elapsed() < 20000) {
      app.processEvents();
      QThread::msleep(5);
    }
  };
  wait();
  CHECK(!dialog.isRunning() && starts == 1 && finishes == 1);
  const auto report = dialog.report();
  CHECK(report["backend"] == args.at(6));
  CHECK(report["status"].toString() == (mixed ? "invalid" : "ready"));
  CHECK(table->rowCount() == (mixed ? 5 : 2));
  if (mixed) dialog.createVersion();
  const QStringList reasons{"图像内有点中心", "通过近裁剪的点均在画外",
                            "通过近裁剪的点均在画外", "无点通过近裁剪", "均在相机平面上或后方"};
  const auto views = manifest["views"].toArray();
  const auto rows = report["coverage"].toObject()["per_view"].toArray();
  for (const auto &language : {"zh_CN", "en_US", "ja_JP"}) {
    CHECK(gsw::AppLanguage::apply(language, false));
    app.processEvents();
    const auto tr = [&](const QString &key) { return catalog[key].toObject()[language].toString(); };
    CHECK(create->isEnabled() == !mixed && report == dialog.report() && request == dialog.requestDocument());
    CHECK(starts == 1 && finishes == 1 && !dialog.isRunning());
    if (!legacy) {
      CHECK(table->horizontalHeader()->visualIndex(6) == 0 && table->horizontalHeader()->visualIndex(7) == 1);
      CHECK(table->horizontalHeaderItem(6)->text() == tr("训练图像（相对路径）"));
      CHECK(table->horizontalHeaderItem(7)->text() == tr("点中心投影"));
      CHECK(status->text().contains(tr("仅检查点中心投影，未验证训练是否就绪。")));
      CHECK(status->text().contains(tr("后端近裁剪要求相机 Z 大于 %1（训练坐标单位），并留出 float32 舍入余量。").arg("0.2")));
    }
    int names = 0, explanations = 0;
    for (int i = 0; i < table->rowCount(); ++i) {
      const auto row = rows.at(i).toObject();
      const auto view = views.at(i).toObject();
      CHECK(view["split"] == "train" && row["view_id"] == view["view_id"]);
      CHECK(table->item(i, 0)->text() == view["view_id"].toString());
      int col = 1;
      for (auto k : {"initial_points", "positive_depth", "forward_past_backend_near", "inside_image"}) {
        CHECK(table->item(i, col)->text() == QString::number(row[k].toInteger()));
        ++col;
      }
      for (int c = 0; c < table->columnCount(); ++c) {
        if (table->isColumnHidden(c) || !table->item(i, c)) continue;
        const QString cell = table->item(i, c)->text();
        names += cell == view["image_path"].toString();
        explanations += !cell.isEmpty() && cell == tr(reasons.at(mixed ? i : 0));
      }
    }
    std::printf("%s %s starts=%d rows=%d names=%d reasons=%d create=%d\n",
        language, mixed ? "invalid" : "ready", starts, table->rowCount(), names, explanations, create->isEnabled());
    CHECK(names == (legacy ? 0 : table->rowCount()) && explanations == names);
  }
  const auto file = workspace.filePath("report.json");
  CHECK(dialog.saveReport(file) && !dialog.saveReport(file) && readObject(file) == report);
  auto other = request;
  other.insert("resolution", 2);
  CHECK(dialog.setRequestDocument(other) && dialog.report().isEmpty());
  CHECK(!create->isEnabled() && table->rowCount() == 0 && !dialog.saveReport(workspace.filePath("stale.json")));
  other["initialization"] = QJsonObject{{"kind","random"}, {"frame","source"}, {"count",4},
                                          {"seed",0}, {"priors",QJsonArray{}}};
  CHECK(dialog.setRequestDocument(other));
  inspect->click();
  wait();
  CHECK(!dialog.isRunning() && dialog.report()["status"] == "needs_input");
  CHECK(table->rowCount() == 0 && !create->isEnabled());
  CHECK(dialog.setRequestDocument(request));
  inspect->click();
  CHECK(dialog.isRunning());
  dialog.cancelOperation();
  wait();
  CHECK(!dialog.isRunning() && dialog.report().isEmpty() && !create->isEnabled() && table->rowCount() == 0);
  inspect->click();
  wait();
  CHECK(!dialog.isRunning() && dialog.report() == report && create->isEnabled() == !mixed);
  CHECK(starts == 4 && finishes == 4);
  std::printf("%s needs_input, cancel and retry OK\n", qPrintable(args.at(6)));
  return 0;
}
