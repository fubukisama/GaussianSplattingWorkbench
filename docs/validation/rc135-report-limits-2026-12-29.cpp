// Isolated, offscreen acceptance of the existing dialog and its real worker.
// Invoke with the paired Python driver only. No external project/scene needed.
#include "AppLanguage.h"
#include "InitializationDialog.h"
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QProcess>
#include <QPushButton>
#include <QTemporaryDir>
#include <QThread>
#include <cstdio>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "failed L%d: %s\n", __LINE__, #x); return 1; } } while (false)

static QByteArray readFile(const QString &path) {
  QFile f(path);
  return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray{};
}

int main(int argc, char **argv) {
  QApplication app(argc, argv);
  const auto args = app.arguments();
  CHECK(args.size() == 7 && app.platformName() == "offscreen");
  const auto manifest = QJsonDocument::fromJson(readFile(QDir(args[3]).filePath("camera_dataset.json"))).object();
  QTemporaryDir work;
  CHECK(!manifest.isEmpty() && work.isValid() && gsw::AppLanguage::apply("zh_CN", false));
  gsw::InitializationDialog dialog(args[2], args[1], work.path(), args[3],
      manifest["data_identity"].toString(), manifest["initialization"].toObject(),
      QProcessEnvironment::systemEnvironment());
  CHECK(dialog.loadRequest(args[4]));
  if (args[5] == "normalize") {
    CHECK(dialog.saveRequest(args[6]));
    return 0;
  }
  CHECK(dialog.requestDocument() == QJsonDocument::fromJson(readFile(args[4])).object());
  auto *inspect = dialog.findChild<QPushButton *>("initializationInspect");
  auto *create = dialog.findChild<QPushButton *>("initializationCreateVersion");
  auto *process = dialog.findChild<QProcess *>();
  CHECK(inspect && create && process && !create->isEnabled());
  inspect->click();
  CHECK(dialog.isRunning());
  QElapsedTimer timer;
  timer.start();
  while (dialog.isRunning() && timer.elapsed() < 40000) {
    app.processEvents();
    QThread::msleep(5);
  }
  CHECK(!dialog.isRunning() && process->exitStatus() == QProcess::NormalExit);
  const auto report = dialog.report();
  const bool rejected = args[5] == "reject";
  CHECK(process->exitCode() == (rejected ? 2 : 0));
  CHECK(create->isEnabled() == !rejected);
  auto *save = dialog.findChild<QPushButton *>("initializationSaveReport");
  CHECK(save && save->isEnabled() == !rejected);
  if (rejected) {
    CHECK(report.isEmpty());
  } else {
    CHECK(report["status"] == "ready");
    CHECK(report == QJsonDocument::fromJson(readFile(args[6])).object());
  }

  const QString occupied = work.filePath("existing.json"), fresh = work.filePath("new.json");
  QFile prior(occupied);
  CHECK(prior.open(QIODevice::WriteOnly | QIODevice::NewOnly) && prior.write("prior") == 5);
  prior.close();
  CHECK(!dialog.saveReport(occupied) && readFile(occupied) == "prior");
  const bool saved = dialog.saveReport(fresh);
  const QJsonDocument doc(report);
  const auto indented = doc.toJson(QJsonDocument::Indented).size();
  const auto compact = doc.toJson(QJsonDocument::Compact).size();
  qint64 written = 0;
  if (saved) {
    const auto bytes = readFile(fresh);
    written = bytes.size();
    CHECK(!rejected && written > 0 && written <= 16 * 1024 * 1024);
    CHECK(QJsonDocument::fromJson(bytes).object() == report);
    CHECK(!dialog.saveReport(fresh) && readFile(fresh) == bytes);
  } else {
    CHECK(!QFile::exists(fresh));
  }
  const QJsonObject record{{"worker_exit",process->exitCode()},{"save",saved},
      {"create_enabled",create->isEnabled()},{"save_enabled",save->isEnabled()},{"saved_bytes",written},
      {"indented_bytes",rejected ? 0 : indented},{"compact_bytes",rejected ? 0 : compact},
      {"details",report.contains("training_view_diagnostics")},{"prior_unchanged",true}};
  std::puts(QJsonDocument(record).toJson(QJsonDocument::Compact).constData());
  // A completed, bounded, compactly representable report should be saveable.
  return saved == !rejected ? 0 : 4;
}
