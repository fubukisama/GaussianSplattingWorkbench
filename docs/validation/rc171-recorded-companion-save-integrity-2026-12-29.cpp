// SPDX-License-Identifier: MIT
// Use only with the companion synthetic fixture generator. No edits to linked sources.
#include "CameraTrajectory.h"
#include "WorkspaceDocument.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <cstdio>
#include <stdexcept>

using namespace gsw;

static void require(bool ok, const char *stage) {
  if (!ok) throw std::runtime_error(stage);
}
static QByteArray read(const QString &path) {
  QFile file(path);
  require(file.open(QIODevice::ReadOnly), "open");
  const auto data = file.readAll();
  require(!data.isEmpty() && file.error() == QFileDevice::NoError, "read");
  return data;
}
static QString beside(const QString &ply, const QString &suffix) {
  const QFileInfo f(ply);
  return f.dir().filePath(f.completeBaseName() + suffix);
}
static void checkView(const QString &ply, const QString &id) {
  const auto t = CameraTrajectory::loadForScene(ply);
  require(t.metadataVerified() && t.error().isEmpty() && t.cameras().size() == 1 &&
          t.coordinateFrame() == "training" && t.cameras().first().viewId == id, "camera binding");
}

struct Companion {
  QString path;
  QByteArray original, alternate;
  QDateTime stamp;

  bool write(const QByteArray &bytes) const {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.flush() ||
        !f.setFileTime(stamp, QFileDevice::FileModificationTime)) return false;
    f.close();
    return QFileInfo(path).lastModified() == stamp && QFileInfo(path).size() == bytes.size();
  }
};

static void exercise(const QStringList &inputs, const QString &name, bool saveAs, QJsonObject &obs) {
  QTemporaryDir tmp;
  const QDir dir(tmp.path());
  require(tmp.isValid() && dir.mkdir("work") && dir.mkdir("cache"), "scratch");
  qputenv("GSW_UNTITLED_ROOT", dir.filePath("cache").toUtf8());
  const QString original = inputs.at(0);
  const QString other = inputs.at(name == "stale-model" ? 2 : 1);
  const auto first = dir.filePath("first.gsw");
  const auto target = saveAs ? dir.filePath("second.gsw") : first;
  const QString scale = ".camera-scale.json", camera = ".cameras.json";
  WorkspaceDocument d;
  QString error;
  require(d.createUntitled(dir.filePath("work"), "test", &error) &&
          d.addScenePath(original, &error) && d.save(first, &error), "initial save");
  const auto id = d.activeSceneId();
  const auto verify = [&](const QString &archive) {
    WorkspaceDocument copy;
    QString reason;
    require(copy.load(archive, &reason) && copy.activeSceneId() == id &&
            copy.sceneObjects().size() == 1, "reopen");
    const auto path = copy.scenePath();
    require(read(path) == read(original) && read(beside(path, scale)) == read(beside(original, scale)) &&
            read(beside(path, camera)) == read(beside(original, camera)), "restored bytes");
    checkView(path, "view-B");
  };
  verify(first);
  const auto saved = read(first), checkpoint = read(d.workingManifestPath());
  const auto manifest = d.workingManifestPath(), model = d.scenePath();
  const auto collection = d.sceneCollectionJson();
  const auto file = [&](const QString &suffix) {
    const auto path = beside(model, suffix);
    const QFileInfo info(path);
    require(info.isFile() && !info.isSymLink() &&
            info.canonicalFilePath().startsWith(QFileInfo(tmp.path()).canonicalFilePath() + "/") &&
            read(path) == read(beside(original, suffix)), "private copy");
    return Companion{path, read(path), read(beside(other, suffix)), info.lastModified()};
  };
  const auto s = file(scale), c = file(camera);
  const bool missing = name.startsWith("missing-");
  const bool during = name.startsWith("during-");
  const bool both = name.endsWith("-both") || name == "stale-model";
  const bool normal = name == "unchanged", cancel = name == "cancel";
  QList<Companion> chosen;
  if (both || name.endsWith("-scale")) chosen.append(s);
  if (both || name.endsWith("-camera")) chosen.append(c);
  require(chosen.isEmpty() == (normal || cancel), "case selection");
  const auto replace = [&] {
    for (const auto &item : chosen) {
      if (missing) {
        if (!QFile::rename(item.path, item.path + ".held")) return false;
      } else if (item.original == item.alternate ||
                 (name != "stale-model" && item.original.size() != item.alternate.size()) ||
                 !item.write(item.alternate)) return false;
    }
    return true;
  };
  bool attempted = false, replaced = false;
  if (!during && !chosen.isEmpty()) require(replace(), "preflight fixture");
  d.setPackageProgress([&](qint64, qint64 total) {
    if ((during || cancel) && total > 0 && !attempted) {
      attempted = true;
      if (cancel) return false;
      replaced = replace();
    }
    return true;
  });
  error.clear();
  const bool ok = d.save(saveAs ? target : QString(), &error);
  d.setPackageProgress({});
  obs["saved"] = ok;
  obs["error"] = !error.isEmpty();
  obs["positiveTotalCallback"] = attempted;
  obs["targetExists"] = QFileInfo::exists(target);
  obs["priorBytesIntact"] = read(first) == saved;
  if (!ok) obs["priorCheckpointIntact"] = read(manifest) == checkpoint;
  if (during || cancel) require(attempted && (cancel || replaced), "progress fixture");
  for (const auto &item : chosen) {
    if (missing) require(!QFileInfo::exists(item.path), "still absent");
    else require(read(item.path) == item.alternate && QFileInfo(item.path).lastModified() == item.stamp,
                 "replacement bytes and timestamp");
  }
  if (!normal) {
    require(!ok && !error.isEmpty() && read(first) == saved && read(manifest) == checkpoint &&
            d.workingManifestPath() == manifest && d.sceneCollectionJson() == collection &&
            (!saveAs || !QFileInfo::exists(target)), "publication or state");
    verify(first);
    obs["reopenedPrior"] = true;
    for (const auto &item : chosen) {
      if (missing) require(QFile::rename(item.path + ".held", item.path), "restore absent");
      else require(item.write(item.original), "restore exact bytes");
    }
    error.clear();
    require(d.save(saveAs ? target : QString(), &error), "retry same target");
    obs["retry"] = true;
  } else {
    require(ok && QFileInfo::exists(target), "normal save");
  }
  if (saveAs) require(read(first) == saved, "previous package");
  verify(target);
  obs["reopenedFinal"] = true;
}

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  const auto inputs = app.arguments().mid(1);
  if (inputs.size() != 3) return 2;
  try {
    checkView(inputs[0], "view-B");
    checkView(inputs[1], "view-C");
    checkView(inputs[2], "view-D");
  } catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 2;
  }
  int failures = 0;
  for (const auto name : {"unchanged", "pre-camera", "pre-scale", "missing-camera", "missing-scale",
                         "missing-both", "stale-model", "during-camera", "during-scale", "during-both", "cancel"}) {
    for (bool saveAs : {false, true}) {
      QJsonObject obs{{"name", QString::fromLatin1(name)}, {"saveAs", saveAs}};
      try { exercise(inputs, QString::fromLatin1(name), saveAs, obs); }
      catch (const std::exception &e) {
        obs["failure"] = QString::fromLatin1(e.what());
        ++failures;
      }
      std::puts(QJsonDocument(obs).toJson(QJsonDocument::Compact).constData());
    }
  }
  return failures ? 1 : 0;
}
