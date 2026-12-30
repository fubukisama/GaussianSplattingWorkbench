// Synthetic, headless: use native crop worker, document, export and PLY reader.
#include "WorkspaceDocument.h"
#include "PlyPointCloudLoader.h"
#include "SourceCloudCrop.h"
#include "ModelExport.h"
#if __has_include("SourceCropPlacement.h")
#include "SourceCropPlacement.h"
#endif
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <cstdio>
#include <stdexcept>
#include <cmath>

using namespace gsw;
using P = SceneCoordinate3D;
namespace {
void need(bool ok, const QString &message) {
  if (!ok) throw std::runtime_error(message.toStdString());
}
QByteArray hash(const QString &file) {
  QFile f(file);
  need(f.open(QIODevice::ReadOnly), "read file");
  return QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256).toHex();
}
void put(const QString &path, const QByteArray &rows, int n, bool narrow=false) {
  QFile f(path);
  QByteArray data = "ply\nformat ascii 1.0\ncomment units cm\nelement vertex " + QByteArray::number(n) +
    "\nproperty double x\nproperty double y\nproperty double z\nproperty ushort survey_id\nend_header\n" + rows;
  if (narrow) data.replace("property double ", "property float ");
  need(f.open(QIODevice::WriteOnly|QIODevice::NewOnly) && f.write(data)==data.size(), "fixture");
}
SceneObject layer(const WorkspaceDocument &doc, const QString &id) {
  for (const auto &o: doc.sceneObjects()) if (o.id==id) return o;
  throw std::runtime_error("missing layer");
}
QJsonArray xyz(P p) { return {p.x,p.y,p.z}; }
double distance(P a, P b) { return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z); }
ModelExportOptions options(const SceneObject &o) {
  const auto data=PlyPointCloudLoader::load(o.path);
  need(data.isValid(),data.error);
  ModelExportOptions opt;
  opt.sourcePath=o.path;
  opt.applyTransform=true;
  opt.coordinates=data.coordinates;
  need(opt.coordinates.unit==SceneLengthUnit::Centimetres,"unit");
  opt.sceneUnit=opt.coordinates.unit;
  opt.sceneUnitDeclared=true;
  opt.pivot=opt.coordinates.globalFromLocal(data.center());
  opt.transform={o.translation,o.rotation,o.scale};
  return opt;
}
P first(const QString &path) {
  P point;
  QString error;
  PlyGeometryVisitor reader;
  reader.begin=[](const auto &){return true;};
  reader.vertex=[&](qint64 i,const auto &v){if(!i)point=v.position;return true;};
  need(PlyPointCloudLoader::visitSourceGeometry(path,reader,error),error);
  return point;
}
QJsonObject probe(bool rotate) {
  QTemporaryDir temp;
  QDir d(temp.path());
  need(temp.isValid() && d.mkdir("project") && d.mkdir("moved"),"work area");
  const auto a=d.filePath("survey A.ply"), b=d.filePath("survey B.ply");
  put(a,"1 2 0 101\n3 4 2 102\n9 8 4 103\n",3);
  put(b,"5 1 8 201\n7 8 9 202\n",2);
  const auto ah=hash(a),bh=hash(b);
  WorkspaceDocument doc;
  QString error;
  need(doc.createUntitled(d.filePath("project"),"Sample",&error),error);
  need(doc.addScenePath(a,&error),error);
  const auto id=doc.activeSceneId();
  need(doc.addScenePath(b,&error),error);
  const auto peer=doc.activeSceneId();
  need(peer!=id && doc.activateSceneObject(id),"select parent");
  if(rotate) need(doc.setSceneTransform({11,-7,3},QQuaternion::fromAxisAndAngle(0,0,1,90),&error),error);
  const auto parent=options(layer(doc,id));
  const P p{1,2,0}, expected=rotate?P{19,-6,3}:p;
  need(distance(exportPosition(p,parent),expected)<1e-6,"parent transform");
  QDir work(doc.rootPath());
  need(work.mkdir("cloud-crop-test"),"stage");
  const QDir dir(work.filePath("cloud-crop-test"));
  crop::Request request;
  request.source=a; request.prepareLayers=true;
  request.region.low={0.,0.,-1.}; request.region.high={4.,5.,3.};
  auto result=crop::runIsolated(request,{},dir,"en_US",{});
  need(result.ok,result.error);
  const auto rows=result.manifest["tiles"].toArray();
  need(rows.size()==1,"tile count");
  SceneObject tile;
  auto t=rows[0].toObject();
  tile.vertexCount=t["count"].toInteger();
  tile.path=dir.filePath("tiles/"+t["file"].toString());
  need(tile.vertexCount==2 && distance(first(tile.path),p)==0.,"tile source");
#if __has_include("SourceCropPlacement.h")
  if(rotate) {
    const auto before=doc.sceneCollectionJson();
    need(!doc.appendSourceCrop(id,{tile},true,&error) && doc.sceneCollectionJson()==before,"missing translations");
    error.clear();
  }
  const auto translations=crop::tileTranslations(layer(doc,id),parent.pivot,rows);
  need(translations.has_value(),"placement");
  need(doc.appendSourceCrop(id,{tile},true,&error,*translations),error);
#else
  need(doc.appendSourceCrop(id,{tile},true,&error),error);
#endif
  const auto child=doc.activeSceneId();
  const auto childPlacement=options(layer(doc,child));
  const auto now=exportPosition(p,childPlacement);
  const auto save=d.filePath("sample.gsw"),moved=d.filePath("moved/copy.gsw");
  need(doc.save(save,&error),error);
  need(QFile::copy(save,moved),"copy package");
  WorkspaceDocument reopened;
  need(reopened.load(moved,&error),error);
  need(reopened.activeSceneId()==child && reopened.sceneObjects().size()==3,"reopen");
  auto output=options(layer(reopened,child));
  output.destinationPath=d.filePath("placed.ply");
  auto written=exportModelFile(output);
  need(written.success,written.error);
  auto after=first(output.destinationPath);
  const auto &coords=output.coordinates;
  const auto model=output.transform.matrix(coords.localFromGlobal(output.pivot));
  const auto placed=coords.globalFromLocal(model.map(coords.localFromGlobal(p)));
  need(distance(placed,after)<1e-5,"CPU viewport matrix vs export");
  const auto report=d.filePath("coordinates.json");
  need(writeSceneCoordinateReport(report,output.sourcePath,coords,0.,"worldZero",&error),error);
  QFile rf(report);
  need(rf.open(QIODevice::ReadOnly),"coordinate report");
  const auto record=QJsonDocument::fromJson(rf.readAll()).object();
  need(record["globalCenter"].toArray()==xyz({2,3,1}) && record["globalSize"].toArray()==xyz({2,2,2})
       && record["physicalSizeMetres"].toArray()==xyz({.02,.02,.02}),"source coordinates and sizes");
  auto metres=output;
  metres.destinationPath=d.filePath("metres.ply");
  metres.sceneUnitScale=.01;
  metres.sceneUnit=SceneLengthUnit::Metres;
  const auto converted=exportModelFile(metres);
  need(converted.success,converted.error);
  const auto metric=first(metres.destinationPath);
  need(distance(metric,{after.x*.01,after.y*.01,after.z*.01})<1e-7,"convert once");
  need(hash(a)==ah && hash(b)==bh,"originals changed");
  need(distance(first(layer(reopened,child).path),p)==0.,"reopened source");
  need(distance(exportPosition(p,options(layer(reopened,id))),expected)<1e-6,"parent changed");
  need(distance(exportPosition({5,1,8},options(layer(reopened,peer))),{5,1,8})==0.,"peer changed");
  return {{"rotate",rotate},{"parentPivot",xyz(parent.pivot)},{"childPivot",xyz(childPlacement.pivot)},
          {"source",xyz(p)},{"expected",xyz(expected)},{"child",xyz(now)},{"reopenedBaked",xyz(after)},
          {"cpuLocalMatrixToGlobal",xyz(placed)},{"reopenedBakedMetres",xyz(metric)},
          {"reportSizeMetres",record["physicalSizeMetres"]},{"sha256A",QString::fromLatin1(ah)},
          {"sha256B",QString::fromLatin1(bh)},{"maxErrorCm",std::max(distance(now,expected),distance(after,expected))}};
}
QJsonObject grid(bool narrow) {
  QTemporaryDir temp;
  QDir d(temp.path());
  need(temp.isValid() && d.mkdir("project"),"grid area");
  const auto a=d.filePath("shifted.ply");
  put(a,"650001.125 4500002.375 0 101\n650003.125 4500004.375 2 102\n"
        "650003.125 4500004.375 2 103\n650009.125 4500008.125 4 104\n650012.125 4500010.5 -1 105\n",5,narrow);
  const auto original=hash(a);
  WorkspaceDocument doc;
  QString error;
  need(doc.createUntitled(d.filePath("project"),"Grid",&error) && doc.addScenePath(a,&error),error);
  const auto id=doc.activeSceneId();
  need(doc.setSceneTransform({11,-7,3},QQuaternion::fromAxisAndAngle(0,0,1,90),{2,.5F,1},&error),error);
  const auto parent=options(layer(doc,id));
  need(parent.coordinates.automaticDisplayShift,"shift");
  const auto before=doc.sceneCollectionJson();
  QDir work(doc.rootPath());
  need(work.mkdir("cloud-crop-grid") && work.mkdir("cloud-crop-cancel"),"grid stage");
  const QDir dir(work.filePath("cloud-crop-grid")),stop(work.filePath("cloud-crop-cancel"));
  crop::Request request;
  request.source=a; request.prepareLayers=true;
  request.region.low={650000.,4500000.,-1.}; request.region.high={650014.,4500011.,5.};
  request.region.grid={2,1,1};
  QBitArray mask(5,false);
  mask.setBit(4);
  const auto cancelled=crop::runIsolated(request,mask,stop,"en_US",[](int){return true;});
  need(!cancelled.ok && cancelled.cancelled && !stop.exists("tiles") && doc.sceneCollectionJson()==before,"cancel before start");
  const auto result=crop::runIsolated(request,mask,dir,"en_US",{});
  need(result.ok,result.error);
  const auto rows=result.manifest["tiles"].toArray();
  need(rows.size()==2 && result.manifest["keptPoints"].toInteger()==4,"two nonempty tiles after deletion");
  QFile publicFile(dir.filePath("tiles/crop.json"));
  need(publicFile.open(QIODevice::ReadOnly) && !publicFile.readAll().contains("placementBounds"),"private only");
  QList<SceneObject> tiles;
  for(const auto &record:rows){
    const auto t=record.toObject();
    SceneObject tile;
    tile.path=dir.filePath("tiles/"+t["file"].toString());
    tile.vertexCount=t["count"].toInteger();
    tiles.append(tile);
  }
#if __has_include("SourceCropPlacement.h")
  auto bad=rows;
  auto last=bad.last().toObject();
  last.remove("placementBounds");
  bad[1]=last;
  need(!crop::tileTranslations(layer(doc,id),parent.pivot,bad),"reject missing tile bounds");
  const auto translations=crop::tileTranslations(layer(doc,id),parent.pivot,rows);
  need(translations && translations->size()==2,"grid translations");
  need(!doc.appendSourceCrop(id,tiles,false,&error,{translations->first()}) &&
       doc.sceneCollectionJson()==before,"reject incomplete translation list");
  error.clear();
  need(doc.appendSourceCrop(id,tiles,false,&error,*translations),error);
#else
  need(doc.appendSourceCrop(id,tiles,false,&error),error);
#endif
  const auto saved=d.filePath("grid.gsw");
  need(doc.save(saved,&error),error);
  WorkspaceDocument reopened;
  need(reopened.load(saved,&error),error);
  need(reopened.activeSceneId()==id && reopened.sceneObjects().size()==3,"parent remains active");
  QJsonArray ids;
  double maxError=0;
  for(const auto &tile:reopened.sceneObjects()) if(tile.id!=id){
    const auto child=options(tile);
    const auto &c=child.coordinates;
    const auto model=child.transform.matrix(c.localFromGlobal(child.pivot));
    PlyGeometryVisitor reader;
    reader.includeSourceScalars=true;
    reader.begin=[](const auto &){return true;};
    reader.vertex=[&](qint64,const auto &v){
      if(!v.sourceScalars || v.sourceScalars->size()!=4) return false;
      ids.append(v.sourceScalars->last());
      const P p=v.position;
      const auto expected=exportPosition(p,parent);
      const auto display=c.globalFromLocal(model.map(c.localFromGlobal(p)));
      maxError=std::max({maxError,distance(expected,exportPosition(p,child)),distance(expected,display)});
      return true;
    };
    need(PlyPointCloudLoader::visitSourceGeometry(tile.path,reader,error),error);
  }
  need(hash(a)==original && ids==QJsonArray{101,102,103,104},"source, deletion or ID order");
  return {{"gridType",narrow?"float":"double"},{"keptIDs",ids},{"maxErrorCm",maxError},
          {"sha256",QString::fromLatin1(original)}};
}
}
int main(int argc,char **argv){
  QCoreApplication app(argc,argv);
  if(argc==3 && app.arguments()[1]=="--internal-cloud-crop")
    return crop::workerMain(app.arguments()[2]);
  try {
    const auto original=probe(false),rotated=probe(true);
    const auto wide=grid(false),narrow=grid(true);
    std::puts(QJsonDocument(QJsonArray{original,rotated,wide,narrow}).toJson(QJsonDocument::Compact).constData());
    return original["maxErrorCm"].toDouble()<1e-5 && rotated["maxErrorCm"].toDouble()<1e-5 &&
           wide["maxErrorCm"].toDouble()<1e-5 && narrow["maxErrorCm"].toDouble()<1e-5 ? 0:1;
  } catch(const std::exception &e){std::fprintf(stderr,"fixture: %s\n",e.what());return 2;}
}
