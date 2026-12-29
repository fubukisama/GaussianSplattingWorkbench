// For the private fixture created by the adjacent Linux runner only.
#include "PlyPointCloudLoader.h"
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <algorithm>
#include <array>
#include <cstdio>

using namespace gsw;
using Loader = PlyPointCloudLoader;
constexpr int N = 10'000'001, finiteCount = 39'871;
static_assert(Loader::DefaultMaximumEditablePoints == N-1);
static_assert(Loader::DefaultMaximumPreviewPoints == 1'500'000);
static_assert(PointCloudCacheIndex::OctreeDepth == 3);
static_assert(sizeof(PointPreviewVertex) == 16);

bool present(int i) {
  return i%251==0 || i%1'000'000<=1 || i%1'000'000==999'999;
}

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "check %d: %s\n", __LINE__, #x); \
                                  return false; } } while (false)

bool checkPages(const PointCloudData &cloud, const QBitArray &mask, QJsonObject &out) {
  if (!cloud.isValid()) std::fprintf(stderr, "%s\n", qPrintable(cloud.error));
  CHECK(cloud.isValid() && cloud.previewOnly && cloud.pointCache.isValid());
  CHECK(cloud.vertices.isEmpty() && cloud.sourcePositions.isEmpty() && !cloud.hasMesh());
  CHECK(cloud.sourceVertexCount==N && cloud.appliedPagedDeletion==mask);
  const auto &index=cloud.pointCache;
  const int expected=finiteCount-mask.count(true);
  CHECK(cloud.previewPointCount()==expected && index.fullPointCount==expected);
  CHECK(cloud.coordinates.valid && cloud.coordinates.unitDeclared &&
        cloud.coordinates.unit==SceneLengthUnit::Metres && !cloud.coordinates.automaticDisplayShift);
  CHECK(cloud.boundsMinimum==QVector3D(0,-105.f/16,-56.f/8));
  CHECK(cloud.boundsMaximum==QVector3D(10'000'000.f/1024,105.f/16,56.f/8));
  const auto &lo=cloud.coordinates.globalMinimum, &hi=cloud.coordinates.globalMaximum;
  CHECK(lo.x==0 && lo.y==-105./16 && lo.z==-56./8);
  CHECK(hi.x==10'000'000./1024 && hi.y==105./16 && hi.z==56./8);

  std::array<QSet<int>,4> seen;
  std::array<int,4> pages{};
  qint64 total=0;
  for (const auto &node:index.nodes) {
    if (!node.pointCount) continue;
    CHECK(node.depth>=0 && node.depth<=3 && node.isLeaf()==(node.depth==3));
    CHECK(node.pointCount==(node.isLeaf() ? node.sourcePointCount :
                            std::min<qint64>(32'768,node.sourcePointCount)));
    const auto page=PointCloudCache::readNode(index,node.id);
    CHECK(page.isValid() && page.vertices.size()==node.pointCount);
    ++pages[node.depth];
    total+=node.pointCount;
    auto &level=seen[node.depth];
    for (const auto &v:page.vertices) {
      // The page itself has no row ID. Decode the fixture's 24-bit RGB tag.
      const int i=v.red+(int(v.green)<<8)+(int(v.blue)<<16);
      CHECK(i<N && present(i) && (mask.isEmpty() || !mask.testBit(i)));
      CHECK(!level.contains(i));
      level.insert(i);
      CHECK(v.x==float(i)/1024 && v.y==float(i%211-105)/16 && v.z==float(i%113-56)/8);
      CHECK(v.intensityCode==1+(i%255));
    }
  }
  CHECK(seen[0].size()==32'768 && seen[3].size()==expected);
  for (int i=0;i<N;++i)
    if (present(i)) CHECK(seen[3].contains(i)==(mask.isEmpty() || !mask.testBit(i)));
  CHECK(QFileInfo(index.dataPath).size()==total*16);
  QJsonArray counts, nodes;
  for (int k=0;k<4;++k) {
    counts.append(int(seen[k].size()));
    nodes.append(pages[k]);
  }
  out={{"declaredRows",cloud.sourceVertexCount},{"pageCounts",nodes},{"pointsByLevel",counts},
       {"fullPointCount",index.fullPointCount},{"previewPointCount",cloud.previewPointCount()},
       {"payloadBytes",total*16},{"indexBytes",QFileInfo(index.indexPath).size()}};
  return true;
}

bool run() {
  CHECK(!qEnvironmentVariableIsSet("GSW_FORCE_POINT_PAGING"));
  const QString src=QDir::current().absoluteFilePath("fixture.ply");
  const QString filtered=QDir::current().absoluteFilePath("finite.ply");
  CHECK(QFileInfo(src).isFile() && !QFileInfo(src).isSymLink() &&
        !QFileInfo::exists(filtered) && !QFileInfo::exists(PointCloudCache::cacheDirectoryForSource(src)));
  QJsonObject output, all, edited;
  QElapsedTimer clock;
  clock.start();
  const auto original=Loader::load(src);
  output["loadMs"]=clock.restart();
  CHECK(checkPages(original,{},all));
  output["original"]=all;
  const auto &first=original.pointCache;
  CHECK(first.sourceSize==QFileInfo(src).size());
  const auto reopened=Loader::load(src);
  CHECK(reopened.isValid() && reopened.previewOnly && reopened.sourceVertexCount==N &&
        reopened.pointCache.dataPath==first.dataPath && reopened.pointCache.indexPath==first.indexPath);
  QJsonObject again;
  CHECK(checkPages(reopened,{},again) && again==all);
  output["sameCacheReopen"]=true;

  QBitArray deleted(N);
  for (int i:{999'999,1'000'000,5'000'000,9'999'999}) deleted.setBit(i);
  LoaderResourcePolicy policy;
  policy.savedPointDeletion=deleted;
  clock.restart();
  const auto changed=Loader::load(src,Loader::DefaultMaximumPreviewPoints,
      Loader::DefaultMaximumEditablePoints,Loader::DefaultMaximumResidentMeshVertices,
      Loader::DefaultMaximumResidentMeshFaces,Loader::DefaultMaximumResidentMeshBytes,policy);
  output["maskedLoadMs"]=clock.restart();
  CHECK(checkPages(changed,deleted,edited));
  CHECK(changed.pointCache.indexPath!=first.indexPath && changed.pointCache.dataPath!=first.dataPath);
  CHECK(PointCloudCache::loadForSource(src).dataPath==first.dataPath);
  output["masked"]=edited;

  // A separate explicit source-row mask, independent of preview order and edits above.
  QString error;
  CHECK(!Loader::writeFiltered(src,filtered,QBitArray(finiteCount),&error));
  CHECK(!error.isEmpty() && !QFileInfo::exists(filtered));
  output["shortMaskRejected"]=true;
  QBitArray holes(N);
  for (int i=0;i<N;++i) if (!present(i)) holes.setBit(i);
  CHECK(holes.count(false)==finiteCount);
  clock.restart();
  CHECK(Loader::writeFiltered(src,filtered,holes,&error));
  output["filterMs"]=clock.elapsed();
  std::puts(QJsonDocument(output).toJson(QJsonDocument::Compact).constData());
  return true;
}

int main(int argc,char **argv) {
  QCoreApplication app(argc,argv);
  return argc==1 && run() ? 0 : 1;
}
