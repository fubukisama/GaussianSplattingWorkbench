// Linux CPU probe. The driver supplies generated input and a fresh temporary output directory.
#include "PlyPointCloudLoader.h"
#include "ModelExport.h"
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cstdio>
#include <ctime>

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  const auto args = app.arguments();
  if (argc != 7) return 4;
  const auto mode = args[1], mask = args[2];
  const int count = args[3].toInt();
  if (count < 1 || count > 300000) return 4;
  gsw::ModelExportOptions options;
  options.sourcePath = args[4];
  const QDir folder(args[5]);
  if (!folder.exists() || !folder.isEmpty()) return 4;
  options.destinationPath = folder.filePath("filtered.ply");
  if (args[6] == "guard") {
    QFile file(options.destinationPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly) || file.write("previous-good") != 13) return 4;
  }
  QBitArray deleted(count);
  for (int i = 0; i < count; ++i) {
    const bool selected = i % 251 == 0 || i == 4095 || i == 4096 || i == count - 1;
    deleted.setBit(i, mask == "all" || (mask == "dense" && i % 8 == 3) ||
                      (mask == "sparse" && !selected));
  }
  options.deletedVertices = deleted;
  QJsonArray progress;
  options.progress = [&](int p) {
    progress.append(p);
    return (mode == "cancel" && p >= 40) || (mode == "late" && p == 99);
  };
  gsw::ModelExportResult r;
  QElapsedTimer timer;
  const auto cpu = std::clock();
  timer.start();
  if (mode == "filter")
    r.success = gsw::PlyPointCloudLoader::writeFiltered(options.sourcePath, options.destinationPath, deleted, &r.error);
  else
    r = gsw::exportModelFile(options);
  const auto ns = timer.nsecsElapsed();
  const double cpuMs = double(std::clock() - cpu) * 1000 / CLOCKS_PER_SEC;
  // Per-image high-water mark, independent of the Python parent's memory before exec.
  QFile status("/proc/self/status");
  if (!status.open(QIODevice::ReadOnly)) return 4;
  int peak = 0;
  for (const auto &line : status.readAll().split('\n'))
    if (line.startsWith("VmHWM:")) peak = line.simplified().split(' ').at(1).toInt();
  if (!peak) return 4;
  const QJsonObject output{{"ok", r.success}, {"cancelled", r.cancelled}, {"error", r.error},
                           {"wallMs", ns / 1e6}, {"cpuMs", cpuMs}, {"peakKiB", peak},
                           {"progress", progress}, {"kept", deleted.count(false)}};
  std::puts(QJsonDocument(output).toJson(QJsonDocument::Compact).constData());
  return r.success ? 0 : r.cancelled ? 3 : 2;
}
