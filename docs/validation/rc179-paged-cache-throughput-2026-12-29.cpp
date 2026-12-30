// Probe for the generated binary PLYs in the paired Linux runner only.
#include "PlyPointCloudLoader.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <cstdio>
#include <ctime>
using namespace gsw;

#define CHECK(test) do { if (!(test)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #test); return 4; } } while (false)

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  const auto a = app.arguments();
  CHECK(argc == 3 && QDir::current().dirName().startsWith("rc179-"));
  const auto kind = a[1], mode = a[2];
  const bool spill = kind == "spill", sparse = kind == "sparse";
  const int n = spill ? 24581 : 131101;
  const auto path = QDir::current().filePath("scan.ply");
  const auto root = PointCloudCache::cacheDirectoryForSource(path);
  using Loader = PlyPointCloudLoader;
  LoaderResourcePolicy policy;
  QBitArray mask;
  if (mode == "mask") {
    mask.resize(n);
    for (int i = 0; i < n; i += 23) mask.setBit(i);
    policy.savedPointDeletion = mask;
  }
  // For these fixtures each digest has ceil(bytes / MiB) polls and one EOF
  // poll. Both loader passes fit in one chunk each. No instrumentation in
  // the timed cold or warm path.
  const int boundsAt = (n * 18 + 1048575) / 1048576 + 1;
  const int flushAt = boundsAt + 2, nodesAt = flushAt + 512;
  QVector<qint64> poll;
  QElapsedTimer timer;
  int buckets = -1;
  qint64 inspectNs = 0;
  if (mode == "profile" || mode == "cancel") {
    policy.pointCacheRefresh.emplace();
    policy.pointCacheRefresh->cancelled = [&]() {
      const auto at = poll.size();
      poll.append(timer.nsecsElapsed());
      if (mode == "profile" && at == nodesAt) {
        QDir directory(root);
        const auto sub = directory.entryList({"*-build-*"}, QDir::Dirs | QDir::NoDotAndDotDot);
        if (sub.size() == 1)
          buckets = QDir(directory.filePath(sub[0])).entryList({"leaf-*.bin"}, QDir::Files).size();
        inspectNs = timer.nsecsElapsed() - poll.back();
      }
      return mode == "cancel" && at == nodesAt + 73 + 1; // First leaf copy of dense.ply.
    };
  }
  auto load = [&]() {
    return Loader::load(path, Loader::DefaultMaximumPreviewPoints, 1,
                        Loader::DefaultMaximumResidentMeshVertices, Loader::DefaultMaximumResidentMeshFaces,
                        Loader::DefaultMaximumResidentMeshBytes, policy);
  };
  const auto cpu = std::clock();
  timer.start();
  const auto cloud = load();
  const auto elapsed = timer.nsecsElapsed();
  const double cpuMs = double(std::clock() - cpu) * 1000 / CLOCKS_PER_SEC;
  if (mode == "cancel" || mode == "short") {
    CHECK(!cloud.isValid() && !cloud.error.isEmpty());
    if (mode == "cancel") CHECK(cloud.error == "point_cache_refresh_cancelled");
    std::puts(QJsonDocument(QJsonObject{{"error",cloud.error},{"polls",poll.size()}}).toJson(QJsonDocument::Compact).constData());
    return 0;
  }
  CHECK(cloud.isValid() && cloud.previewOnly && cloud.pointCache.isValid() && cloud.sourceVertexCount == n);
  CHECK(cloud.appliedPagedDeletion == mask && cloud.coordinates.unit == SceneLengthUnit::Metres);
  CHECK(cloud.coordinates.unitDeclared && !cloud.coordinates.automaticDisplayShift);
  QFile status("/proc/self/status");
  CHECK(status.open(QIODevice::ReadOnly));
  int peak = 0;
  for (const auto &line : status.readAll().split('\n'))
    if (line.startsWith("VmHWM:")) peak = line.simplified().split(' ').at(1).toInt();
  CHECK(peak > 0);
  const auto &cache = cloud.pointCache;
  policy.pointCacheRefresh.reset();
  timer.restart();
  const auto hit = load();
  const auto hitNs = timer.nsecsElapsed();
  CHECK(hit.isValid() && hit.pointCache.isValid() && cache.indexPath == hit.pointCache.indexPath &&
        cache.dataPath == hit.pointCache.dataPath && hit.appliedPagedDeletion == mask);
  const auto active = [&](int i) {
    return (!sparse || i % 31 == 0 || i == n-1) && (mask.isEmpty() || !mask.testBit(i));
  };
  QBitArray seen(n);
  int leaves = 0, nodes = 0, above = 0, exact = 0;
  QCryptographicHash hash(QCryptographicHash::Sha256);
  for (const auto &node : hit.pointCache.nodes) {
    if (!node.pointCount) continue;
    ++nodes;
    auto page = PointCloudCache::readNode(hit.pointCache, node.id);
    CHECK(page.isValid() && page.vertices.size() == node.pointCount);
    hash.addData(QByteArrayView(reinterpret_cast<const char*>(page.vertices.constData()), node.pointCount*16));
    if (node.isLeaf()) {
      ++leaves;
      above += node.pointCount > 8192;
      exact += node.pointCount == 8192;
    }
    int previous = -1;
    for (const auto &v : std::as_const(page.vertices)) {
      const int i = int(v.red) | (int(v.green) << 8) | (int(v.blue) << 16);
      CHECK(i < n && active(i) && v.intensityCode == i % 256);
      const float x = spill ? (i < 8192 ? 0 : i < 24579 ? 8 : 4) : float(i)/1024;
      CHECK(v.x == x && v.y == (spill ? 0 : float(i%211-105)/16) && v.z == (spill ? 0 : float(i%113-56)/8));
      if (node.isLeaf()) {
        CHECK(i > previous && !seen.testBit(i));
        previous = i;
        seen.setBit(i);
      }
    }
  }
  for (int i = 0; i < n; ++i) CHECK(seen.testBit(i) == active(i));
  CHECK(seen.count(true) == cache.fullPointCount);
  if (spill) CHECK(exact == 1 && above == 1 && leaves == 3);
  QJsonObject out{{"wallMs",elapsed/1e6},{"cpuMs",cpuMs},{"hitMs",hitNs/1e6},{"peakKiB",peak},
                  {"nodes",nodes},{"leaves",leaves},{"full",cache.fullPointCount},
                  {"payload",QString::fromLatin1(hash.result().toHex())}};
  if (mode == "profile") {
    const int verifyAt = nodesAt + nodes + leaves;
    CHECK(poll.size() == verifyAt + 2 + boundsAt && buckets >= 0);
    out.insert("profile",QJsonObject{{"boundsMs",(poll[flushAt-1]-poll[boundsAt])/1e6},
      {"appendMs",(poll[flushAt]-poll[flushAt-1])/1e6},{"flushMs",(poll[nodesAt]-poll[flushAt])/1e6},
      {"assemblyMs",(poll[verifyAt]-poll[nodesAt]-inspectNs)/1e6},
      {"inspectionMs",inspectNs/1e6},{"temporaryFiles",buckets},{"polls",poll.size()}});
  }
  std::puts(QJsonDocument(out).toJson(QJsonDocument::Compact).constData());
  return 0;
}
