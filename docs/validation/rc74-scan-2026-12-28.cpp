// Synthetic QCoreApplication probe. No event loop, window or renderer.
#include "PtxImport.h"
#include "TextPointImport.h"
#include "WorkspaceDocument.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <cstdio>

using namespace gsw;

int main(int argc,char **argv) {
  QCoreApplication app(argc,argv);
  if(argc!=4)return 2;
  const auto mode=app.arguments().at(1);
  const QDir inputs(app.arguments().at(2));
  const auto run=app.arguments().at(3);
  if(run!="old"&&run!="new")return 2;
  const QDir dir(inputs.filePath(run));
  const auto file=dir.filePath("legacy.gsw");
  const auto root=WorkspaceDocument::projectDataRootForFile(file);
  QString error;
  const auto fail=[&](const char *phase){
    std::fprintf(stderr,"%s: %s\n",phase,qPrintable(error));return 3;
  };
  WorkspaceDocument doc;
  if(mode=="write"){
    if(QFile::exists(file)||!dir.mkdir(root)||!doc.create(root,&error))return fail("create");
    const auto preview=textpoints::inspect(inputs.filePath("cloud.csv"));
    const auto cloud=textpoints::convert(preview,preview.suggested,root);
    if(!cloud.stage||!doc.adoptTextPointCloud(cloud.path,cloud.metadata,false,true,&error))
      return fail("text");
    const auto stations=ptx::readCyclone(inputs.filePath("station.ptx"),root);
    if(!stations.stage||!doc.adoptPtxStations(stations.layers,true,true,&error))
      return fail("station");
    if(!doc.saveManifest(file,&error))return fail("save");
    cloud.stage->setAutoRemove(false);
    stations.stage->setAutoRemove(false);
  }else if(mode=="read"){
    if(!doc.load(file,&error))return fail("reopen");
  }else return 2;
  const auto layers=doc.sceneObjects();
  if(layers.size()!=2)return fail("count");
  QJsonArray items;
  for(const auto &obj:layers){
    if(!obj.hasPointIntensity()||!QFile::exists(obj.path))return fail("layer");
    items.append(QJsonObject{{"id",obj.id},{"path",obj.path},{"text",obj.textCloud},
                             {"intensityView",obj.intensityView},{"points",obj.vertexCount}});
  }
  std::puts(QJsonDocument(items).toJson(QJsonDocument::Compact).constData());
  return 0;
}
