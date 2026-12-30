// Headless driver for the private, synthetic directory made by the companion Python test.
#include "CameraTrajectory.h"
#include "ModelExport.h"
#include "PlyPointCloudLoader.h"
#include "WorkspaceDocument.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <cstdio>
#include <stdexcept>

using namespace gsw;
namespace {
void require(bool ok, const QString &why) {
  if (!ok) throw std::runtime_error(why.toStdString());
}
QByteArray bytes(const QString &path) {
  QFile f(path);
  require(f.open(QIODevice::ReadOnly), "read " + QFileInfo(path).fileName());
  return f.readAll();
}
QString digest(const QString &path) {
  return QString::fromLatin1(QCryptographicHash::hash(bytes(path), QCryptographicHash::Sha256).toHex());
}
QString cameras(const QString &p) {
  const QFileInfo f(p);
  return f.dir().filePath(f.completeBaseName()+".cameras.json");
}
QJsonObject checkBundle(const QString &path, const QString &label, const QString &frame) {
  const auto trajectory = CameraTrajectory::loadForScene(path);
  require(trajectory.error().isEmpty() && trajectory.metadataVerified() &&
          trajectory.cameras().size()==1, label+" camera "+trajectory.error());
  const auto &view=trajectory.cameras().first();
  const auto model=PlyPointCloudLoader::load(path);
  require(model.isValid() && model.sourceVertexCount==1 && model.hasGaussianAttributes &&
          model.hasSurfelAttributes==(label=="B"), label+" PLY "+model.error);
  auto record=QJsonDocument::fromJson(bytes(cameraScaleMetadataPath(path))).object();
  const auto capability=cameraScaleRecoveryCapability(path);
  const auto id=record["input_data_identity"].toString();
  require(capability.preserve && capability.metric && capability.source &&
          capability.currentFrame==frame && capability.sourceUnit=="cm" &&
          trajectory.coordinateFrame()==frame && trajectory.coordinateUnit()==capability.currentUnit &&
          trajectory.inputDataIdentity()==id && view.viewId=="view-"+label && view.width==320 &&
          view.height==240 && record["ply_sha256"]==digest(path) &&
          record["camera_reference"].toObject()["sha256"]==digest(cameras(path)),
          label+" frame or identity "+capability.validationError);
  return {{"model",digest(path)},{"metadata",digest(cameraScaleMetadataPath(path))},
          {"camera",digest(cameras(path))},{"identity",id}};
}
void run(const QDir &root, const QString &python, const QString &repository) {
  QString error;
  auto p=[&](QString name){return root.filePath(name);};
  require(root.mkdir("work") && root.mkdir("cache") && root.mkdir("moved") && root.mkdir("export"),"fresh fixture");
  qputenv("GSW_UNTITLED_ROOT",p("cache").toUtf8());
  QJsonObject observation;
  // Run each independent defect case through the same native APIs, even on the old source.
  for (const auto &label : QDir(p("cases")).entryList(QDir::Dirs|QDir::NoDotAndDotDot,QDir::Name)) {
    const QDir test(p("cases/"+label));
    const auto src=test.filePath("sample.ply");
    const auto camera=CameraTrajectory::loadForScene(src);
    WorkspaceDocument doc;
    require(test.mkdir("work") && doc.createUntitled(test.filePath("work"),"test",&error) &&
            doc.addScenePath(src,&error),label+" adopt "+error);
    const auto save=test.filePath("test.gsw");
    const bool packed=doc.save(save,&error);
    require(packed==QFileInfo::exists(save),label+" partial package");
    ModelExportOptions o;
    o.sourcePath=src; o.destinationPath=test.filePath("baked.ply");
    o.recordedRepresentation="gaussian"; o.applyTransform=true; o.transform.translation={1,0,0};
    auto plain=exportModelFile(o);
    require(plain.success==QFileInfo::exists(o.destinationPath),label+" partial bake");
    o.cameraCoordinateRecovery="preserve"; o.recoveryRepositoryRoot=repository; o.recoveryPythonPath=python;
    o.destinationPath=test.filePath("recovered.ply");
    auto recorded=exportModelFile(o);
    require(!recorded.success && !recorded.error.isEmpty() && !QFileInfo::exists(o.destinationPath) &&
            !QFileInfo::exists(cameras(o.destinationPath)) &&
            !QFileInfo::exists(cameraScaleMetadataPath(o.destinationPath)),label+" invalid recovery");
    observation[label]=QJsonObject{{"cameras",camera.cameras().size()},{"verified",camera.metadataVerified()},
      {"cameraError",!camera.error().isEmpty()},{"packed",packed},{"plainBake",plain.success},
      {"recordedRefused",!recorded.success}};
    error.clear();
  }
  std::puts(QJsonDocument(observation).toJson(QJsonDocument::Compact).constData());
  std::fflush(stdout);
  const auto a=p("A/sample.ply"), b=p("B/sample.ply");
  const auto a0=checkBundle(a,"A","training"), b0=checkBundle(b,"B","training");
  require(a0["identity"]!=b0["identity"] && a0["model"]!=b0["model"],"fixture collision");
  WorkspaceDocument doc;
  require(doc.createUntitled(p("work"),"two",&error) && doc.addScenePath(a,&error),error);
  const auto idA=doc.activeSceneId();
  require(doc.setSceneTransform({1,-2,.5F},QQuaternion::fromAxisAndAngle(0,0,1,90),{2,2,2},&error),error);
  require(doc.addScenePath(b,&error),error);
  const auto idB=doc.activeSceneId();
  require(idA!=idB && doc.setSceneObjectVisibility({idA},false),"independent hidden layer");
  const auto check=[&](WorkspaceDocument &d, bool embedded) {
    const auto layers=d.sceneObjects();
    require(layers.size()==2 && layers[0].id==idA && layers[1].id==idB &&
            d.activeSceneId()==idB && !layers[0].visible && layers[1].visible &&
            layers[0].translation==QVector3D(1,-2,.5F) && layers[0].scale==QVector3D(2,2,2) &&
            rotationsEquivalent(layers[0].rotation,QQuaternion::fromAxisAndAngle(0,0,1,90)) &&
            layers[1].translation.isNull() && layers[1].rotation.isIdentity() &&
            layers[1].scale==QVector3D(1,1,1),"layer identity or edit");
    const auto x=layers[0].path,y=layers[1].path;
    require(x!=y && QFileInfo(x).fileName()=="sample.ply" && QFileInfo(y).fileName()=="sample.ply" &&
            (embedded ? (x.startsWith(d.rootPath()+"/") && y.startsWith(d.rootPath()+"/")) : (x==a && y==b)),
            "model paths");
    require(checkBundle(x,"A","training")==a0 && checkBundle(y,"B","training")==b0,"attachment mismatch");
  };
  const auto linked=p("linked.gsw.json"), saved=p("project.gsw"), copy=p("moved/copy.gsw");
  require(doc.save(linked,&error),error);
  WorkspaceDocument fromLinks;
  require(fromLinks.load(linked,&error),error);
  check(fromLinks,false);
  fromLinks.setPackageProgress([](qint64,qint64){return false;});
  require(!fromLinks.save(saved,&error) && !QFileInfo::exists(saved),"package cancel");
  fromLinks.setPackageProgress({});
  error.clear();
  require(fromLinks.save(saved,&error),error);
  check(fromLinks,true);
  require(QFile::copy(saved,copy),"copy package");
  WorkspaceDocument reopened;
  require(reopened.load(copy,&error),error);
  check(reopened,true);
  const auto hash=digest(copy);
  const auto items=reopened.sceneObjects();
  require(items[0].path!=fromLinks.sceneObjects()[0].path && items[1].path!=fromLinks.sceneObjects()[1].path,
          "independent unpack");
  // Move only the test working copy's own attachments. Never touch linked originals.
  const auto old=cameraScaleMetadataPath(items[0].path),held=p("held-original.json");
  require(QFile::rename(old,held) && QFile::copy(cameraScaleMetadataPath(items[1].path),old),"swap");
  require(!reopened.save({},&error) && digest(copy)==hash && !cameraScaleRecoveryCapability(items[0].path).preserve,
          "changed camera-scale must preserve last package");
  const auto cameraPath=cameras(items[0].path);
  require(QFile::rename(old,p("held-wrong.json")) && QFile::rename(cameraPath,p("held-camera.json")),
          "set the two synthetic attachments aside");
  error.clear();
  const auto checkpoint=digest(reopened.workingManifestPath());
  const bool lostSaved=reopened.save({},&error);
  const bool intact=digest(copy)==hash && digest(reopened.workingManifestPath())==checkpoint;
  std::puts(QJsonDocument(QJsonObject{{"orphanSave",lostSaved},{"lastSaveIntact",intact}})
                .toJson(QJsonDocument::Compact).constData());
  require(QFile::rename(held,old) && QFile::rename(p("held-camera.json"),cameraPath),"restore original");
  error.clear();
  require(reopened.save({},&error),error);
  check(reopened,true);
  for (int i=0;i<2;++i) {
    const auto &layer=items[i];
    const QString label=i?"B":"A";
    ModelExportOptions o;
    o.sourcePath=layer.path; o.destinationPath=p("export/"+label+".ply");
    o.recordedRepresentation="gaussian"; o.recoveryRepositoryRoot=repository; o.recoveryPythonPath=python;
    const auto model=PlyPointCloudLoader::load(layer.path);
    o.coordinates=model.coordinates;
    o.pivot=o.coordinates.globalFromLocal(model.center());
    o.applyTransform=true; o.transform={layer.translation,layer.rotation,layer.scale};
    require(!exportModelFile(o).success && !QFileInfo::exists(o.destinationPath),"plain record bake");
    o.cameraCoordinateRecovery="source";
    auto invalid=o;
    invalid.transform.scale={2,1,2};
    require(!exportModelFile(invalid).success && !QFileInfo::exists(o.destinationPath),"nonuniform");
    o.applyTransform=!i;
    o.progress=[](int){return true;};
    require(exportModelFile(o).cancelled && !QFileInfo::exists(o.destinationPath),"export cancel");
    o.progress={};
    // A pre-existing model-specific camera file alone is already a conflict.
    const auto targetCamera=cameras(o.destinationPath);
    require(QFile::copy(cameras(items[1-i].path),targetCamera),"stale camera fixture");
    const auto stale=digest(targetCamera);
    require(!exportModelFile(o).success && digest(targetCamera)==stale &&
            !QFileInfo::exists(o.destinationPath) && !QFileInfo::exists(cameraScaleMetadataPath(o.destinationPath)),
            "stale camera overwritten or partial export");
    require(QFile::rename(targetCamera,p("stale-"+label+".json")),"set stale copy aside");
    const auto result=exportModelFile(o);
    require(result.success,label+" export "+result.error);
    const auto before=checkBundle(o.destinationPath,label,"source");
    require(!exportModelFile(o).success && before==checkBundle(o.destinationPath,label,"source"),"overwrite");
    auto again=o;
    again.sourcePath=o.destinationPath; again.applyTransform=false;
    again.cameraCoordinateRecovery="preserve"; again.destinationPath=p("export/"+label+"-again.ply");
    auto ok=exportModelFile(again);
    require(ok.success && checkBundle(again.destinationPath,label,"source")["model"]==before["model"],
            "repeat "+ok.error);
  }
  check(reopened,true);
  check(fromLinks,true);
  check(doc,false);
  std::puts("roundtrip OK");
}
} // namespace
int main(int argc,char **argv) {
  QCoreApplication app(argc,argv);
  if(argc!=4)return 2;
  try {run(QDir(QString::fromLocal8Bit(argv[1])),QString::fromLocal8Bit(argv[2]),QString::fromLocal8Bit(argv[3]));}
  catch(const std::exception &e){std::fprintf(stderr,"%s\n",e.what());return 1;}
  return 0;
}
