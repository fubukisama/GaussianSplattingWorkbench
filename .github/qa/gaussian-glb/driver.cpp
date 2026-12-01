// Frozen outside the candidate: call production file APIs, not a test writer.
#include "ModelExport.h"
#include "PlyPointCloudLoader.h"
#if __has_include("GaussianGlb.h")
#include "GaussianGlb.h"
#endif
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDebug>
#include <QDir>
#include <QFile>
using namespace gsw;
static QByteArray hash(const QString &path) {
  QFile f(path); QCryptographicHash h(QCryptographicHash::Sha256);
  return f.open(QIODevice::ReadOnly) && h.addData(&f) ? h.result() : QByteArray{};
}
int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  const QDir d(qEnvironmentVariable("GSW_GLB_EVIDENCE"));
  for (const QString &kind : {QStringLiteral("3dgs"), QStringLiteral("2dgs")}) {
    ModelExportOptions o; o.format=ModelExportFormat::Glb;
    o.sourcePath=d.filePath(kind+".ply"); o.destinationPath=d.filePath(kind+".glb");
    o.coordinates.unitDeclared=true; o.coordinates.unit=SceneLengthUnit::Metres;
    o.pivot={0.125,-0.25,0.5}; o.deletedVertices=QBitArray(12); o.deletedVertices.setBit(11);
    const auto before=hash(o.sourcePath);
    const auto f=exportModelFile(o);
    if(before.isEmpty() || !f.success || hash(o.sourcePath)!=before){qCritical()<<kind<<f.error;return 1;}
    if(qEnvironmentVariable("BASELINE")=="1") continue;
#if __has_include("GaussianGlb.h")
    const QString reopened=d.filePath(kind+"-reopened.ply"); const auto offered=hash(o.destinationPath);
    const auto r=importGaussianGlbToPly(o.destinationPath,reopened,{});
    if(!r.success || offered.isEmpty() || offered!=hash(o.destinationPath)){qCritical()<<kind<<r.error;return 2;}
    const auto model=PlyPointCloudLoader::load(reopened);
    if(!model.isValid() || model.vertices.size()!=11 || !model.hasGaussianAttributes ||
       model.hasSurfelAttributes!=(kind=="2dgs") || model.sphericalHarmonics.degree!=3) return 3;
#else
    return 4;
#endif
  }
  return 0;
}
