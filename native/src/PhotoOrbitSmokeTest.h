#pragma once

#include "PhotoOrbitWitness.h"
#include "MainWindow.h"
#include "NativeViewport.h"

#include <QAction>
#include <QApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QLabel>
#include <QListWidget>
#include <QMouseEvent>
#include <QPushButton>
#include <QTemporaryDir>
#include <QThread>
#include <QWheelEvent>
#include <algorithm>
#include <cstdio>
#include <tuple>

namespace gsw::orbitqa {

template<class Predicate> bool until(Predicate ready, int deadline=14000) {
  QElapsedTimer elapsed;
  elapsed.start();
  do {
    QApplication::processEvents(QEventLoop::AllEvents,25);
    if (ready()) return true;
    QThread::msleep(10);
  } while (elapsed.elapsed()<deadline);
  return false;
}

inline bool writeNew(const QString &path,const QByteArray &bytes) {
  QFile f(path);
  return f.open(QIODevice::WriteOnly | QIODevice::NewOnly) && f.write(bytes)==bytes.size() && f.flush();
}

// The light-theme clear colour is white; our opaque photo background and
// all physical targets are darker. Exclude the frame, HUD and sloping ends.
inline int exposedBackground(const QImage &image) {
  struct Span { int y, first, last; };
  QList<Span> spans;
  for(int y=0;y<image.height();++y) {
    int first=image.width(),last=-1,hits=0;
    for(int x=0;x<image.width();++x) {
      const auto c=image.pixelColor(x,y);
      if(std::abs(c.red()-76)<=10 && std::abs(c.green()-103)<=10 && std::abs(c.blue()-123)<=10) {
        ++hits;first=std::min(first,x);last=x;
      }
    }
    if(hits*1000>image.width()*105)spans.append({y,first,last});
  }
  if(spans.size()<45)return -1;
  const auto h=spans.last().y-spans.first().y;
  int gaps=0;
  for(const auto &s:spans) {
    const auto y=s.y-spans.first().y;
    if(y<.18*h || y>.82*h)continue;
    for(int x=s.first+25;x<s.last-24;++x) {
      const auto c=image.pixelColor(x,s.y);
      gaps+=std::min({c.red(),c.green(),c.blue()})>=252;
    }
  }
  return gaps;
}

inline bool runOrbitCase(const QDir &out,bool volume) {
  const auto backend=volume?QStringLiteral("3dgs"):QStringLiteral("2dgs");
  const auto check=[&](bool good,const char *step) {
    std::fprintf(stderr,"ORBIT_QA %s %s %s\n",qPrintable(backend),good?"PASS":"FAIL",step);
    std::fflush(stderr);
    return good;
  };
  QTemporaryDir temp;
  if (!temp.isValid()) return false;
  const auto file=temp.filePath(QStringLiteral("orbit.gsw.json"));
  const QDir root(WorkspaceDocument::projectDataRootForFile(file));
  const auto dataset=root.filePath(QStringLiteral("data/ring"));
  const auto output=root.filePath(QStringLiteral("output/orbit"));
  const auto model=QDir(output).filePath(QStringLiteral("result.ply"));
  const auto board=makeBoard(volume);
  if(!check(board.writeDataset(dataset) && QDir().mkpath(output) && writeNew(model,board.ply) &&
            writeNew(QDir(output).filePath(QStringLiteral("cameras.json")),QJsonDocument(board.cameras).toJson()),
            "24 analytic cameras and source images"))return false;
  WorkspaceDocument document;
  QString error;
  const auto scene=QStringLiteral("turntable-")+backend;
  if(!check(document.create(root.absolutePath(),&error) && document.setDatasetPath(dataset,&error) &&
            document.publishGeneratedScene(model,scene,&error) && document.save(file,&error),
            "saved generated scene"))return false;
  GenerationExperiment task;
  task.id=scene; task.pipeline=QStringLiteral("training");task.backend=backend;
  task.displayName=scene;task.datasetPath=dataset;task.outputRoot=output;
  task.resultPath=model;task.resultSceneId=scene;task.status=QStringLiteral("completed");
  task.createdAt=task.updatedAt=QDateTime::currentDateTimeUtc();
  if(!check(GenerationHistoryStore(root.absolutePath()).upsert(task),"link generated scene to cameras"))return false;

  MainWindow window;
  window.resize(1400,820);
  window.show();
  auto *v=window.findChild<NativeViewport*>();
  auto *list=window.findChild<QListWidget*>("cameraPhotosList");
  auto *preview=window.findChild<QLabel*>("cameraPhotoPixels");
  auto *locate=window.findChild<QPushButton*>("cameraPhotoLocate");
  const auto action=[&](const char *key){return window.findChild<QAction*>(QString::fromLatin1(key));};
  auto *show=action("showCalibratedPhotoAction"),*lock=action("lockCalibratedPhotoAction");
  auto *front=action("calibratedPhotoFrontAction"),*rear=action("calibratedPhotoBehindAction");
  auto *gallery=action("cameraPhotoListAction"),*opaque=action("calibratedPhotoOpacity100Action");
  auto *whole=action("calibratedPhotoWholeReferenceAction"),*strict=action("calibratedPhotoStrictSurfaceAction");
  if(!check(v && list && preview && locate && show && lock && front && rear && gallery && opaque && whole && strict &&
      window.openProjectFile(file) && until([&]{return v->cameraCount()==count && show->isEnabled() &&
          v->gaussianRenderingAvailable();}),"reopen 24 cameras in actual main window"))return false;
  if(!list->isVisible()) gallery->trigger();
  v->setFixedSize(900,570);v->setShowCameras(false);v->setShowObservationTrackball(false);
  v->setEditToolsLocked(true);
  if(!check(until([&]{return list->isVisible() && list->count()==count && v->size()==QSize(900,570);}),
            "image dock and viewport ready"))return false;
  auto save=[&](const QString &tag,const QImage &im){
    return !im.isNull() && im.save(out.filePath(backend+'-'+tag+".png"));
  };
  auto selected=[&]{
    return list->currentItem()?list->currentItem()->text():QString();
  };
  const auto dockReady=[&](int id) {
    const auto pix=preview->pixmap();
    return id>=0 && id<count && selected()==name(id) && !pix.isNull() &&
           pix.toImage().pixelColor(0,0)==badge(id);
  };
  const auto snapshot=[&]{return std::tuple{v->viewTarget(),v->viewOrbitAngles(),v->viewDistance(),v->orthographicProjection()};};
  const auto center=QPointF(v->rect().center());
  const auto send=[&](QEvent::Type type,QPointF pos,Qt::MouseButton button=Qt::LeftButton) {
    QMouseEvent event(type,pos,v->mapToGlobal(pos.toPoint()),type==QEvent::MouseMove?Qt::NoButton:button,
                      type==QEvent::MouseButtonRelease?Qt::NoButton:button,Qt::NoModifier);
    QApplication::sendEvent(v,&event);
  };
  const auto choose=[&](int id) {
    const auto items=list->findItems(name(id),Qt::MatchExactly);
    if(items.size()!=1) return false;
    list->setCurrentItem(items[0]);
    return until([&]{return dockReady(id) && locate->isEnabled();});
  };
  const auto hasPatch=[](const QImage &frame) {
    int hits=0;
    for(int y=60;y<frame.height()-35;y+=2)for(int x=100;x<frame.width()-100;x+=2) {
      const auto c=frame.pixelColor(x,y);
      if(c.red()>225 && c.blue()>185 && c.green()<40 && ++hits>=4)return true;
    }
    return false;
  };
  const auto imageIdVisible=[](const QImage &frame,int id) {
    const auto target=badge(id).rgb();
    int hits=0;
    for(int y=50;y<frame.height()-35;++y)
      for(int x=50;x<frame.width()-50;++x)
        if(frame.pixel(x,y)==target && ++hits>=15)return true;
    return false;
  };
  if(!check(front->isChecked() && whole->isChecked(),"whole photo is in front by default"))return false;
  std::fprintf(stderr,"ORBIT_QA %s DEFAULT opaque=%d\n",qPrintable(backend),int(opaque->isChecked()));
  // Only the negative control needs this; exercise the product's real default.
  if(!opaque->isChecked())opaque->trigger();
  if(!check(choose(12),"choose upper capture by full name"))return false;
  locate->click();
  show->setChecked(true);
  if(!check(until([&]{return hasPatch(v->grabFramebuffer());}),"source marker in calibrated photograph"))return false;
  lock->setChecked(true);
  const auto start=snapshot();
  QWheelEvent wheel(center,v->mapToGlobal(center.toPoint()),{},QPoint(0,-240),Qt::NoButton,
                    Qt::NoModifier,Qt::NoScrollPhase,false);
  QApplication::sendEvent(v,&wheel);
  send(QEvent::MouseButtonPress,center);
  for(int dx:{18,38,65}) {
    send(QEvent::MouseMove,center+QPointF(dx,4));
    if(!save(QString("drag-%1").arg(dx),v->grabFramebuffer()))return false;
  }
  send(QEvent::MouseButtonRelease,center+QPointF(65,4));
  send(QEvent::MouseButtonPress,center,Qt::MiddleButton);
  send(QEvent::MouseMove,center+QPointF(15,7),Qt::MiddleButton);
  send(QEvent::MouseButtonRelease,center+QPointF(15,7),Qt::MiddleButton);
  const auto moved=snapshot();
  const auto f=v->grabFramebuffer();
  v->setShowCameras(true);
  v->setShowObservationTrackball(true);
  if(!save("decorated",v->grabFramebuffer()))return false;
  v->setShowCameras(false);
  v->setShowObservationTrackball(false);
  strict->trigger();
  if(!check(strict->isChecked() && save("strict",v->grabFramebuffer()) &&
            snapshot()==moved,"strict projection at the same moved pose"))return false;
  whole->trigger();
  rear->trigger();
  const auto behind=v->grabFramebuffer();
  const bool held=lock->isChecked() && dockReady(12) && moved!=start && moved==snapshot();
  show->setChecked(false);
  const auto without=v->grabFramebuffer();
  if(!check(save("front",f) && save("rear",behind) && save("model",without) &&
       save("source",board.photos[12]) && held && moved==snapshot(),"lock preserves photo, not pose; independent layers"))return false;

  front->trigger();
  v->resetCamera();
  locate->click();
  QApplication::sendEvent(v,&wheel);
  show->setChecked(true);
  if(!check(until([&]{return hasPatch(v->grabFramebuffer());}),"reacquire original after toggle"))return false;
  const auto initial=snapshot();
  send(QEvent::MouseButtonPress,center);
  for (int x : {22,46,70,94}) {
    send(QEvent::MouseMove,center+QPointF(x,1));
    if(!save(QString("sweep-%1").arg(x),v->grabFramebuffer()))return false;
  }
  const auto dragPose=snapshot();
  const auto otherCamera=[&]{
    for(int i=0;i<count;++i)if(i!=12 && dockReady(i))return i;
    return -1;
  };
  const bool followed=until([&]{
    const int id=otherCamera();
    if(id!=10 && id!=11 && id!=22 && id!=23)return false;
    const auto actual=v->grabFramebuffer();
    return hasPatch(actual) && imageIdVisible(actual,id);
  },4000);
  const int idx=otherCamera();
  const bool stable=dragPose!=initial && dragPose==snapshot();
  const auto heldFrame=v->grabFramebuffer();
  const bool saved=save("held",heldFrame) && save("dock",preview->pixmap().toImage()) &&
                   idx>=0 && idx<count && save("held-source",board.photos[idx]);
  send(QEvent::MouseButtonRelease,center+QPointF(94,1));
  if(!saved)return false;
  std::fprintf(stderr,"ORBIT_QA %s FOLLOW before=12 after=%d stable=%d\n",qPrintable(backend),idx,int(stable));
  const bool followOk=check(followed && stable && idx>=0 && !lock->isChecked(),
                            "automatic selection and matching preview changed while mouse held");
  const bool located=choose(3);
  if(located)locate->click();
  const bool manual=located && until([&]{return dockReady(3) && hasPatch(v->grabFramebuffer()) &&
                                           imageIdVisible(v->grabFramebuffer(),3);});
  const bool lower=check(manual && save("lower",v->grabFramebuffer()),"explicit lower-ring pose and photo");
  if(!lower)return false;
  lock->setChecked(true);
  QApplication::sendEvent(v,&wheel);
  if(!check(save("portrait",v->grabFramebuffer()) && save("portrait-source",board.photos[3]) &&
            dockReady(3),"portrait capture in free view"))return false;
  const int a=exposedBackground(f),b=exposedBackground(behind),c=exposedBackground(heldFrame);
  std::fprintf(stderr,"ORBIT_QA %s GAPS front=%d rear=%d held=%d\n",qPrintable(backend),a,b,c);
  const bool backdrop=check(std::min({a,b,c})>=0 && std::max({a,b,c})<=20,
                            "no clear-colour crescent around the moving turntable");
  return followOk && lower && backdrop;
}

inline bool runPhotoOrbitSmoke() {
  const auto folder=qEnvironmentVariable("GSW_SMOKE_OUTPUT_DIR");
  if(!QDir::isAbsolutePath(folder) || !QDir().mkpath(folder) ||
     !QDir(folder).isEmpty(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot))
    return false;
  const bool a=runOrbitCase(QDir(folder),true);
  const bool b=runOrbitCase(QDir(folder),false);
  return a && b;
}
} // namespace gsw::orbitqa
