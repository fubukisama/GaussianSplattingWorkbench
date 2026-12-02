// Compiled only by the read-only checker, against either the old or candidate product.
// The old collection API can write real PLYs; that is the specific negative control.
#include "ModelCollectionExport.h"
#include "GaussianGlb.h"
#include "PlyPointCloudLoader.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
using namespace gsw;
static QByteArray digest(const QString &path) {
  QFile f(path);QCryptographicHash h(QCryptographicHash::Sha256);
  return f.open(QIODevice::ReadOnly)&&h.addData(&f)?h.result():QByteArray{};
}
template<class Request> static bool chooseGlb(Request &r) {
  if constexpr(requires { r.format=ModelExportFormat::Glb; }) {r.format=ModelExportFormat::Glb;return true;}
  return false;
}
int main(int argc,char **argv) {
  QCoreApplication app(argc,argv);
  const QDir d(qEnvironmentVariable("GSW_GLB_EVIDENCE"));
  const bool baseline=qEnvironmentVariable("BASELINE")=="1";
  ModelCollectionRequest r;r.scope="selected";r.directory=d.filePath("set");r.referenceId="other-reference";
  r.reference.valid=true;r.reference.unitDeclared=true;r.reference.unit=SceneLengthUnit::Centimetres;
  // The declared effective calibration, not the display normalization or nominal cm, wins.
  r.reference.metersPerCoordinate=.025;r.reference.displayScale=.5;r.reference.displayShift={10.,-7.,15.};
  const bool offered=chooseGlb(r);QList<QByteArray> original;
  for(bool disc:{false,true}) {
    ModelCollectionLayer a;a.id=disc?"2dgs":"3dgs";a.ready=true;a.visible=!disc;
    auto &o=a.model;o.sourcePath=d.filePath(a.id+"/model.ply");o.recordedRepresentation="gaussian";
    o.coordinates.valid=true;o.coordinates.unitDeclared=true;
    o.coordinates.unit=disc?SceneLengthUnit::Millimetres:SceneLengthUnit::Centimetres;
    o.coordinates.displayScale=disc?.02:1.5;o.coordinates.displayShift=disc?SceneCoordinate3D{30.,-70.,100.}:SceneCoordinate3D{-15.,6.,9.};
    o.pivot=disc?SceneCoordinate3D{-350.,180.,-20.}:SceneCoordinate3D{75.,-20.,8.};
    o.transform.translation=disc?QVector3D(730,-260,120):QVector3D(-115,35,5);
    o.transform.scale=disc?QVector3D(.65F,.65F,.65F):QVector3D(.72F,.72F,.72F);
    o.transform.rotation=disc?QQuaternion::fromAxisAndAngle(0,1,0,-40):QQuaternion::fromAxisAndAngle(0,0,1,90);
    o.deletedVertices=QBitArray(12);o.deletedVertices.setBit(11);
    original<<digest(o.sourcePath);if(original.last().isEmpty())return 1;r.layers<<a;
  }
  const auto x=exportModelCollection(r);if(!x.success){qCritical()<<x.error;return 2;}
  QFile manifest(QDir(r.directory).filePath("scene.json"));
  if(!manifest.open(QIODevice::ReadOnly))return 3;
  const auto rows=QJsonDocument::fromJson(manifest.readAll()).object()["objects"].toArray();
  if(rows.size()!=2||offered==baseline)return 4;
  for(int i=0;i<2;++i){
    const auto &layer=r.layers[i];const auto row=rows[i].toObject();
    if(row["id"]!=layer.id||digest(layer.model.sourcePath)!=original[i])return 5;
    const auto path=QDir(r.directory).filePath(row["file"].toString());
    if(baseline){if(!path.endsWith(".ply")||digest(path).isEmpty())return 6;continue;}
    const auto back=d.filePath(layer.id+"-reopened.ply");const auto before=digest(path);
    const auto decoded=importGaussianGlbToPly(path,back);
    if(!decoded.success||before.isEmpty()||digest(path)!=before){qCritical()<<decoded.error;return 7;}
    const auto data=PlyPointCloudLoader::load(back);
    if(!data.isValid()||data.sourceVertexCount!=11||!data.hasGaussianAttributes||data.hasSurfelAttributes!=(i==1)||data.sphericalHarmonics.degree!=3)return 8;
  }
  return 0;
}
