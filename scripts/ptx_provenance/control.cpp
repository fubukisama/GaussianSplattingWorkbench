// SPDX-License-Identifier: GPL-2.0-or-later
// QA reference only. Use the native CLI or the desktop's in-memory mask route.
#include "ScenePointEdits.h"
#include "SourceCloudCrop.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QFileInfo>
#include <QTemporaryDir>
#include <cstdio>

int main(int argc, char **argv) {
  QCoreApplication app(argc,argv);
  const auto a = app.arguments();
  if (a.value(1) == "--internal-cloud-crop" && argc == 3) return gsw::crop::workerMain(a[2]);
  if (a.value(1) == "--crop-point-cloud") return gsw::crop::commandLine(a);
  // Isolated six-row synthetic fixtures only.
  if (a.value(1) != "edited" || argc != 5 || (a[4] != "0" && a[4] != "1")) return 2;
  QFileInfo ply(a[2]);
  QDir parent(a[3]);
  if (!ply.isFile() || !QDir().mkdir(parent.absolutePath())) return 2;
  QBitArray mask(6);
  mask.setBit(a[4].toInt(),true);
  gsw::ScenePointEditSnapshot shot{"fixture",ply.absoluteFilePath(),mask,ply.size(),
                                   ply.lastModified().toMSecsSinceEpoch()};
  QString key, error;
  if (!gsw::pointEdits::write(parent.absolutePath(),shot,&key,&error)) return 2;
  gsw::crop::Request r;
  r.source = ply.absoluteFilePath();
  r.editSourceSha256 = gsw::pointEdits::boundSourceSha256(parent.absolutePath(),key,6);
  r.region.low = {2,0,1};
  r.region.high = {6,0,1};
  r.region.grid = {2,1,1};
  QTemporaryDir stage(parent.filePath("cloud-crop-XXXXXX"));
  if (!stage.isValid() || r.editSourceSha256.isEmpty()) return 2;
  if (!gsw::crop::runIsolated(r,mask,QDir(stage.path()),"en_US",{}).ok ||
      !gsw::crop::publishDirectory(QDir(stage.path()),parent.filePath("control"))) return 2;
  std::puts(key.toLatin1().constData());
  return 0;
}
