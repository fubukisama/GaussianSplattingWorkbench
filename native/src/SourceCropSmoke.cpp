#include "SourceCropSmoke.h"
#include "MainWindow.h"
#include "AppLanguage.h"
#include "PointCloudCache.h"
#include "PlyPointCloudLoader.h"
#include "ModelExport.h"
#include "TextPointImport.h"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDateTime>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLineEdit>
#include <QMessageBox>
#include <QMimeData>
#include <QProgressDialog>
#include <QPushButton>
#include <QSpinBox>
#include <QThread>
#include <QTemporaryDir>
#include <QTimer>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

namespace gsw {
namespace {
template<class F> bool waitFor(F ok,int ms=28000){
  QElapsedTimer t;t.start();while(!ok()&&t.elapsed()<ms){QApplication::processEvents(QEventLoop::AllEvents,25);QThread::msleep(8);}return ok();
}
bool write(const QString &path,const QByteArray &b){QFile f(path);return f.open(QIODevice::NewOnly|QIODevice::WriteOnly)&&f.write(b)==b.size()&&f.flush();}
bool dropCloud(QWidget &target,const QString &p){
  QMimeData m;m.setUrls({QUrl::fromLocalFile(p)});const auto c=target.rect().center();
  QDragEnterEvent enter(c,Qt::CopyAction,&m,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(&target,&enter);
  QDropEvent event(QPointF(c),Qt::CopyAction,&m,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(&target,&event);return enter.isAccepted()&&event.isAccepted();
}
struct ActionRead {bool dialog=false,applied=false,cancelled=false,translated=false;int progress=-1;QString error;};
ActionRead drive(QAction &action,NativeViewport &view,const std::array<QString,6> &box,int nx,const QString &dest,bool cancel,const QString &capture={}){
  ActionRead result;QTimer timer;
  QObject::connect(&timer,&QTimer::timeout,[&]{
    QWidget *active=QApplication::activeModalWidget();if(!active)return;
    if(auto *m=qobject_cast<QMessageBox*>(active)){result.error=m->text();m->reject();return;}
    if(auto *p=qobject_cast<QProgressDialog*>(active);p&&p->objectName()=="sourceCropProgress"){
      result.progress=std::max(result.progress,p->value());
      if(cancel&&!result.cancelled&&p->value()>0&&p->value()<100)if(auto *button=p->findChild<QPushButton*>()){result.cancelled=true;button->click();}
      return;
    }
    if(result.dialog||active->objectName()!="sourceCloudCropDialog")return;result.dialog=true;
    auto *dialog=qobject_cast<QDialog*>(active);auto *apply=dialog->findChild<QPushButton*>("applySourceCloudCrop");
    auto *destMode=dialog->findChild<QComboBox*>("cropDestinationMode");auto *where=dialog->findChild<QLineEdit*>("cropOutputDirectory");
    if(!apply||!destMode||!where){dialog->reject();return;}
    for(int k=0;k<3;++k){auto *lo=dialog->findChild<QLineEdit*>(QString("cropMin%1").arg(k)),*hi=dialog->findChild<QLineEdit*>(QString("cropMax%1").arg(k));
      auto *n=dialog->findChild<QSpinBox*>(QString("cropCells%1").arg(k));if(!lo||!hi||!n){dialog->reject();return;}
      lo->setText(box[k]);hi->setText(box[k+3]);n->setValue(k==0?nx:1);}
    destMode->setCurrentIndex(dest.isEmpty()?0:1);where->setText(dest);
    if(!capture.isEmpty()){
      auto verify=[&](const QString &lang,const QString &name){
        const bool switched=AppLanguage::apply(lang,false);const auto low=dialog->findChild<QLineEdit*>("cropMin0")->text();
        const bool ok=switched&&apply->text()==name&&low==box[0]&&destMode->currentIndex()==(dest.isEmpty()?0:1)&&apply->isEnabled();
        if(!ok)result.error=QString("locale=%1 actual=%2 apply=%3 enabled=%4 low=%5 destMode=%6")
          .arg(lang,AppLanguage::current(),apply->text()).arg(apply->isEnabled()).arg(low).arg(destMode->currentIndex());return ok;};
      result.translated=verify("ja_JP",QString::fromUtf8(u8"切り抜き開始"))&&dialog->grab().save(capture+"/dialog-ja.png")&&
          verify("zh_CN",QString::fromUtf8(u8"开始裁剪"))&&dialog->grab().save(capture+"/dialog-zh.png")&&
          verify("en_US","Crop")&&dialog->grab().save(capture+"/dialog-en.png")&&view.grabFramebuffer().save(capture+"/crop-box.png");
      if(!result.translated){dialog->reject();return;}
    }
    result.applied=apply->isEnabled();if(result.applied)apply->click();else dialog->reject();
  });
  timer.start(5);action.trigger();return result;
}
bool exportLaz(QAction &action,const QString &path){
  QTimer t;bool clicked=false;QString error;
  QObject::connect(&t,&QTimer::timeout,[&]{QWidget *a=QApplication::activeModalWidget();
    if(auto *m=qobject_cast<QMessageBox*>(a)){error=m->text();m->reject();return;}
    if(clicked||!a||a->objectName()!="modelExportDialog")return;
    auto *fmt=a->findChild<QComboBox*>("modelExportFormat");auto *dst=a->findChild<QLineEdit*>("modelExportPath");auto *go=a->findChild<QPushButton*>("confirmModelExport");
    if(!fmt||!dst||!go||fmt->findData(int(ModelExportFormat::Laz))<0){qobject_cast<QDialog*>(a)->reject();return;}
    fmt->setCurrentIndex(fmt->findData(int(ModelExportFormat::Laz)));dst->setText(path);clicked=go->isEnabled();if(clicked)go->click();else qobject_cast<QDialog*>(a)->reject();
  });t.start(5);action.trigger();return clicked&&error.isEmpty()&&QFileInfo(path).size()>0;
}
}
bool runSourceCropSmoke(MainWindow &window,const QString &path){
  const QDir input(path),out(qEnvironmentVariable("GSW_SOURCE_CROP_UI_OUTPUT"));
  auto need=[&](bool v,const QString &why){QFile f(out.filePath("trace.txt"));if(f.open(QIODevice::WriteOnly|QIODevice::Append))f.write(((v?"PASS ":"FAIL ")+why+'\n').toUtf8());if(!v)qCritical().noquote()<<why;return v;};
  if(path.isEmpty()||!out.exists()||qEnvironmentVariableIsEmpty("GSW_SOURCE_CROP_UI_OUTPUT"))return false;
  QTemporaryDir tmp;QDir dir(tmp.path());QString err;
  auto *doc=window.findChild<WorkspaceDocument*>();auto *view=qobject_cast<NativeViewport*>(window.centralWidget());
  auto *action=window.findChild<QAction*>("sourceCloudCropAction");auto *exp=window.findChild<QAction*>("exportModelAction");
  if(!need(tmp.isValid()&&doc&&view&&action&&exp&&dir.mkdir("one")&&dir.mkdir("two")&&dir.mkdir("moved")&&doc->createUntitled(dir.filePath("one"),"Crop",&err),"source crop controls: "+err))return false;
  window.resize(1280,800);
  auto active=[&]{for(auto o:doc->sceneObjects())if(o.id==doc->activeSceneId())return o;return SceneObject{};};
  auto loaded=[&]{return waitFor([&]{return !active().path.isEmpty()&&QFileInfo(view->scenePath())==QFileInfo(active().path)&&action->isEnabled()&&view->exportableModelAvailable()&&!view->hasEditableScene();});};
  if(!need(doc->setScenePath(input.filePath("survey.ply"),&err)&&loaded()&&active().vertexCount==1'000'003,"original million-record scene open in paged mode: "+err))return false;
  const auto cache=PointCloudCache::loadForSource(active().path,&err);
  if(!need(cache.isValid(),"real paged cache: "+err))return false;
  int sampleCount=0,sampleHits=-1;
  for(int attempt=0;attempt<5;++attempt){
    const QPointF c=view->rect().center();
    QWheelEvent wheel(c,view->mapToGlobal(c.toPoint()),{},QPoint(0,-120*(attempt?5:16)),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
    QApplication::sendEvent(view,&wheel);
    if(!waitFor([&]{view->grabFramebuffer();return view->displayedPointPages()==QSet<int>{cache.rootNode}&&view->pointPagingSettled();},2700))continue;
    const auto page=PointCloudCache::readNode(cache,cache.rootNode);if(!page.isValid()||view->renderedPointCount()!=0)continue;
    sampleCount=int(page.vertices.size());sampleHits=0;
    for(const auto &p:page.vertices){const auto q=cache.coordinates.globalFromLocal({p.x,p.y,p.z});
      if(q.x>=650000&&q.x<=650001&&q.y>=4500000&&q.y<=4500001&&q.z>=-2&&q.z<=0)++sampleHits;}
    if(sampleHits==0&&sampleCount==view->displayedPointSampleCount())break;
  }
  if(!need(sampleCount>0&&sampleCount<1'000'003&&sampleHits==0&&sampleCount==view->displayedPointSampleCount(),
           QString("live frame has no source point in test box (%1 drawn, %2 hits)").arg(sampleCount).arg(sampleHits)))return false;
  if(!view->grabFramebuffer().save(out.filePath("paged-source.png")))return false;
  const std::array<QString,6> slim{"650000","4500000","-2","650001","4500001","0"};
  const std::array<QString,6> wide{"640000","4400000","-10","660000","4600000","10"};
  const auto tx=[&]{return QDir(doc->rootPath()).entryList({"cloud-crop-*"},QDir::Dirs|QDir::Hidden|QDir::NoDotAndDotDot);};
  const auto before=doc->sceneCollectionJson();const auto beforeFiles=tx();
  auto stop=drive(*action,*view,wide,4,{},true);
  if(!need(stop.applied&&stop.cancelled&&stop.progress>0&&stop.error.isEmpty()&&doc->sceneCollectionJson()==before&&tx()==beforeFiles,"cancel after actual progress; no rows or staged project files: "+stop.error))return false;
  auto externalStop=drive(*action,*view,wide,4,out.filePath("cancelled-target"),true);
  if(!need(externalStop.applied&&externalStop.cancelled&&externalStop.progress>0&&externalStop.error.isEmpty()&&
           !QFileInfo::exists(out.filePath("cancelled-target"))&&doc->sceneCollectionJson()==before,"cancel external transaction; existing project and output parent intact"))return false;
  auto cut=drive(*action,*view,slim,1,out.filePath("off-sample"),false,out.path());
  const bool unchanged=doc->sceneCollectionJson()==before,exists=QFileInfo::exists(out.filePath("off-sample/crop.ply"));
  if(!need(cut.applied&&cut.translated&&cut.error.isEmpty()&&unchanged&&exists,
       QString("actual translated crop writes previously unseen records: dialog=%1 translated=%2 applied=%3 unchanged=%4 file=%5; ")
         .arg(cut.dialog).arg(cut.translated).arg(cut.applied).arg(unchanged).arg(exists)+cut.error))return false;
  // Change only this runner-owned fixture after loading it. A stale crop must
  // not publish a folder (or an earlier tile) or change the scene document.
  const auto originalSize=QFileInfo(active().path).size();QFile changedFile(active().path);
  if(!changedFile.open(QIODevice::Append)||changedFile.write("bad",3)!=3||!changedFile.flush())return false;changedFile.close();
  auto damaged=drive(*action,*view,wide,4,out.filePath("damaged-target"),false);
  const bool refused=damaged.applied&&!damaged.error.isEmpty()&&!QFileInfo::exists(out.filePath("damaged-target"))&&doc->sceneCollectionJson()==before;
  if(!need(changedFile.resize(originalSize)&&refused,"reject changed source without publishing any tile or modifying the project"))return false;
  if(!need(doc->createUntitled(dir.filePath("two"),"Portable crop",&err)&&dropCloud(*view,input.filePath("points-8.laz"))&&loaded()&&active().lasCloud["pointCount"].toInteger()==5,"real LAZ drop prepared working + survey records: "+err))return false;
  auto par=active();par.translation={80,-22,13};par.rotation=QQuaternion::fromAxisAndAngle(0,0,1,30);
  if(!need(doc->setSceneObjectTransforms({par},&err),"set nonidentity display placement without moving survey coordinates"))return false;
  const QFileInfo fs(par.path);QBitArray removed(5,false);removed.setBit(1);
  const QString masked=dir.filePath("masked.gsw");
  if(!need(doc->saveWithScenePointEdits({{par.id,par.path,removed,fs.size(),fs.lastModified().toMSecsSinceEpoch()}},[&]{return doc->save(masked,&err);},&err)&&window.openProjectFile(masked)&&loaded()&&active().savedDeletion==removed&&view->modelExportOptions().deletedVertices==removed,"load a genuine portable project with original row 1 already deleted: "+err))return false;
  const std::array<QString,6> bounds{"649999.125","4499000","100","650001.125","4501000","200"};
  auto parentFrame=view->modelExportOptions();
  parentFrame.applyTransform=true;parentFrame.sceneUnitScale=1.;
  auto grid=drive(*action,*view,bounds,2,{},false);
  if(!need(grid.applied&&grid.error.isEmpty()&&doc->sceneObjects().size()==3,"publish both non-empty LAS tiles in a single workspace action: "+grid.error))return false;
  QStringList tiles;
  for(const auto &o:doc->sceneObjects())if(o.id!=par.id){
    // A one-point tile pivots on that point. Compare the placed point, not
    // translation fields that now refer to different rotation centres.
    const auto tile=PlyPointCloudLoader::load(o.path);
    if(!need(tile.isValid()&&tile.coordinates.valid,"read placed tile"))return false;
    const auto p=tile.coordinates.globalMinimum;
    const auto expected=exportPosition(p,parentFrame);
    const double drift=std::hypot(p.x+o.translation.x()-expected.x,p.y+o.translation.y()-expected.y,
                                  p.z+o.translation.z()-expected.z);
    if(!need(o.vertexCount==1&&o.lasCloud["pointCount"].toInteger()==1&&drift<.001&&o.scale==par.scale&&
        std::abs(QQuaternion::dotProduct(o.rotation,par.rotation))>.9999F,"preserve scene placement without baking; previous deletion not resurrected"))return false;
    tiles.append(o.id);
  }
  if(!need(tiles.size()==2&&doc->removeSceneObjects({par.id})&&loaded(),"keep only the two independently portable tiles"))return false;
  const auto pack=dir.filePath("crop.gsw"),moved=dir.filePath("moved/portable.gsw");
  if(!need(doc->save(pack,&err)&&QFile::copy(pack,moved)&&QFile::copy(pack,out.filePath("portable.gsw")),"save and copy crop project: "+err))return false;
  QDir owner=QFileInfo(path).dir();if(!need(owner.rename(QFileInfo(path).fileName(),"originals-away")&&window.openProjectFile(moved)&&loaded(),"move originals away and open relocated project"))return false;
  QJsonArray names;
  for(const auto &id:tiles){
    if(!need(doc->activateSceneObject(id)&&doc->setSceneObjectVisibility({id},true)&&loaded(),"read actual relocated tile"))return false;
    const auto o=active();const auto name=o.lasCloud["name"].toString();if(!need((name=="tile_0_0_0.laz"||name=="tile_1_0_0.laz")&&
       QFileInfo(o.path).dir().exists("source.lasblob")&&exportLaz(*exp,out.filePath("reopened-"+name)),"full original-entry LAS re-export: "+name))return false;
    names.append(name);
  }
  // Already-imported E57 and text layers use the complete managed scalar PLY.
  // In particular, the rotated station pose is provenance, not a second transform.
  const QDir originals(owner.filePath("originals-away"));
  if(!need(dir.mkdir("three")&&doc->createUntitled(dir.filePath("three"),"Station crop",&err)&&
      dropCloud(*view,originals.filePath(QString::fromUtf8(u8"測量.e57"))),"import genuine two-station E57"))return false;
  SceneObject east;for(const auto &o:doc->sceneObjects())if(o.e57Station["index"].toInt()==2)east=o;
  if(!need(!east.id.isEmpty()&&doc->activateSceneObject(east.id)&&loaded(),"rotated station available"))return false;
  const std::array<QString,6> stationBox{"650006.115","4500002.24","101.99","650006.135","4500002.26","102.01"};
  auto stationCut=drive(*action,*view,stationBox,1,{},false);const auto station=active();
  if(!need(stationCut.applied&&stationCut.error.isEmpty()&&station.vertexCount==1&&station.id!=east.id&&
      station.e57Station["translationMetres"]==east.e57Station["translationMetres"]&&station.e57Station["rotationWxyz"]==east.e57Station["rotationWxyz"]&&
      station.e57Station["validIntensityCount"].toInteger()==1&&QFile::copy(station.path,out.filePath("e57-cropped.ply")),
      "station field frame, original pose, color and fractional intensity: "+stationCut.error))return false;
  if(!need(dir.mkdir("four")&&doc->createUntitled(dir.filePath("four"),"Text crop",&err),"text workspace"))return false;
  const auto preview=textpoints::inspect(originals.filePath("attributes.csv"));auto mapping=preview.suggested;
  mapping.color=textpoints::ColorScale::Word;auto converted=textpoints::convert(preview,mapping,doc->rootPath());
  if(!need(converted.error.isEmpty()&&converted.stage&&doc->adoptTextPointCloud(converted.path,converted.metadata,true,true,&err)&&loaded()&&
      QFile::copy(converted.path,out.filePath("text-original.ply")),"import explicit text attributes and missingness: "+converted.error+err))return false;
  converted.stage->setAutoRemove(false);
  const std::array<QString,6> textBox{"650000","4500000","101","650001.5","4500001","102"};
  auto textCut=drive(*action,*view,textBox,1,{},false);const auto derived=active();
  if(!need(textCut.applied&&textCut.error.isEmpty()&&derived.vertexCount==2&&derived.textCloud["rgbMaximum"].toInt()==65535&&
      derived.textCloud["validIntensityCount"].toInteger()==1&&derived.textCloud["validColorCount"].toInteger()==2&&QFile::copy(derived.path,out.filePath("text-cropped.ply")),
      "text source precision, 16-bit color, missing intensity distinct from zero: "+textCut.error))return false;
  return write(out.filePath("window.json"),QJsonDocument(QJsonObject{{"sourceRows",1000003},{"liveLodRows",sampleCount},{"liveLodHits",sampleHits},
    {"originalIds",QJsonArray{12345,987651}},{"cancelProgress",stop.progress},{"cancelPreserved",true},{"trilingual",true},{"movedTiles",names},
    {"station",station.e57Station},{"text",derived.textCloud}}).toJson());
}
}
