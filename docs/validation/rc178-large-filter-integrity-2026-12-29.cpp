// Linux CPU data-layer probe for the adjacent runner's private synthetic files.
#include "PlyPointCloudLoader.h"
#include "ModelExport.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <cstdio>
#include <ctime>

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  const auto args = app.arguments();
  const QDir d = QDir::current();
  if (argc != 3 || !d.dirName().startsWith("rc178-")) return 4;
  const auto mode = args[1], policy = args[2];
  if (mode != "filter" && mode != "export" && mode != "cancel") return 4;
  const bool large = policy == "finite";
  constexpr int n = 10'000'001;
  static_assert(gsw::PlyPointCloudLoader::DefaultMaximumEditablePoints == n - 1);
  QBitArray mask(large ? n : 4097, true);
  if (large) {
    for (int i = 0; i < n; ++i)
      if (i % 251 == 0 || i % 1'000'000 <= 1 || i % 1'000'000 == 999'999) mask.clearBit(i);
    if (mask.count(false) != 39871) return 4;
  } else if (policy == "keep-last") {
    mask.clearBit(4096);
  } else if (policy == "drop-last") {
    mask.clearBit(0);
    mask.clearBit(4095);
  } else if (policy != "drop-all") {
    return 4;
  }

  gsw::ModelExportOptions o;
  o.sourcePath = d.filePath(large ? "fixture.ply" : "prefix.ply");
  o.destinationPath = d.filePath("output.ply");
  for (const auto &path : {o.sourcePath, o.destinationPath}) {
    const QFileInfo file(path);
    if (!file.isFile() || file.isSymLink()) return 4;
  }
  o.deletedVertices = mask;
  QJsonArray ticks;
  o.progress = [&](int p) {
    ticks.append(p);
    return mode == "cancel" && ticks.size() == 245;
  };
  gsw::ModelExportResult result;
  QElapsedTimer timer;
  const auto start = std::clock();
  timer.start();
  if (mode == "filter")
    result.success = gsw::PlyPointCloudLoader::writeFiltered(o.sourcePath, o.destinationPath, mask, &result.error);
  else
    result = gsw::exportModelFile(o);
  const double wallMs = timer.nsecsElapsed() / 1e6;
  const double cpuMs = double(std::clock() - start) * 1000 / CLOCKS_PER_SEC;
  QFile status("/proc/self/status");
  if (!status.open(QIODevice::ReadOnly)) return 4;
  int peak = 0;
  for (const auto &line : status.readAll().split('\n'))
    if (line.startsWith("VmHWM:")) peak = line.simplified().split(' ').at(1).toInt();
  if (!peak) return 4;
  const auto bits = QByteArrayView(mask.bits(), (mask.size() + 7) / 8);
  const auto hash = QCryptographicHash::hash(bits, QCryptographicHash::Sha256).toHex();
  const QJsonObject out{{"ok",result.success}, {"cancelled",result.cancelled}, {"error",result.error},
                        {"keptBits",mask.count(false)}, {"maskSha256",QString::fromLatin1(hash)},
                        {"ticks",ticks}, {"wallMs",wallMs}, {"cpuMs",cpuMs}, {"peakKiB",peak}};
  std::puts(QJsonDocument(out).toJson(QJsonDocument::Compact).constData());
  return result.success ? 0 : result.cancelled ? 3 : 2;
}
