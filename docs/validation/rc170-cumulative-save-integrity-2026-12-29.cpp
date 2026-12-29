// SPDX-License-Identifier: MIT
// Headless mixed-project check. Supply only the companion driver's synthetic model.
#include "CameraTrajectory.h"
#include "WorkspaceDocument.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>
#include <stdexcept>

using namespace gsw;

static void check(bool ok, const char *stage) {
  if (!ok) throw std::runtime_error(stage);
}
static QByteArray bytes(const QString &path) {
  QFile file(path);
  check(file.open(QIODevice::ReadOnly), "open");
  const auto data = file.readAll();
  check(!data.isEmpty() && file.error() == QFileDevice::NoError, "read");
  return data;
}

static void run(const QString &fixture) {
  QTemporaryDir temp;
  const QDir dir(temp.path());
  check(temp.isValid() && dir.mkdir("cache") && dir.mkdir("work"), "fresh root");
  qputenv("GSW_UNTITLED_ROOT", dir.filePath("cache").toUtf8());
  const auto cloud = dir.filePath("survey.ply");
  const QByteArray data = "ply\nformat ascii 1.0\nelement vertex 3\nproperty float x\n"
      "property float y\nproperty float z\nproperty ushort intensity\nend_header\n"
      "0 0 0 0\n1 0 0 4\n1 0 0 8\n";
  QFile out(cloud);
  check(out.open(QIODevice::WriteOnly | QIODevice::NewOnly) && out.write(data) == data.size() &&
        out.flush(), "create synthetic cloud");
  out.close();

  WorkspaceDocument doc;
  QString error;
  check(doc.createUntitled(dir.filePath("work"), "mixed", &error) &&
        doc.addScenePath(fixture, &error), "adopt recorded model");
  const auto modelId = doc.activeSceneId();
  check(doc.addScenePath(cloud, &error), "adopt survey");
  const auto cloudId = doc.activeSceneId();
  QBitArray mask(3);
  mask.setBit(1);
  const QFileInfo info(cloud);
  const ScenePointEditSnapshot edit{cloudId, cloud, mask, info.size(),
                                     info.lastModified().toMSecsSinceEpoch()};
  const auto saved = dir.filePath("first.gsw"), retry = dir.filePath("retry.gsw");
  check(doc.saveWithScenePointEdits({edit}, [&]{ return doc.save(saved, &error); }, &error),
        "save mixed project");
  const auto original = bytes(saved);
  const auto checkpoint = bytes(doc.workingManifestPath());
  const auto verify = [&](const QString &path) {
    WorkspaceDocument copy;
    QString problem;
    check(copy.load(path, &problem), "reopen");
    const auto layers = copy.sceneObjects();
    check(layers.size() == 2 && layers[0].id == modelId && layers[1].id == cloudId &&
          layers[0].pointEditKey.isEmpty() && layers[1].savedDeletion == mask &&
          bytes(layers[0].path) == bytes(fixture) && bytes(layers[1].path) == data,
          "layer identity and edit");
    const auto camera = CameraTrajectory::loadForScene(layers[0].path);
    check(camera.metadataVerified() && camera.cameras().size() == 1 &&
          camera.cameras().first().viewId == "view-A", "camera binding");
  };
  verify(saved);
  const auto layers = doc.sceneObjects();
  const auto model = layers.first().path;
  check(model.startsWith(doc.rootPath() + "/") && layers.last().path.startsWith(doc.rootPath() + "/")
        && model != fixture && layers.last().path != cloud, "working copies only");
  const QDir bundle(QFileInfo(model).absolutePath());
  const auto scale = bundle.filePath("sample.camera-scale.json");
  const auto cameras = bundle.filePath("sample.cameras.json");
  const auto heldScale = dir.filePath("held-scale"), heldCameras = dir.filePath("held-cameras");
  check(QFile::rename(scale, heldScale) && QFile::rename(cameras, heldCameras), "set aside");
  error.clear();
  check(!doc.save({}, &error) && !error.isEmpty() && bytes(saved) == original &&
        bytes(doc.workingManifestPath()) == checkpoint, "missing companions");
  verify(saved);
  check(QFile::rename(heldScale, scale) && QFile::rename(heldCameras, cameras), "restore");

  // Only the unpacked survey changes during ZIP creation. The recorded layer stays complete.
  const auto working = layers.last().path;
  const auto stamp = QFileInfo(working).lastModified();
  const auto write = [&](const QByteArray &value) {
    QFile file(working);
    return file.open(QIODevice::WriteOnly) && file.write(value) == value.size() && file.flush()
        && file.setFileTime(stamp, QFileDevice::FileModificationTime);
  };
  auto changed = data;
  changed[changed.size() - 2] = '9';
  bool attempted = false, replaced = false;
  doc.setPackageProgress([&](qint64, qint64 total) {
    if (total > 0 && !attempted) {
      attempted = true;
      replaced = write(changed);
    }
    return true;
  });
  error.clear();
  const bool success = doc.save({}, &error);
  doc.setPackageProgress({});
  check(attempted && replaced && bytes(working) == changed && QFileInfo(working).lastModified() == stamp,
        "change during packing");
  const bool samePackage = bytes(saved) == original;
  const bool sameCheckpoint = bytes(doc.workingManifestPath()) == checkpoint;
  std::printf("save=%d error=%d packageUnchanged=%d checkpointUnchanged=%d\n",
              int(success), int(!error.isEmpty()), int(samePackage), int(sameCheckpoint));
  check(!success && !error.isEmpty() && samePackage && sameCheckpoint, "changed survey");
  verify(saved);
  check(write(data) && doc.save(retry, &error), "retry as new");
  verify(retry);
  check(bytes(saved) == original && bytes(cloud) == data, "preserve originals");
}

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  if (argc != 2) return 2;
  try {
    run(QString::fromLocal8Bit(argv[1]));
    std::puts("mixed project OK");
    return 0;
  } catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
  }
}
