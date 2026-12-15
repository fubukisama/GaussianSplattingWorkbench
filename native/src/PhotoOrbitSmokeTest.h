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
#include <QLineF>
#include <QListWidget>
#include <QMouseEvent>
#include <QPushButton>
#include <QTemporaryDir>
#include <QThread>
#include <QWheelEvent>
#include <algorithm>
#include <cstdio>
#include <optional>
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
  const auto send=[&](QEvent::Type type,QPointF pos,Qt::MouseButton button=Qt::LeftButton,
                      Qt::KeyboardModifiers mods=Qt::NoModifier) {
    QMouseEvent event(type,pos,v->mapToGlobal(pos.toPoint()),type==QEvent::MouseMove?Qt::NoButton:button,
                      type==QEvent::MouseButtonRelease?Qt::NoButton:button,mods);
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
  auto *registered=action("calibratedPhotoRegisteredAction");
  const bool registeredDefault=registered && registered->isChecked();
  std::fprintf(stderr,"ORBIT_QA %s REGISTERED default=%d\n",qPrintable(backend),int(registeredDefault));
  if(!check(front->isChecked() && (registered ? registeredDefault : whole->isChecked()),
            "initial photo mode is in front"))return false;
  whole->trigger();
  if(!check(whole->isChecked(),"independent whole photo remains selectable"))return false;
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
  if(!followOk || !lower || !backdrop)return false;
  // The unchanged product has no registered mode: measure its actual default
  // against the same target. The external observer must see the old offset.
  if(!registered)return save("reg-orbit",f) && save("reg-orbit-model",behind);

  show->setChecked(false);
  v->resetCamera();
  if(!choose(12))return false;
  locate->click();
  show->setChecked(true);
  if(!until([&]{return imageIdVisible(v->grabFramebuffer(),12);}))return false;
  lock->setChecked(true);
  QApplication::sendEvent(v,&wheel);
  const auto drag=[&](Qt::MouseButton key,QPointF delta){
    send(QEvent::MouseButtonPress,center,key);
    send(QEvent::MouseMove,center+delta,key);
    send(QEvent::MouseButtonRelease,center+delta,key);
  };
  // Use the ordinary, photo-off gesture as the independent navigation
  // reference. Include a steep, continuous drag and right-button pan.
  bool intact=true;
  const auto sweep=[&](bool withPhoto) {
    QList<decltype(snapshot())> trace;
    send(QEvent::MouseButtonPress,center);
    for(const QPointF point : {QPointF(42,18),QPointF(93,112),QPointF(126,220),
                               QPointF(225,206),QPointF(279,163)}) {
      send(QEvent::MouseMove,center+point);
      trace.append(snapshot());
      if(withPhoto) {
        const auto frame=v->grabFramebuffer();
        const int gaps=exposedBackground(frame);
        if(!save(QString("scene-held-%1").arg(trace.size()),frame) ||
           gaps<0 || gaps>20 || !hasPatch(frame))intact=false;
      }
    }
    send(QEvent::MouseButtonRelease,center+QPointF(279,163));
    trace.append(snapshot());
    drag(Qt::RightButton,{24,6});
    trace.append(snapshot());
    return trace;
  };
  show->setChecked(false);
  registered->trigger();
  locate->click();
  QApplication::sendEvent(v,&wheel);
  const auto ordinaryStart=snapshot();
  const auto ordinary=sweep(false);
  locate->click();
  QApplication::sendEvent(v,&wheel);
  show->setChecked(true);
  if(!check(until([&]{return hasPatch(v->grabFramebuffer()) && dockReady(12);}),
            "verified scene photo before steep orbit"))return false;
  lock->setChecked(true);
  const bool sameStart=ordinaryStart==snapshot();
  const auto overlayPath=sweep(true);
  if(!check(sameStart && ordinaryStart!=ordinary[0] && ordinary[4]==ordinary[5] &&
            ordinary[5]!=ordinary[6] && overlayPath==ordinary,
            "same camera at every drag, release and pan with Show Images on or off") ||
     !check(intact,"locked photo remains continuous at oblique and side angles"))return false;
  locate->click();
  QApplication::sendEvent(v,&wheel);
  drag(Qt::LeftButton,{65,4});
  drag(Qt::MiddleButton,{15,7});
  const auto original=snapshot();
  registered->trigger();
  const auto sheetReady=[&] {
    const auto sheet=v->grabFramebuffer();
    return hasPatch(sheet) && imageIdVisible(sheet,12);
  };
  if(!check(until(sheetReady),"default in-scene photo after orbit"))return false;
  const auto sheet=v->grabFramebuffer();
  const int sheetGaps=exposedBackground(sheet);
  std::fprintf(stderr,"ORBIT_QA %s SCENE_SHEET gaps=%d\n",qPrintable(backend),sheetGaps);
  if(!check(registered->isChecked() && save("scene-sheet",sheet) &&
            sheetGaps>=0 && sheetGaps<=20 && snapshot()==original,
            "the tilted foreground photo has no clear-colour holes over the scene"))return false;
  lock->setChecked(false);
  send(QEvent::MouseButtonPress,center);
  for (int dx : {20,40,60}) send(QEvent::MouseMove,center+QPointF(dx,12));
  const auto live=snapshot();
  QImage following;
  const bool newImage=until([&]{
    const int id=otherCamera();
    if(id<0)return false;
    following=v->grabFramebuffer();
    return imageIdVisible(following,id) && hasPatch(following);
  },5000);
  send(QEvent::MouseButtonRelease,center+QPointF(60,12));
  const int followingGaps=newImage ? exposedBackground(following) : -1;
  if(!check(newImage && followingGaps>=0 && followingGaps<=20 && live!=original &&
            live==snapshot() && save("scene-follow",following),
            "complete matching scene photo while dragging and no pose reset on release"))return false;
  if(!choose(12) || !until(sheetReady))return false;
  lock->setChecked(true);
  locate->click();
  QApplication::sendEvent(v,&wheel);
  drag(Qt::LeftButton,{65,4});
  drag(Qt::MiddleButton,{15,7});
  if(!check(snapshot()==original,"same oblique pose for the surface comparison"))return false;
  // The measured 3D landmark belongs to the surface mode, not the display plane.
  auto *surface=action("calibratedPhotoSurfaceAction");
  auto *object=action("photoObjectNavigationAction");
  auto *standard=action("photoViewportNavigationAction");
  if(!check(surface && object && standard && standard->isChecked(),
            "default viewport navigation and explicit surface registration"))return false;
  surface->trigger();
  object->trigger();
  if(!check(surface->isChecked() && save("reg-outline",v->grabFramebuffer()) &&
            snapshot()==original,"registered outline at unchanged navigation pose"))return false;
  const auto pair=[&](QString tag,int id){
    const auto pose=snapshot();
    QImage image;
    if(!until([&]{
      image=v->grabFramebuffer();
      return hasPatch(image) && imageIdVisible(image,id);
    },4000))return false;
    rear->trigger();
    const auto scene=v->grabFramebuffer();
    front->trigger();
    return pose==snapshot() && save("reg-"+tag,image) && save("reg-"+tag+"-model",scene);
  };
  if(!check(pair("orbit",12),"source and model share the moved capture"))return false;
  drag(Qt::MiddleButton,{36,9});
  if(!check(pair("pan",12) && snapshot()!=original,"locked image pans with scene"))return false;
  QWheelEvent shrink(center,v->mapToGlobal(center.toPoint()),{},QPoint(0,-120),Qt::NoButton,
                     Qt::NoModifier,Qt::NoScrollPhase,false);
  QApplication::sendEvent(v,&shrink);
  if(!check(pair("zoom",12) && lock->isChecked(),"locked image zooms with scene"))return false;
  // An ordinary closed path must not induce twist. Deliberate roll has
  // its own gesture and must still rotate both registered layers together.
  const auto rollBefore=v->viewOrbitAngles().rollDegrees;
  drag(Qt::LeftButton,{0,48});
  drag(Qt::LeftButton,{-65,-4});
  drag(Qt::LeftButton,{0,-48});
  drag(Qt::LeftButton,{65,4});
  const auto rollAfter=v->viewOrbitAngles().rollDegrees;
  const auto endRoll=center+QPointF(18,0);
  send(QEvent::MouseButtonPress,center,Qt::RightButton);
  send(QEvent::MouseMove,endRoll,Qt::RightButton);
  send(QEvent::MouseButtonRelease,endRoll,Qt::RightButton);
  const auto explicitRoll=v->viewOrbitAngles().rollDegrees;
  if(!check(pair("roll",12) && lock->isChecked(),"locked capture rotates around the inspected point"))return false;
  lock->setChecked(false);
  send(QEvent::MouseButtonPress,center);
  send(QEvent::MouseMove,center+QPointF(29,-3));
  const auto swept=snapshot();
  const bool swapped=until([&]{
    const int id=otherCamera();
    return (id==10 || id==11 || id==22 || id==23) && imageIdVisible(v->grabFramebuffer(),id);
  },5000);
  const int next=otherCamera();
  const bool aligned=swapped && pair("follow",next) && swept==snapshot() &&
                     save("reg-follow-source",board.photos[next]);
  send(QEvent::MouseButtonRelease,center+QPointF(29,-3));
  if(!check(aligned,"registered view follows another photo while dragging"))return false;

  // Inspect actual intermediate images. A perfectly registered final frame
  // alone says nothing about the mouse trajectory that led to it.
  show->setChecked(false);
  v->resetCamera();
  if(!choose(12))return false;
  locate->click();
  show->setChecked(true);
  if(!until([&]{return imageIdVisible(v->grabFramebuffer(),12);}) ||
     !save("control-start",v->grabFramebuffer()))return false;
  const auto aim=v->viewTarget();
  const float distance=v->viewDistance();
  const float startRoll=v->viewOrbitAngles().rollDegrees;
  v->setShowObservationTrackball(true);
  v->setShowCameras(true);
  v->setShowCameraPhotos(true);
  // A translated capture can pass a screen-motion test without revealing
  // another side of the cube. Measure the model-only yellow marker relative
  // to the red face, and the newly visible purple side, in the actual frames.
  struct FaceView {
    QPointF marker;
    double offset;
    int side;
  };
  const auto faces=[](const QImage &image)->std::optional<FaceView> {
    QPointF marker;
    double redX=0;
    int yellow=0,red=0,side=0;
    for(int y=85;y<image.height()-65;++y)for(int x=image.width()/4;x<3*image.width()/4;++x) {
      const auto pixel=image.pixel(x,y);
      const int r=qRed(pixel),g=qGreen(pixel),b=qBlue(pixel);
      if(r>180 && g>165 && b<75) {marker+=QPointF(x,y);++yellow;}
      if(r>155 && g<95 && b<95) {redX+=x;++red;}
      if(r>85 && r<155 && g<85 && b>155)++side;
    }
    if(yellow<8 || red<250)return std::nullopt;
    marker/=double(yellow);
    return FaceView{marker,marker.x()-redX/red,side};
  };
  std::array<std::optional<FaceView>,6> heldFaces;
  send(QEvent::MouseButtonPress,center);
  for(int i=1;i<=6;++i) {
    send(QEvent::MouseMove,center+QPointF(i*12,0));
    if(!save("control-front-"+QString::number(i),v->grabFramebuffer()))return false;
    rear->trigger();
    const auto modelFrame=v->grabFramebuffer();
    if(!save("control-"+QString::number(i),modelFrame))return false;
    heldFaces[i-1]=faces(modelFrame);
    front->trigger();
  }
  send(QEvent::MouseButtonRelease,center+QPointF(72,0));
  const auto stopped=snapshot();
  const auto drift=std::max(std::abs(rollAfter-rollBefore),
                            std::abs(v->viewOrbitAngles().rollDegrees-startRoll));
  const bool stablePivot=v->viewTarget()==aim && v->viewDistance()==distance;
  QImage rest;
  const bool settled=until([&]{
    rest=v->grabFramebuffer();
    const int id=otherCamera();
    return id>=0 && id<count && hasPatch(rest) && imageIdVisible(rest,id);
  },5000);
  v->setShowCameras(false);
  v->setShowCameraPhotos(false);
  v->setShowObservationTrackball(false);
  rear->trigger();
  const auto settledModel=v->grabFramebuffer();
  if(!save("control-rest",rest) || !save("control-rest-model",settledModel))return false;
  const auto settledFaces=faces(settledModel);
  const auto sameModel=[](const auto &x,const auto &y) {
    return x && y && QLineF(x->marker,y->marker).length()<=2.0 &&
           std::abs(x->offset-y->offset)<=2.0;
  };
  const bool rotated=std::all_of(heldFaces.begin(),heldFaces.end(),[](const auto &p){return p.has_value();}) &&
      std::abs(heldFaces.back()->offset-heldFaces.front()->offset)>4. &&
      heldFaces.back()->side>heldFaces.front()->side+100;
  const bool noSnap=sameModel(heldFaces.back(),settledFaces);
  front->trigger();
  const bool kept=settled && stopped==snapshot();
  auto *terrain=action("photoTerrainNavigationAction");
  bool upright=false;
  if(terrain && object && object->isChecked()) {
    terrain->trigger();
    const auto a=v->viewOrbitAngles();
    drag(Qt::LeftButton,{0,24});
    const auto b=v->viewOrbitAngles();
    drag(Qt::RightButton,{36,0});
    const auto c=v->viewOrbitAngles();
    upright=terrain->isChecked() && std::abs(b.pitchDegrees-a.pitchDegrees)>2 &&
            std::abs(c.yawDegrees-b.yawDegrees)>2 && std::abs(c.rollDegrees)<.1 &&
            std::abs(c.pitchDegrees-b.pitchDegrees)<.1 && v->viewTarget()==aim;
    object->trigger();
  }
  std::fprintf(stderr,"ORBIT_QA %s CONTROL roll=%.5f pivot=%d settled=%d tilt=%.5f terrain=%d\n",
               qPrintable(backend),double(drift),int(stablePivot),int(kept),
               double(std::abs(explicitRoll-rollAfter)),int(upright));

  // A full-height projection would push the left edge of this square
  // photograph offscreen. Check the source ID at the actual corner.
  rear->trigger();
  const auto priorToSwitch=v->grabFramebuffer();
  const auto freePose=snapshot();
  if(!choose(12))return false;
  front->trigger();
  if(!until([&]{return imageIdVisible(v->grabFramebuffer(),12);}))return false;
  rear->trigger();
  const auto switchedModel=v->grabFramebuffer();
  show->setChecked(false);
  const auto withoutOverlay=v->grabFramebuffer();
  const bool freeSwitch=freePose==snapshot() && sameModel(faces(priorToSwitch),faces(switchedModel)) &&
      sameModel(faces(switchedModel),faces(withoutOverlay));
  if(!save("switch-before",priorToSwitch) || !save("switch-after",switchedModel) ||
     !save("switch-off",withoutOverlay))return false;
  std::fprintf(stderr,"ORBIT_QA %s WORLD rotated=%d settled=%d switch=%d\n",
               qPrintable(backend),int(rotated),int(noSnap),int(freeSwitch));
  front->trigger();
  v->setFixedSize(416,660);
  if(!choose(12))return false;
  locate->click();
  show->setChecked(true);
  QImage fitted;
  const bool corner=until([&]{
    fitted=v->grabFramebuffer();
    if(fitted.isNull() || fitted.height()<=fitted.width())return false;
    const int inset=fitted.width()/32;
    return fitted.pixelColor(inset,(fitted.height()-fitted.width())/2+inset)==badge(12) &&
           hasPatch(fitted);
  });
  if(!check(corner && save("reg-fit",fitted),"located photo fits both dimensions of a narrow viewport"))return false;
  // On a protected project the image index is bound asynchronously, often
  // after Locate. The already loaded camera rays must suffice for orbit.
  show->setChecked(false);
  v->setCameraPhotoDataset({},{});
  QApplication::sendEvent(v,&wheel);
  if(!v->setSourceCameraView(12))return false;
  const auto aimWithoutPhotos=v->viewTarget();
  if(!v->setSourceCameraView(16))return false;
  return check((aimWithoutPhotos-v->viewTarget()).length() < .001F*v->viewDistance(),
               "Locate on converging cameras shares the subject before photos are bound") &&
         check(rotated,"continuous orbit reveals a new cube face, not a translated photograph") &&
         check(noSnap,"release and automatic follow keep the rendered model still") &&
         check(freeSwitch,"selecting or hiding a photo preserves the visible 3D viewpoint");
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
