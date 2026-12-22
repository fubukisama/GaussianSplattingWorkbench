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

// Only the negative-control board has splats beyond the camera field. At
// capture 12 a half-width spans 2.17 world units at the subject distance.
// Two bright green disks at +/-2.85 are outside it, but in the wide viewport.
inline bool addExteriorSplats(Board &board, bool volume) {
  const auto cam=camera(12);
  const auto q=QQuaternion::rotationTo(QVector3D(0,0,1),-cam.forward);
  const int offset=board.ply.indexOf("element vertex ")+15;
  const int end=board.ply.indexOf('\n',offset);
  bool ok=false;
  const int n=board.ply.mid(offset,end-offset).toInt(&ok);
  if(!ok || n<1)return false;
  board.ply.replace(offset,end-offset,QByteArray::number(n+2));
  for(float x:{-2.85F,2.85F}) {
    const auto p=x*cam.right;
    const auto field=[&](float v){board.ply+=QByteArray::number(v,'g',8)+' ';};
    for(float v:{p.x(),p.y(),p.z(),-1.76F,1.76F,-1.76F,6.F,-2.6F,-2.6F})field(v);
    if(volume)field(-3.F);
    field(q.scalar());field(q.x());field(q.y());
    board.ply+=QByteArray::number(q.z(),'g',8)+'\n';
  }
  return true;
}

