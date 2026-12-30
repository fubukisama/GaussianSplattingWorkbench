// QCoreApplication probe used only with the synthetic directories from the Python driver.
#include "SourceCropPartition.h"
#include "TextPointImport.h"
#include "WorkspaceDocument.h"
#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <cstdio>

using namespace gsw;

int main(int argc,char **argv){
  QCoreApplication app(argc,argv);
  if(argc!=3)return 2;
  const QDir dir(app.arguments().at(2));
  const auto mode=app.arguments().at(1);
  const auto manifest=dir.filePath("attributes.gsw");
  const auto root=WorkspaceDocument::projectDataRootForFile(manifest);
  WorkspaceDocument doc;
  QString error;
  auto fail=[&](const char *step){std::fprintf(stderr,"%s %s\n",step,qPrintable(error));return 3;};
  if(mode=="read"){
    if(!doc.load(manifest,&error))return fail("reopen");
  }else if(mode=="write"||mode=="manual"||mode=="masked"||mode=="both"||mode=="color"){
    if(QFile::exists(manifest)||!dir.mkdir(root)||!doc.create(root,&error))return fail("create");
    const auto preview=textpoints::inspect(dir.filePath("source.csv"));
    const auto selection=[&](const textpoints::Preview &p){
      auto m=p.suggested;
      if(mode=="manual"||mode=="masked"||mode=="both")m.col[6]=6;
      if(mode=="masked"||mode=="both")m.intensityValidityColumn=7;
      if(mode=="both")m.colorValidityColumn=8;
      if(mode=="color")m.colorValidityColumn=6;
      return m;
    };
    auto conflict=selection(preview);
    if(mode=="both")conflict.colorValidityColumn=conflict.intensityValidityColumn;
    else if(mode=="color")conflict.colorValidityColumn=conflict.col[3];
    else if(mode=="masked")conflict.intensityValidityColumn=conflict.col[6];
    else conflict.col[6]=conflict.col[0];
    const auto bad=textpoints::convert(preview,conflict,root);
    if(bad.stage||!bad.path.isEmpty()||bad.error.isEmpty()||bad.cancelled)return fail("duplicate column");
    const auto stopped=textpoints::convert(preview,selection(preview),root,[](int pc){return pc<100;});
    if(stopped.stage||!stopped.path.isEmpty()||!stopped.cancelled||!doc.sceneObjects().isEmpty()||
       !QDir(root).entryList(QDir::AllEntries|QDir::NoDotAndDotDot|QDir::Hidden).isEmpty())return fail("cancel");
    const auto retry=textpoints::inspect(dir.filePath("retry.csv"));
    const auto map=selection(retry);
    auto result=textpoints::convert(retry,map,root);
    if(!result.stage||!doc.adoptTextPointCloud(result.path,result.metadata,false,true,&error))return fail("adopt");
    if(doc.setPointIntensityView(doc.activeSceneId(),true)!=result.metadata["hasIntensity"].toBool())
      return fail("intensity action");
    if(!doc.saveManifest(manifest,&error))return fail("save");
    result.stage->setAutoRemove(false);
  }else return 2;
  const auto layers=doc.sceneObjects();
  if(layers.size()!=1)return fail("count");
  const auto &layer=layers.front();
  QJsonObject report{{"id",layer.id},{"path",layer.path},{"metadata",layer.textCloud},
                     {"view",layer.intensityView},{"available",layer.hasPointIntensity()}};
  if(mode=="read"){
    if(!dir.mkdir("out"))return fail("crop directory");
    QTemporaryDir spool(dir.filePath("spool-XXXXXX"));
    if(!spool.isValid())return fail("spool");
    crop::Request request;
    request.source=layer.path;
    request.region.low={0,0,0};
    request.region.high={1000,2000,3000};
    try{
      crop::Partition part(request,QDir(spool.path()),{});
      crop::cropPly(request,QDir(dir.filePath("out")),part,{});
      if(part.buckets().size()!=1||part.writtenCount()!=2)return fail("tile");
      const auto &b=part.buckets().cbegin().value();
      report["crop"]=QJsonObject{{"validColor",b.validColor},{"validIntensity",b.validIntensity},
          {"min",b.minIntensity},{"max",b.maxIntensity},{"hash",QString::fromLatin1(part.sourceDigest)}};
    }catch(const crop::Error &e){error=e.text;return fail("crop");}
  }
  std::puts(QJsonDocument(report).toJson(QJsonDocument::Compact).constData());
  return 0;
}
