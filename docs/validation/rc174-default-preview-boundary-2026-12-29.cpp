// Linux CPU fixture for the default resident point preview. No user paths.
#include "PlyPointCloudLoader.h"
#include "ModelExport.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QStorageInfo>
#include <QTemporaryDir>
#include <QtEndian>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>

namespace {
using namespace gsw;
constexpr int cap = PlyPointCloudLoader::DefaultMaximumPreviewPoints;
static_assert(cap == 1'500'000 && cap + 3 < PlyPointCloudLoader::DefaultMaximumEditablePoints);
static_assert(sizeof(PointCloudVertex) == 60 && sizeof(PointPosition) == 12);

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d row %d: %s\n", \
                                              __LINE__, row, #x); return 1; } } while (false)

QString hash(const QString &path) {
  QFile f(path);
  QCryptographicHash h(QCryptographicHash::Sha256);
  if (!f.open(QIODevice::ReadOnly) || !h.addData(&f) || f.error() != QFileDevice::NoError)
    return {};
  return QString::fromLatin1(h.result().toHex());
}

QVector3D xyz(int i) {
  return {float(i)/1024, float(i%211-105)/16, float(i%113-56)/8};
}

int run(const QString &mode) {
  int row = -1;
  const bool late = mode == "late", sparse = late || mode == "fallback";
  CHECK(sparse || mode == "below" || mode == "at" || mode == "above");
  CHECK(!qEnvironmentVariableIsSet("GSW_FORCE_POINT_PAGING"));
  const int n = sparse ? cap+3 : cap+(mode=="above")-(mode=="below");
  // For N=K+3 the three groups of 500,000 slots skip exactly these rows.
  // For N=K+1 only the last source row is unscheduled.
  const auto offGrid = [](int i) { return i==500000 || i==1000001 || i==1500002; };
  const auto finite = [&](int i) { return !sparse || offGrid(i) || (late && i==1500001); };
  const auto intensity = [](int i) { return i==500000 ? 0 : (i*17)%256; };

  QTemporaryDir dir;
  CHECK(dir.isValid() && QStorageInfo(dir.path()).bytesAvailable() >= 128LL*1024*1024);
  const QString path = dir.filePath("source.ply");
  QFile f(path);
  CHECK(f.open(QIODevice::NewOnly | QIODevice::WriteOnly));
  const QByteArray header = "ply\nformat binary_little_endian 1.0\ncomment unit m\nelement vertex " +
      QByteArray::number(n) + "\nproperty float x\nproperty float y\nproperty float z\n"
      "property uchar red\nproperty uchar green\nproperty uchar blue\n"
      "property uchar gsw_point_intensity_code\nend_header\n";
  CHECK(f.write(header)==header.size());
  QByteArray block(16*4096, Qt::Uninitialized);
  for (int start=0; start<n; start+=4096) {
    const int count=std::min(4096,n-start);
    for (int j=0; j<count; ++j) {
      const int i=start+j;
      const auto pos=xyz(i);
      auto *p=reinterpret_cast<uchar *>(block.data())+16*j;
      qToLittleEndian<quint32>(finite(i) ? std::bit_cast<quint32>(pos.x()) : 0x7fc00000u,p);
      qToLittleEndian(std::bit_cast<quint32>(pos.y()),p+4);
      qToLittleEndian(std::bit_cast<quint32>(pos.z()),p+8);
      p[12]=uchar(i); p[13]=uchar(i>>8); p[14]=uchar(i>>16); p[15]=uchar(intensity(i));
    }
    CHECK(f.write(block.constData(),16*count)==16*count);
  }
  CHECK(f.flush());
  f.close();
  const auto original=hash(path);
  CHECK(!original.isEmpty() && f.size()==header.size()+16LL*n);
  QElapsedTimer timer;
  timer.start();
  const auto data=PlyPointCloudLoader::load(path); // all defaults, no test cap
  const auto loadMs=timer.elapsed();
  if (!data.isValid()) std::fprintf(stderr,"%s\n",qPrintable(data.error));
  CHECK(data.isValid() && !data.previewOnly && !data.hasMesh() && !data.hasGaussianAttributes);
  CHECK(data.sourceVertexCount==n && data.sourcePositions.size()==n);
  CHECK(data.coordinates.valid && data.coordinates.unitDeclared &&
        data.coordinates.unit==SceneLengthUnit::Metres && !data.coordinates.automaticDisplayShift);
  const int expected=late ? 1 : sparse ? 3 : std::min(n,cap);
  CHECK(data.previewPointCount()==expected && data.vertices.size()==expected);
  int hits=0, valid=0, scheduled=0;
  QVector3D low, high;
  QJsonArray kept;
  for (row=0; row<n; ++row) {
    const auto &p=data.sourcePositions.at(row);
    if (!finite(row)) {
      CHECK(std::isnan(p.x) && std::isnan(p.y) && std::isnan(p.z));
      continue;
    }
    const auto pos=xyz(row);
    CHECK(p.toVector3D()==pos);
    if (!valid) low=high=pos;
    for (int k=0;k<3;++k) {
      low[k]=std::min(low[k],pos[k]);
      high[k]=std::max(high[k],pos[k]);
    }
    ++valid;
    const bool planned=sparse ? !offGrid(row) : row<cap;
    if (planned) ++scheduled;
    if (!planned && mode!="fallback") continue;
    CHECK(hits<expected);
    const auto &v=data.vertices.at(hits++);
    CHECK(v.sourceIndex==quint32(row) && QVector3D(v.x,v.y,v.z)==p.toVector3D());
    CHECK(v.red==float((row&255)/255.) && v.green==float(((row>>8)&255)/255.) &&
          v.blue==float(((row>>16)&255)/255.) && v.rotationX==float(intensity(row)/255.));
    if (sparse) kept.append(row);
  }
  CHECK(hits==expected && valid==(late ? 4 : sparse ? 3 : n));
  CHECK(scheduled==(late ? 1 : sparse ? 0 : expected));
  CHECK(data.boundsMinimum==low && data.boundsMaximum==high);
  const auto &a=data.coordinates.globalMinimum, &b=data.coordinates.globalMaximum;
  CHECK(a.x==low.x() && a.y==low.y() && a.z==low.z());
  CHECK(b.x==high.x() && b.y==high.y() && b.z==high.z());
  CHECK(hash(path)==original);
  QJsonObject result{{"case",mode},{"rows",n},{"bytes",f.size()},{"finite",valid},
                     {"scheduledHits",scheduled},{"preview",hits},{"loadMs",loadMs},
                     {"first",int(data.vertices.first().sourceIndex)},
                     {"last",int(data.vertices.last().sourceIndex)},{"sha256",original}};
  if (sparse) result["previewIds"]=kept;
  if (late) {
    // Export the full original PLY, including off-grid rows absent from preview.
    ModelExportOptions o;
    o.sourcePath=path;
    o.destinationPath=dir.filePath("copy.ply");
    int stopped=-1;
    o.progress=[&](int percent) { stopped=percent; return percent>=25; };
    const auto cancelled=exportModelFile(o);
    CHECK(!cancelled.success && cancelled.cancelled && stopped>=25 && stopped<99);
    CHECK(!QFile::exists(o.destinationPath) && hash(path)==original);
    CHECK(QDir(dir.path()).entryList(QDir::Files|QDir::Hidden).size()==1);
    o.progress={};
    const auto retry=exportModelFile(o);
    CHECK(retry.success && !retry.cancelled && hash(path)==original);
    const auto copied=hash(o.destinationPath);
    CHECK(copied==original);
    result["exportCancelledAtPercent"]=stopped;
    result["exportRetrySha256"]=copied;
  }
  std::puts(QJsonDocument(result).toJson(QJsonDocument::Compact).constData());
  return 0;
}
} // namespace

int main(int argc,char **argv) {
  QCoreApplication app(argc,argv);
  return argc==2 ? run(QString::fromLatin1(argv[1])) : 2;
}