inline bool runOrbitCase(const QDir &out,bool volume,bool exterior=false,QColor underlay={}) {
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
  auto board=makeBoard(volume,underlay);
  if(exterior && !addExteriorSplats(board,volume))return false;
  // A second landmark on the turntable, 1.04 units below the cube marker.
  // Only the ink changes between cameras. Its position comes from the
  // analytic pinhole fixture, not from the application's depth renderer.
  const auto plateInk=[](int id){return id==12 ? QColor(12,236,226) : QColor(123,249,12);};
  for(int id:{12,23}) {
    QPainter paint(&board.photos[id]);
    paint.setPen(Qt::NoPen);
    paint.setBrush(plateInk(id));
    QPolygonF patch;
    for(auto p:{QPointF(.22,-1.14),QPointF(.38,-1.14),QPointF(.38,-.98),QPointF(.22,-.98)})
      patch << project(id,{float(p.x()),float(p.y()),-halfSide});
    paint.drawPolygon(patch);
  }
  if (underlay.isValid()) {
    // Reserve two channels for a photo-only signature. Keep the original ID
    // badge and encode the checkerboard/occlusion detail in the red channel.
    auto &image=board.photos[12];
    image=image.convertToFormat(QImage::Format_ARGB32);
    for (int y=0;y<image.height();++y) for (int x=0;x<image.width();++x) {
      if (x<32 && y<32) continue;
      const int red=24+qGray(image.pixel(x,y))*4/5;
      const bool hole=x>=245 && x<259 && y>=249 && y<265;
      image.setPixel(x,y,hole ? qRgba(0,0,0,0) : qRgb(red,97,167));
    }
  }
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
  auto *depthOnly=action("calibratedPhotoDepthOnlyAction");
  auto *tilted=action("calibratedPhotoSheetAction");
  const bool registeredDefault=registered && registered->isChecked();
  std::fprintf(stderr,"ORBIT_QA %s REGISTERED default=%d\n",qPrintable(backend),int(registeredDefault));
  if(!check(front->isChecked() && (registered ? registeredDefault : whole->isChecked()),
            "initial photo mode is in front"))return false;
  auto *freeOrbit=action("photoFreeOrbitNavigationAction");
  auto *standard=action("photoViewportNavigationAction");
  if(!check(freeOrbit && standard && freeOrbit->isChecked() && !standard->isChecked(),
            "free orbit is the default before loading any photo"))return false;
  if (underlay.isValid()) {
    auto *half=action("calibratedPhotoOpacity50Action");
    if (!registeredDefault || !half || !opaque->isChecked() || !choose(12)) return false;
    const auto tag=underlay.red()>128 ? QStringLiteral("red-") : QStringLiteral("green-");
    locate->click();
    const auto start=snapshot();
    show->setChecked(true);
    const auto seen=[&] {
      const auto picture=v->grabFramebuffer();
      const auto ink=picture.pixelColor(picture.width()/2+40,picture.height()/2);
      return std::abs(ink.green()-97)<=1 && std::abs(ink.blue()-167)<=1 && dockReady(12);
    };
    if (!check(until(seen),"opaque cover source reached the viewport")) return false;
    lock->setChecked(true);
    if (!save(tag+"source",board.photos[12]) || !save(tag+"located",v->grabFramebuffer())) return false;
    send(QEvent::MouseButtonPress,center);
    send(QEvent::MouseMove,center+QPointF(56,11));
    if (!save(tag+"held",v->grabFramebuffer())) return false;
    send(QEvent::MouseButtonRelease,center+QPointF(56,11));
    const auto moved=snapshot();
    if (!check(moved!=start && save(tag+"orbit",v->grabFramebuffer()),"cover orbit")) return false;
    QWheelEvent zoom(center,v->mapToGlobal(center.toPoint()),{},QPoint(0,480),Qt::NoButton,
                     Qt::NoModifier,Qt::NoScrollPhase,false);
    QApplication::sendEvent(v,&zoom);
    const auto closer=snapshot();
    if (!check(std::get<2>(closer)<std::get<2>(moved) && save(tag+"zoom",v->grabFramebuffer()),
               "cover zoom")) return false;
    half->trigger();
    if (!save(tag+"half",v->grabFramebuffer())) return false;
    opaque->trigger();
    rear->trigger();
    if (!save(tag+"rear",v->grabFramebuffer())) return false;
    front->trigger();
    strict->trigger();
    if (!save(tag+"strict",v->grabFramebuffer())) return false;
    registered->trigger();
    if (!save(tag+"returned",v->grabFramebuffer())) return false;
    show->setChecked(false);
    return check(closer==snapshot() && save(tag+"off",v->grabFramebuffer()),
                 "cover controls preserve pose");
  }
  if(exterior) {
    if(!registeredDefault || !choose(12))return false;
    locate->click();
    QWheelEvent back(center,v->mapToGlobal(center.toPoint()),{},QPoint(0,-240),Qt::NoButton,
                     Qt::NoModifier,Qt::NoScrollPhase,false);
    QApplication::sendEvent(v,&back);
    send(QEvent::MouseButtonPress,center);
    send(QEvent::MouseMove,center+QPointF(12,4));
    send(QEvent::MouseButtonRelease,center+QPointF(12,4));
    const auto pose=snapshot();
    const auto fringe=[](const QImage &im) {
      int left=0,right=0;
      for(int y=im.height()/4;y<3*im.height()/4;++y)for(int x=0;x<im.width();++x) {
        const QRgb c=im.pixel(x,y);
        if(qGreen(c)>180 && qRed(c)<80 && qBlue(c)<80) {
          if(x<im.width()/4)++left;
          if(x>=im.width()*3/4)++right;
        }
      }
      return std::pair{left,right};
    };
    const auto before=v->grabFramebuffer();
    const auto [left,right]=fringe(before);
    if(!check(save("fringe-before",before) && left>=12 && right>=12,
              "both exterior witnesses visible without a photo"))return false;
    show->setChecked(true);
    QImage photo;
    if(!until([&]{photo=v->grabFramebuffer();return hasPatch(photo) && dockReady(12);}))return false;
    // These colours occur only in the source photo. Check the two depths
    // in the default free view, not a separate whole-photo comparison.
    const auto inkPixels=[](const QImage &im,QColor ink) {
      int count=0;
      for(int y=85;y<im.height()-65;++y)for(int x=im.width()/4;x<3*im.width()/4;++x) {
        const QRgb rgb=im.pixel(x,y);
        if(std::max({std::abs(qRed(rgb)-ink.red()),std::abs(qGreen(rgb)-ink.green()),
                    std::abs(qBlue(rgb)-ink.blue())})<=2)++count;
      }
      return count;
    };
    const int topInk=inkPixels(photo,markerInk()),rimInk=inkPixels(photo,plateInk(12));
    std::fprintf(stderr,"ORBIT_QA %s PRIORITY top=%d rim=%d\n",qPrintable(backend),topInk,rimInk);
    if(!check(opaque->isChecked() && topInk>=12 && rimInk>=12 &&
              inkPixels(before,markerInk())==0 && inkPixels(before,plateInk(12))==0,
              "free foreground uses verified photo colours at both depths"))return false;
    rear->trigger();
    const auto behind=v->grabFramebuffer();
    front->trigger();
    show->setChecked(false);
    const auto restored=v->grabFramebuffer();
    const auto [a,b]=fringe(photo);
    const auto [c,d]=fringe(behind);
    std::fprintf(stderr,"ORBIT_QA %s EXTERIOR left=%d right=%d front=%d rear=%d\n",
                 qPrintable(backend),left,right,a+b,c+d);
    return check(save("fringe-photo",photo) && save("fringe-rear",behind) &&
                 save("fringe-restored",restored) && a+b+c+d==0 &&
                 fringe(before)==fringe(restored) && pose==snapshot() &&
                 exposedBackground(photo)>=0 && exposedBackground(photo)<=20,
                 "only the projected photo bounds hide exterior splats; off restores both");
  }
  // Test physical camera vectors. Euler yaw and roll can wrap at a pole.
  // Each 45 degree stroke starts a fresh drag, including across both poles.
  if(!choose(12))return false;
  for(int k=0;k<4;++k) {
    QList<OrbitFrame> baseline;
    for(bool photos:{false,true}) {
      show->setChecked(false);
      locate->click();
      if(photos) {
        show->setChecked(true);
        if(!until([&]{return hasPatch(v->grabFramebuffer()) && dockReady(12);}))return false;
        lock->setChecked(true);
      }
      const auto initial=snapshot();
      const auto first=orbitFrame(v->viewOrbitAngles());
      auto last=first;
      const bool vertical=k>=2;
      const double step=(k%2 ? -7.5 : 7.5)/(vertical ? .28 : .32);
      const auto delta=vertical ? QPointF(0,step) : QPointF(step,0);
      const auto axis=vertical ? QVector3D::crossProduct(-first.cameraOffsetDirection,first.upDirection)
                               : first.upDirection;
      int n=0;
      bool continuous=true;
      for(int i=0;i<6;++i) {
        send(QEvent::MouseButtonPress,center);
        for(int j=1;j<=8;++j) {
          send(QEvent::MouseMove,center+delta*j);
          const auto now=orbitFrame(v->viewOrbitAngles());
          const auto cross=QVector3D::crossProduct(last.cameraOffsetDirection,now.cameraOffsetDirection);
          const auto turn=QVector3D::dotProduct(axis,cross)*(k%2 ? 1.F : -1.F);
          continuous=continuous && turn>.128F && turn<.133F &&
              (now.upDirection-last.upDirection).length()<.134F &&
              v->viewTarget()==std::get<0>(initial) && v->viewDistance()==std::get<2>(initial) &&
              v->orthographicProjection()==std::get<3>(initial);
          if(!photos)baseline.append(now);
          else continuous=continuous &&
              (now.cameraOffsetDirection-baseline[n].cameraOffsetDirection).length()<.0001F &&
              (now.upDirection-baseline[n].upDirection).length()<.0001F;
          last=now;
          ++n;
        }
        const auto held=snapshot();
        send(QEvent::MouseButtonRelease,center+delta*8);
        continuous=continuous && held==snapshot();
      }
      std::fprintf(stderr,"ORBIT_QA %s FREE axis=%d photos=%d samples=%d\n",
                   qPrintable(backend),k,int(photos),n);
      if(!check(continuous && n==48 &&
                (last.cameraOffsetDirection-first.cameraOffsetDirection).length()<.002F &&
                (last.upDirection-first.upDirection).length()<.002F,
                "continuous signed 360 degree orbit and release"))return false;
      lock->setChecked(false);
    }
  }
  show->setChecked(false);
  // The existing non-inversion contract belongs to explicit Upright Orbit.
  const auto poseBeforeMode=snapshot();
  standard->trigger();
  if(!check(standard->isChecked() && !freeOrbit->isChecked() && snapshot()==poseBeforeMode,
            "switching to upright orbit preserves the current pose"))return false;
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
  if(!check(tilted!=nullptr,"separate complete tilted photograph"))return false;
  tilted->trigger();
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
  tilted->trigger();
  const auto sheetReady=[&] {
    const auto sheet=v->grabFramebuffer();
    return hasPatch(sheet) && imageIdVisible(sheet,12);
  };
  if(!check(until(sheetReady),"optional tilted photo after orbit"))return false;
  const auto sheet=v->grabFramebuffer();
  const int sheetGaps=exposedBackground(sheet);
  std::fprintf(stderr,"ORBIT_QA %s SCENE_SHEET gaps=%d\n",qPrintable(backend),sheetGaps);
  if(!check(tilted->isChecked() && save("scene-sheet",sheet) &&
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
  // Restore the actual default. A full-screen or tilted copy fails both
  // depth checks; a stale capture cannot satisfy the second colour check.
  registered->trigger();
  const auto mark=[](const QImage &image,QColor ink,int minimum)->std::optional<QPointF>{
    QPointF sum;
    int hits=0;
    for(int y=85;y<image.height()-65;++y)for(int x=image.width()/4;x<3*image.width()/4;++x) {
      const auto pixel=image.pixel(x,y);
      if(std::max({std::abs(qRed(pixel)-ink.red()),std::abs(qGreen(pixel)-ink.green()),
                   std::abs(qBlue(pixel)-ink.blue())})>23)continue;
      sum+=QPointF(x,y);++hits;
    }
    if(hits<minimum)return std::nullopt;
    return sum/double(hits);
  };
  rear->trigger();
  const auto reference=v->grabFramebuffer();
  front->trigger();
  const auto cube=mark(reference,modelMarkerInk(),12);
  if(!check(registeredDefault && registered->isChecked() && depthOnly && cube && save("fit-model",reference),
            "visible model control for the default projection"))return false;
  std::optional<QPointF> previousRim;
  for(int id : {12,23,12}) {
    if(previousRim) {
      lock->setChecked(false);
      if(!choose(id))return false;
    }
    QImage fitted;
    std::optional<QPointF> rim;
    if(!check(until([&]{
      fitted=v->grabFramebuffer();
      rim=mark(fitted,plateInk(id),12);
      return rim && dockReady(id);
    },4000),"matching source ink on the turntable"))return false;
    lock->setChecked(true);
    const auto top=mark(fitted,markerInk(),12);
    if(!check(top.has_value() && save(QString("context-%1").arg(id),fitted),
              "photo ink on the top face"))return false;
    const double cubeError=QLineF(*cube,*top).length();
    const double rimError=previousRim ? QLineF(*previousRim,*rim).length() : 0.;
    const int gaps=exposedBackground(fitted);
    std::fprintf(stderr,"ORBIT_QA %s CONTEXT id=%d cube=%.2f plate=%.2f gaps=%d\n",
                 qPrintable(backend),id,cubeError,rimError,gaps);
    if(!check(gaps>=0 && gaps<=20 && cubeError<=6. && rimError<=6. && snapshot()==original,
              "default photo continues beyond both aligned surfaces without clear gaps"))return false;
    if(id==12) {
      // Same camera, same lens and same capture as the optional flat
      // sheet. Check the exterior, independently of the foreground mark.
      const auto edge=[](const QImage &im,int y,int direction) {
        for(int i=0;i<im.width()/2;++i) {
          const int x=direction>0 ? i : im.width()-1-i;
          const QColor c=im.pixelColor(x,y);
          if(std::abs(c.red()-76)<=6 && std::abs(c.green()-103)<=6 && std::abs(c.blue()-123)<=6)return x;
        }
        return -1;
      };
      int changed=0;
      for(int y=fitted.height()/3;y<2*fitted.height()/3;++y)for(int sign:{-1,1}) {
        int a=edge(sheet,y,sign), b=edge(fitted,y,sign);
        if(a>=0 && b>=0 && std::abs(a-b)>=2)++changed;
      }
      if(!check(changed>=30,"background follows source depth instead of the flat image plane"))return false;
    }
    // Keep the original measured-surface-only checks independent of the
    // default's display-only continuation. Both must use the same ink.
    depthOnly->trigger();
    fitted=v->grabFramebuffer();
    const auto exactTop=mark(fitted,markerInk(),12),exactRim=mark(fitted,plateInk(id),12);
    if(!check(depthOnly->isChecked() && exactTop && exactRim && QLineF(*cube,*exactTop).length()<=6. &&
              QLineF(*exactTop,*top).length()<=1. && QLineF(*exactRim,*rim).length()<=1. &&
              save(QString("fit-%1").arg(id),fitted),"context never duplicates or displaces foreground ink"))return false;
    int backgroundLeaks=0;
    for(int y=100;y<fitted.height()-55;++y)for(int x=120;x<fitted.width()-120;++x) {
      const auto pixel=fitted.pixel(x,y);
      if(std::abs(qRed(pixel)-76)<5 && std::abs(qGreen(pixel)-103)<5 &&
         std::abs(qBlue(pixel)-123)<5 &&
         std::abs(x-fitted.width()/2)>170)++backgroundLeaks;
    }
    std::fprintf(stderr,"ORBIT_QA %s FIT id=%d cube=%.2f plate=%.2f leaks=%d\n",
                 qPrintable(backend),id,cubeError,rimError,backgroundLeaks);
    if(!check(cubeError<=6. && rimError<=6. && backgroundLeaks<=20 && snapshot()==original,
              "two depths stay aligned without painting unsupported background or moving the camera"))return false;
    previousRim=rim;
    registered->trigger();
  }
  // The measured 3D landmark belongs to the surface mode, not the display plane.
  auto *surface=action("calibratedPhotoSurfaceAction");
  auto *object=action("photoObjectNavigationAction");
  if(!check(surface && object && standard && standard->isChecked(),
            "upright navigation and explicit surface registration"))return false;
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
  // A red arc press followed by a radial crossing previously fed a signed
  // polar angle through the pivot. Compare physical camera frames, never
  // wrapped Euler angles. Keep the guide visible for both journeys.
  standard->trigger();
  registered->trigger();
  // The previous occlusion comparison deliberately ended on the rear
  // layer. Hiding/showing an image preserves that user preference.
  front->trigger();
  if(!check(front->isChecked() && !rear->isChecked() && !show->isChecked() &&
            standard->isChecked() && registered->isChecked(),
            "upright surface fit with foreground selected before the guide comparison"))return false;
  v->setShowObservationTrackball(true);
  if(!check(choose(13),"upper camera 13 selected and decoded for the red arc"))return false;
  locate->click();
  const auto initialFrame=orbitFrame(v->viewOrbitAngles());
  QMatrix4x4 basis;
  basis.lookAt(initialFrame.cameraOffsetDirection,QVector3D(),initialFrame.upDirection);
  QVector3D red=initialFrame.cameraOffsetDirection;
  red.setX(0);
  red.normalize();
  const QPointF pivot(v->width()*.5,v->height()*.5);
  const auto arc=[&](QVector3D p) {
    const auto screen=basis.mapVector(p);
    return pivot+QPointF(screen.x(),-screen.y())*(.12*std::min(v->width(),v->height()));
  };
  const QPointF press=arc(red);
  const auto cross=[&]{
    QList<decltype(snapshot())> trace;
    const auto anchor=snapshot();
    auto last=orbitFrame(v->viewOrbitAngles());
    send(QEvent::MouseButtonPress,press);
    for(int i=1;i<=16;++i) {
      send(QEvent::MouseMove,press+(pivot-press)*(i/8.));
      trace.append(snapshot());
      const auto now=orbitFrame(v->viewOrbitAngles());
      if((last.cameraOffsetDirection-now.cameraOffsetDirection).length()>.05F ||
         (last.upDirection-now.upDirection).length()>.05F ||
         std::abs(v->viewOrbitAngles().rollDegrees)>.1F ||
         std::get<0>(anchor)!=v->viewTarget() || std::get<2>(anchor)!=v->viewDistance())trace.clear();
      last=now;
    }
    send(QEvent::MouseButtonRelease,pivot+(pivot-press));
    if(trace.empty() || trace.last()!=snapshot() || trace.last()==anchor)trace.clear();
    return trace;
  };
  const auto noPhoto=cross();
  if(!check(noPhoto.size()==16,"upright red arc crossing with the photo off"))return false;
  locate->click();
  // At this pose the entire patch lies inside the translucent trackball.
  // Check the unoccluded source pixels first, then show the same guide
  // for both input paths. Never relax the ink threshold or the deadline.
  v->setShowObservationTrackball(false);
  show->setChecked(true);
  QImage bare;
  const bool ready13=until([&]{bare=v->grabFramebuffer();return hasPatch(bare) && dockReady(13);});
  if(!save("fit-source-13",bare) || !check(ready13,"source 13 ink before drawing the trackball"))return false;
  // On the calibrated square, the two side strips have photo pixels
  // but no model. Neither a floating thumbnail nor a patch on the cube
  // can stand in for the complete source field at the located camera.
  const auto fieldPercent=[](const QImage &image) {
    const int h=image.height(),left=(image.width()-h)/2;
    int n=0,hits=0;
    for(int y=h/4;y<3*h/4;++y)for(int dx=h/14;dx<h/8;++dx)
      for(int x:{left+dx,image.width()-1-left-dx}) {
        const auto c=image.pixelColor(x,y);
        hits+=std::abs(c.red()-76)<=4 && std::abs(c.green()-103)<=4 && std::abs(c.blue()-123)<=4;
        ++n;
      }
    return n ? 100.*hits/n : -1.;
  };
  if(!check(imageIdVisible(bare,13) && fieldPercent(bare)>=95.,
            "Locate shows the complete verified source including its unsupported sides"))return false;
  lock->setChecked(true);
  const auto beforeGuide=snapshot();
  v->setShowObservationTrackball(true);
  const auto guided=v->grabFramebuffer();
  if(!check(save("fit-guide-13",guided) && guided!=bare && snapshot()==beforeGuide && dockReady(13),
            "trackball visible without moving the selected photograph"))return false;
  send(QEvent::MouseButtonPress,press);
  send(QEvent::MouseButtonRelease,press);
  if(!check(snapshot()==beforeGuide && fieldPercent(v->grabFramebuffer())>=95.,
            "press and release without moving preserves the complete located field"))return false;
  const auto withPhoto=cross();
  if(!check(noPhoto.size()==16 && withPhoto==noPhoto && save("fit-cross",v->grabFramebuffer()),
            "red arc through pivot: upright and continuous with photos on and off"))return false;
  const auto releasedPose=snapshot();
  v->setShowObservationTrackball(false);
  const auto context=v->grabFramebuffer();
  const int contextGaps=exposedBackground(context);
  if(!check(registered->isChecked() && save("context-released-13",context) && hasPatch(context) &&
            imageIdVisible(context,13) && contextGaps>=0 && contextGaps<=20 &&
            fieldPercent(context)>50. && snapshot()==releasedPose,
            "continuous source field around the model after the red arc drag"))return false;
  depthOnly->trigger();
  const auto released=v->grabFramebuffer();
  v->setShowObservationTrackball(true);
  const auto releasedField=fieldPercent(released);
  if(!check(save("fit-released-13",released) && snapshot()==releasedPose &&
            dockReady(13) && lock->isChecked() && hasPatch(released) && !imageIdVisible(released,13) &&
            releasedField>=0. && releasedField<=1.,
            "surface-only comparison retains the same photo without a background"))return false;
  registered->trigger();
  locate->click();
  if(!check(fieldPercent(v->grabFramebuffer())>=95. && snapshot()==beforeGuide,
            "Locate restores the same complete calibrated frame after orbit"))return false;
  const auto tangent=arc(QQuaternion::fromAxisAndAngle(1,0,0,18).rotatedVector(red));
  send(QEvent::MouseButtonPress,press,Qt::LeftButton,Qt::AltModifier);
  send(QEvent::MouseMove,tangent,Qt::LeftButton,Qt::AltModifier);
  send(QEvent::MouseButtonRelease,tangent,Qt::LeftButton,Qt::AltModifier);
  const auto constrained=orbitFrame(v->viewOrbitAngles());
  if(!check((constrained.cameraOffsetDirection-initialFrame.cameraOffsetDirection).length()>.01F &&
     std::abs(constrained.cameraOffsetDirection.x()-initialFrame.cameraOffsetDirection.x())<.0001F &&
     std::abs(constrained.upDirection.x()-initialFrame.upDirection.x())<.0001F,
     "Alt and red arc still constrain a deliberate X rotation"))return false;
  show->setChecked(false);
  locate->click();
  send(QEvent::MouseButtonPress,center);
  bool level=true;
  for(int i=1;i<=60;++i) {
    send(QEvent::MouseMove,center+QPointF(i*20,std::min(190,i*9)));
    const auto angles=v->viewOrbitAngles();
    level=level && std::abs(angles.rollDegrees)<.1F && angles.pitchDegrees>=49.F && angles.pitchDegrees<90.F;
  }
  send(QEvent::MouseButtonRelease,center+QPointF(1200,190));
  if(!check(level && v->viewOrbitAngles().pitchDegrees>88.F,
            "no inversion on a sustained turn at the upper pole"))return false;
  v->setShowObservationTrackball(false);
  surface->trigger();
  object->trigger();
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
  registered->trigger();
  standard->trigger();
  v->setShowObservationTrackball(false);
  const auto dragFromCapture=[&]{
    QList<decltype(snapshot())> samples;
    if(!v->setSourceCameraView(12))return samples;
    const auto anchor=QPointF(v->rect().center());
    samples.append(snapshot());
    send(QEvent::MouseButtonPress,anchor);
    for(const auto step : {QPointF(42,18),QPointF(93,112),QPointF(126,220),QPointF(225,206)}) {
      send(QEvent::MouseMove,anchor+step);
      samples.append(snapshot());
    }
    send(QEvent::MouseButtonRelease,anchor+QPointF(225,206));
    samples.append(snapshot());
    return samples;
  };
  const auto withIndex=dragFromCapture();
  show->setChecked(false);
  v->setCameraPhotoDataset({},{});
  const auto withoutIndex=dragFromCapture();
  if(!check(withIndex.size()==6 && withIndex==withoutIndex && withIndex[0]!=withIndex[1] &&
            withIndex[4]==withIndex[5] && v->cameraCount()==count,
            "the same loaded camera rig orbits identically before and after photo unbinding"))return false;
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
  if (qEnvironmentVariableIsSet("GSW_PHOTO_COVER_QA")) {
    bool ready=true;
    for (bool volume : {true,false}) for (QColor ink : {QColor(255,0,0),QColor(0,255,0)})
      ready=runOrbitCase(QDir(folder),volume,false,ink) && ready;
    return ready;
  }
  const bool a=runOrbitCase(QDir(folder),true);
  const bool b=runOrbitCase(QDir(folder),false);
  const bool fringe3d=runOrbitCase(QDir(folder),true,true);
  const bool fringe2d=runOrbitCase(QDir(folder),false,true);
  return a && b && fringe3d && fringe2d;
}
} // namespace gsw::orbitqa
