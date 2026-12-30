// Exercise the actual QProcess boundary with a test-owned Python script.
#include "ImportEnvironmentProbe.h"
#include "TrainingEnvironmentProbe.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <iostream>

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  const auto args = app.arguments();
  if (args.size() != 2) return 2;
  QTemporaryDir temp(QDir::tempPath() + QStringLiteral("/GSW 预检 テスト-XXXXXX"));
  const QString worker = temp.filePath(QStringLiteral("native/worker"));
  if (!temp.isValid() || !QDir().mkpath(worker)) return 2;
  for (const auto &name : {"import_preflight.py", "training_preflight.py"}) {
    QFile file(QDir(worker).filePath(QString::fromLatin1(name)));
    const QByteArray script = R"(import os, sys, time
if os.getenv('READ_STDIN'):
    sys.stdin.read()
if os.getenv('SLEEP'):
    time.sleep(5)
print('fixture banner')
print(os.environ['REPORT'])
sys.exit(int(os.getenv('EXIT', '0')))
)";
    if (!file.open(QIODevice::WriteOnly) || file.write(script) != script.size()) return 2;
  }
  QProcessEnvironment env;
  env.insert("PYTHONNOUSERSITE", "1");
  env.insert("PYTHONUTF8", "1");
  env.insert("PATH", QFileInfo(args[1]).absolutePath());
  int failures = 0;
  const auto check = [&](const char *name, bool ok) {
    std::cout << (ok ? "PASS " : "FAIL ") << name << '\n';
    if (!ok) ++failures;
  };
  const auto media = [&](const QJsonObject &report, bool video = true, int timeout = 5000) {
    env.insert("REPORT", QString::fromUtf8(QJsonDocument(report).toJson(QJsonDocument::Compact)));
    return gsw::ImportEnvironmentProbe::run(args[1], temp.path(), video, env, timeout);
  };
  const auto train = [&](const QJsonObject &report, int timeout = 5000) {
    env.insert("REPORT", QString::fromUtf8(QJsonDocument(report).toJson(QJsonDocument::Compact)));
    return gsw::TrainingEnvironmentProbe::run(args[1], temp.path(), temp.path(), "2dgs", false, env, timeout);
  };
  const QJsonObject video{{"version", 1}, {"ready", true}, {"python", args[1]},
                          {"videoRequired", true}, {"videoBackend", "opencv-current-python"}};
  const QJsonObject training{{"version", 1}, {"ready", true}, {"python", args[1]},
                             {"backend", "2dgs"}, {"imageCount", 3}, {"torch", "fixture"},
                             {"cuda", "fixture"}, {"cudaDevice", "fixture"}};
  check("import v1", media(video).ready);
  check("training v1", train(training).ready);
  check("wrong media request", !media(video, false).ready);
  auto bad = video;
  bad["videoRequired"] = false;
  bad["videoBackend"] = QJsonValue::Null;
  check("photo only", media(bad, false).ready);
  bad = video;
  bad.remove("ready");
  check("missing ready", media(bad).errorMessage.contains("ready"));
  bad = video;
  bad["videoBackend"] = "unknown";
  check("unknown video backend", !media(bad).ready);
  bad = training;
  bad["backend"] = "3dgs";
  check("wrong training backend", !train(bad).ready);
  for (const auto &key : {"torch", "cuda", "cudaDevice"}) {
    bad = training;
    bad.remove(QString::fromLatin1(key));
    check(key, !train(bad).ready);
  }
  bad = training;
  bad["policyBlocked"] = true;
  check("contradictory policy", !train(bad).ready);
  for (auto report : {training, video}) {
    const bool isTraining = report.contains("backend");
    report["version"] = 2;
    const auto error = isTraining ? train(report).errorMessage : media(report).errorMessage;
    check(isTraining ? "training version mismatch" : "import version mismatch",
          !error.isEmpty() && error.contains("version"));
  }
  env.insert("EXIT", "1");
  check("nonzero exit overrides ready", !media(video).ready && !train(training).ready);
  bad = training;
  bad["ready"] = false;
  bad["policyBlocked"] = true;
  bad["error"] = "fixture policy detail";
  const auto blocked = train(bad);
  check("policy details retained", blocked.policyBlocked && blocked.errorMessage == "fixture policy detail");
  bad["policyBlocked"] = false;
  for (const auto &key : {"runtime_probe_invalid", "runtime_probe_timeout", "colmap_probe_timeout"}) {
    bad["errorCode"] = QString::fromLatin1(key);
    bad["error"] = QString::fromLatin1(key);
    const QString message = train(bad).errorMessage;
    check(key, message.contains(key) && message != QString::fromLatin1(key));
  }
  bad = video;
  bad["ready"] = false;
  bad["errorCode"] = "video_backend_unavailable";
  bad["error"] = "ffmpeg_version_invalid";
  const QString message = media(bad).errorMessage;
  check("video fallback diagnostic", message.contains("ffmpeg_version_invalid") && message.contains("OpenCV"));
  env.remove("EXIT");
  env.insert("READ_STDIN", "1");
  check("import stdin closed", media(video, true, 1000).ready);
  check("training stdin closed", train(training, 1000).ready);
  env.remove("READ_STDIN");
  env.insert("SLEEP", "1");
  const auto slow = train(training, 1000);
  check("bounded timeout", !slow.ready && !slow.errorMessage.isEmpty() && !slow.policyBlocked);
  return failures ? 1 : 0;
}
