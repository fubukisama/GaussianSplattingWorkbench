#include "ReconstructionReviewSmokeTest.h"
#include "ReconstructionReviewDialog.h"
#include "TrainingDialog.h"
#include "MeshGenerationDialog.h"
#include "NativeViewport.h"
#include "AppLanguage.h"
#include "AppTheme.h"
#include "MainWindow.h"
#include "AppLanguage.h"
#include "ViewportCamera.h"
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QMutex>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QScopeGuard>
#include <QTableView>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QWheelEvent>
#include <array>
#include <cstdio>
#include <cmath>
#include <functional>
#include <memory>
#include <tuple>
#include <type_traits>
namespace gsw {
namespace {
bool wait(const std::function<bool()> &f){QElapsedTimer timer;timer.start();while(!f()&&timer.elapsed()<20000){QEventLoop loop;QTimer::singleShot(10,&loop,&QEventLoop::quit);loop.exec();}return f();}
bool check(bool ok,const char *s){std::fprintf(stderr,"Reconstruction review %s: %s\n",ok?"PASS":"FAIL",s);std::fflush(stderr);return ok;}
bool write(const QString &p,const QByteArray &data){QFile f(p);return f.open(QIODevice::WriteOnly)&&f.write(data)==data.size();}

auto navigationState(const NativeViewport &view) {
  return std::tuple{view.viewTarget(), view.viewOrbitAngles(), view.viewDistance(),
                    view.orthographicProjection()};
}

QRect photoInkBounds(const QImage &image, const QColor &ink) {
  QRect bounds;
  for (int y = 2; y < image.height() - 2; y += 4) {
    for (int x = 2; x < image.width() - 2; x += 4) {
      const auto color = image.pixelColor(x,y);
      if (std::abs(color.red() - ink.red()) <= 2 && std::abs(color.green() - ink.green()) <= 2 &&
          std::abs(color.blue() - ink.blue()) <= 2) bounds |= QRect(x,y,1,1);
    }
  }
  return bounds;
}

// Observe actual selected-card pixels and ordinary mouse input, not the
// projector's own computed bounds. Two identical image planes are at measured
// depths 3 and 6 from a third, independently positioned observing camera.
bool cameraCardScaleWitness(const QString &root) {
  QTemporaryDir data(QDir(root).filePath(QStringLiteral("card-scale-XXXXXX")));
  if (!data.isValid()) return false;
  const auto ply = data.filePath(QStringLiteral("fixture.ply"));
  if (!write(ply,"ply\nformat ascii 1.0\nelement vertex 4\nproperty float x\nproperty float y\nproperty float z\nend_header\n-2 -2 0\n2 2 0\n-2 2 3\n2 -2 3\n")) return false;
  const QJsonArray rotation{QJsonArray{1,0,0},QJsonArray{0,1,0},QJsonArray{0,0,1}};
  QJsonArray poses;
  for (const QJsonArray &position : {QJsonArray{-.72,0,0},QJsonArray{.72,0,3},QJsonArray{0,0,-3}}) {
    const auto i = poses.size();
    poses.append(QJsonObject{{"id",int(i)},{"img_name",QString::number(i)+".png"},
        {"width",64},{"height",48},{"fx",60},{"fy",52},{"rotation",rotation},{"position",position}});
  }
  if (!write(data.filePath(QStringLiteral("cameras.json")),QJsonDocument(poses).toJson())) return false;
  NativeViewport view;
  view.resize(800,600); view.setScene(ply,4); view.setEditToolsLocked(true);
  view.setShowObservationTrackball(false); view.setZoomToCursorEnabled(false); view.setShowCameras(true);
  view.show();
  if (!wait([&]{return view.cameraCount()==3 && view.renderedPointCount()==4;}) ||
      !view.setSourceCameraView(2) || view.orthographicProjection()) return false;
  const auto dir=qEnvironmentVariable("GSW_SMOKE_OUTPUT_DIR");
  const auto span=[&](int index,const QString &name) {
    if (!view.highlightCameraPhoto(1-index)) return QRect();
    const QImage base=view.grabFramebuffer();
    if (!view.highlightCameraPhoto(index)) return QRect();
    const QImage img=view.grabFramebuffer(); QRect out;
    if (base.isNull() || base.size()!=img.size()) return out;
    if (!dir.isEmpty() && (!QDir().mkpath(dir) || !img.save(QDir(dir).filePath(name+".png")))) return out;
    for(int y=img.height()/6;y<img.height()*5/6;++y) for(int x=img.width()/6;x<img.width()*5/6;++x) {
      const auto a=img.pixelColor(x,y), b=base.pixelColor(x,y);
      if (a.red()>170 && a.red()-a.green()>25 && a.green()-a.blue()>35 &&
          a.red()-b.red()>35) out |= QRect(x,y,1,1);
    }
    return out;
  };
  const auto nearBox=span(0,QStringLiteral("card-scale-perspective-near"));
  const auto farBox=span(1,QStringLiteral("card-scale-perspective-far"));
  std::fprintf(stderr,"CAMERA_CARD_PERSPECTIVE_PIXELS near=%d far=%d\n",nearBox.width(),farBox.width());
  if (!check(nearBox.width()>=8 && farBox.width()>=5,"both measured camera planes have real visible outlines")) return false;
  if (!check(nearBox.width()>1.65*farBox.width() && nearBox.width()<2.35*farBox.width(),
             "CAMERA_CARD_DEPTH_RATIO: identical camera planes at depths 3 and 6 have a two-to-one projected width")) return false;
  view.restoreSourceCameraView(); view.setAxisView(NavigationAxis::NegativeZ);
  if (!wait([&]{return view.orthographicProjection() &&
      (orbitFrame(view.viewOrbitAngles()).cameraOffsetDirection-QVector3D(0,0,-1)).length()<.0002F;})) return false;
  const auto orthoA=span(0,QStringLiteral("card-scale-ortho-a"));
  const auto orthoB=span(1,QStringLiteral("card-scale-ortho-b"));
  if (!check(orthoA.width()>=8 && std::abs(orthoA.width()-orthoB.width())<=2,
             "orthographic camera size is independent of depth")) return false;
  const auto wheel=[&](int ticks) {
    const QPoint p=view.rect().center();
    QWheelEvent event(p,view.mapToGlobal(p),QPoint(),QPoint(0,ticks*120),Qt::NoButton,
        Qt::NoModifier,Qt::NoScrollPhase,false);
    QApplication::sendEvent(&view,&event);
  };
  wheel(-4);
  const auto zoomedOut=span(0,QStringLiteral("card-scale-zoom-out"));
  std::fprintf(stderr,"CAMERA_CARD_ORTHO_PIXELS near=%d far=%d zoomOut=%d\n",
               orthoA.width(),orthoB.width(),zoomedOut.width());
  if (!check(zoomedOut.width()>=4 && zoomedOut.width()<.70*orthoA.width(),
             "rolling away shrinks the selected outline with the scene")) return false;
  qsizetype activated=-1;
  QObject::connect(&view,&NativeViewport::cameraCardActivated,&view,[&](qsizetype i,bool){activated=i;});
  const auto clickPixel=[&](QPointF px) {
    const QPointF pos=px/view.devicePixelRatioF();
    for(auto type : {QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
      QMouseEvent event(type,pos,view.mapToGlobal(pos.toPoint()),Qt::LeftButton,
          type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
      QApplication::sendEvent(&view,&event);
    }
  };
  clickPixel(zoomedOut.center());
  if (!check(activated==0,"clicking the shrunken card selects the painted camera")) return false;
  activated=-1;
  // Go outside the new edge and the center's small accessibility tolerance.
  const int side=zoomedOut.center().x()<view.width()*view.devicePixelRatioF()/2 ? -1:1;
  clickPixel(zoomedOut.center()+QPoint(side*(zoomedOut.width()/2+6),0));
  if (!check(activated==-1,"click outside the shrunken card does not select its old outline")) return false;
  wheel(4);
  const auto restored=span(0,QStringLiteral("card-scale-zoom-in"));
  return check(std::abs(restored.width()-orthoA.width())<=2,"rolling back restores camera width");
}

// Exercise the user's dense turntable layout using only synthetic input. Read
// marker widths, separation, overlay coverage and picking from rendered frames
// and real input events, not from the product's marker-sizing calculations.
bool denseCameraOverviewWitness(const QString &root) {
  auto &app=*qobject_cast<QApplication*>(QCoreApplication::instance());
  const auto theme=AppTheme::currentThemeMode();
  const auto restoreTheme=qScopeGuard([&]{AppTheme::applyThemeMode(app,theme,false);});
  AppTheme::applyTheme(app,UiTheme::Dark,false);
  QTemporaryDir data(QDir(root).filePath(QStringLiteral("camera-ring-XXXXXX")));
  if (!data.isValid()) return false;
  QByteArray vertices;
  int count = 0;
  const auto point = [&](double x, double y, double z, int r, int g, int b) {
    vertices += QByteArray::number(x) + ' ' + QByteArray::number(y) + ' ' + QByteArray::number(z) + ' ' +
                QByteArray::number(r) + ' ' + QByteArray::number(g) + ' ' + QByteArray::number(b) + '\n';
    ++count;
  };
  constexpr double tau = 6.283185307179586;
  for (int i=0; i<=48; ++i) for (int j=0; j<=48; ++j) {
    const double u=(i-24)/34., v=(j-24)/34.;
    const bool tile=(i/8+j/8)%2;
    point(u,v,.85,tile?222:147,tile?191:122,tile?133:76);
    point(u,-24./34.,j*.85/48.,tile?189:122,tile?151:99,tile?99:57);
    point(24./34.,u,j*.85/48.,tile?151:98,tile?125:78,tile?88:52);
  }
  for(int ring=1;ring<=40;++ring) for(int i=0;i<192;++i) {
    const double a=tau*i/192.; point(1.35*ring/40.*std::cos(a),1.35*ring/40.*std::sin(a),-.04,121,133,138);
  }
  const auto ply=data.filePath(QStringLiteral("turntable.ply"));
  if(!write(ply,"ply\nformat ascii 1.0\nelement vertex "+QByteArray::number(count)+
       "\nproperty float x\nproperty float y\nproperty float z\nproperty uchar red\nproperty uchar green\nproperty uchar blue\nend_header\n"+vertices)) return false;
  QJsonArray poses;
  auto pose=[&](const QVector3D &eye,int w,int h) {
    const QVector3D f=(QVector3D(0,0,.25F)-eye).normalized();
    const QVector3D r=QVector3D::crossProduct(f,{0,0,1}).normalized();
    const QVector3D down=QVector3D::crossProduct(f,r);
    QJsonArray basis;
    for(int k=0;k<3;++k) basis.append(QJsonArray{r[k],down[k],f[k]});
    poses.append(QJsonObject{{"id",int(poses.size())},{"img_name",QString::number(poses.size())+".png"},
        {"width",w},{"height",h},{"fx",w*.92},{"fy",w*.92},{"rotation",basis},{"position",QJsonArray{eye.x(),eye.y(),eye.z()}}});
  };
  constexpr int perRing=48;
  for(int row=0;row<2;++row) for(int i=0;i<perRing;++i){
    const double a=tau*(i+.5*row)/perRing, radius=row?1.85:2.65;
    pose({float(radius*std::sin(a)),float(-radius*std::cos(a)),row?1.85F:.78F},96,64);
  }
  pose({0,-7.0F,4.25F},800,600); // an independently placed observing camera
  if(!write(data.filePath(QStringLiteral("cameras.json")),QJsonDocument(poses).toJson())) return false;
  NativeViewport view; view.resize(800,600); view.setEditToolsLocked(true);
  view.setShowObservationTrackball(false); view.setScene(ply,count); view.show();
  if(!wait([&]{return view.cameraCount()==poses.size() && view.renderedPointCount()==count;}) ||
     !view.setSourceCameraView(poses.size()-1)) return false;
  const QImage off=view.grabFramebuffer();
  view.setShowCameras(true);
  const QImage overview=view.grabFramebuffer();
  if(off.isNull() || off.size()!=overview.size()) return false;
  const auto out=qEnvironmentVariable("GSW_SMOKE_OUTPUT_DIR");
  auto keep=[&](const QImage &frame,const char *name){
    return out.isEmpty() || (QDir().mkpath(out) && frame.save(QDir(out).filePath(QString::fromLatin1(name))));
  };
  if(!keep(off,"card-scale-ring-model.png") || !keep(overview,"card-scale-ring-default.png")) return false;
  const QRect roi(overview.width()/8,overview.height()/8,overview.width()*3/4,overview.height()*3/4);
  int ink=0;
  for(int y=roi.top();y<=roi.bottom();++y) for(int x=roi.left();x<=roi.right();++x) {
    const auto a=overview.pixelColor(x,y), b=off.pixelColor(x,y);
    if(a.blue()-b.blue()-(a.red()-b.red())>8) ++ink;
  }
  auto selectedBox=[&](int index) {
    view.highlightCameraPhoto(index);
    const auto frame=view.grabFramebuffer();
    QRect box;
    for(int y=roi.top();y<=roi.bottom();++y) for(int x=roi.left();x<=roi.right();++x) {
      const auto a=frame.pixelColor(x,y);
      const auto b=overview.pixelColor(x,y);
      if(a.red()>165 && a.red()-a.green()>23 && a.green()-a.blue()>35 &&
         std::abs(a.red()-b.red())+std::abs(a.green()-b.green())+std::abs(a.blue()-b.blue())>48)
        box|=QRect(x,y,1,1);
    }
    return box;
  };
  const auto first=selectedBox(0), next=selectedBox(1);
  const qreal gap=QLineF(first.center(),next.center()).length();
  const double coverage=double(ink)/(roi.width()*roi.height());
  std::fprintf(stderr,"CAMERA_RING_PIXELS width=%d spacing=%.2f coverage=%.5f\n",first.width(),double(gap),coverage);
  if(!check(first.width()>=5 && next.width()>=5 && gap>8 && ink>=100,
            "ring overview keeps distinct, visible camera outlines and blue planes")) return false;
  if(!check(first.width()<=gap*.73 && coverage<.09,
            "CAMERA_RING_SPACING: adjacent sites have daylight between frames without blanketing the subject")) return false;
  const auto beforeTarget=view.viewTarget(); const auto beforeDistance=view.viewDistance();
  auto shiftWheel=[&](int ticks) {
    const QPoint p=view.rect().center();
    QWheelEvent e(p,view.mapToGlobal(p),{},QPoint(0,ticks*120),Qt::NoButton,Qt::ShiftModifier,Qt::NoScrollPhase,false);
    QApplication::sendEvent(&view,&e);
  };
  shiftWheel(6);
  const auto larger=selectedBox(0);
  if(!check(larger.width()>1.35*first.width() && QLineF(larger.center(),first.center()).length()<=2.5 &&
            beforeTarget==view.viewTarget() && beforeDistance==view.viewDistance(),
            "CAMERA_RING_RESIZE: Shift-wheel resizes the marker at the same camera without zoom or orbit")) return false;
  shiftWheel(-6);
  const auto restored=selectedBox(0);
  if(!check(std::abs(restored.width()-first.width())<=2,"opposite marker wheel steps restore the original footprint")) return false;
  if(!keep(view.grabFramebuffer(),"card-scale-ring-selection.png")) return false;
  qsizetype activated=-1;
  QObject::connect(&view,&NativeViewport::cameraCardActivated,&view,[&](qsizetype i,bool){activated=i;});
  const auto click=[&](QPointF pixel){
    const auto pos=pixel/view.devicePixelRatioF();
    for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){
      QMouseEvent e(type,pos,view.mapToGlobal(pos.toPoint()),Qt::LeftButton,
                    type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
      QApplication::sendEvent(&view,&e);
    }
  };
  click(next.center());
  if(!check(activated==1,"dense overview selects the neighboring displayed camera by its true location")) return false;
  AppTheme::applyTheme(app,UiTheme::Light,false);
  return keep(view.grabFramebuffer(),"card-scale-ring-light.png");
}
QJsonObject snapshot(const QString &root){QJsonObject result;QDirIterator it(root,QDir::Files,QDirIterator::Subdirectories);while(it.hasNext()){QFile f(it.next());if(!f.open(QIODevice::ReadOnly))return {};result.insert(QDir(root).relativeFilePath(f.fileName()),QString::fromLatin1(QCryptographicHash::hash(f.readAll(),QCryptographicHash::Sha256).toHex()));}return result;}
QString testPhotoName(int index){
  return index==1?QString::fromUtf8("別/frame0.png"):QString::fromUtf8("写真/frame%1.png").arg(index);
}
bool fixture(const QString &root){QDir dir(root);for(const auto &top:{QStringLiteral("input/"),QStringLiteral("images/")})
  if(!dir.mkpath(top+QString::fromUtf8("写真"))||!dir.mkpath(top+QString::fromUtf8("別")))return false;
  if(!write(dir.filePath(QStringLiteral("owned-main.ply")),"ply\nformat ascii 1.0\nelement vertex 3\nproperty float x\nproperty float y\nproperty float z\nend_header\n0 0 0\n1 0 0\n0 1 0\n"))return false;
  QImage photo(64,48,QImage::Format_RGB32);photo.fill(QColor(110,140,180));
  for(int i=0;i<9;++i){photo.fill(QColor(i==1?230:30+i*17,140,180));const auto name=testPhotoName(i);if(!photo.save(dir.filePath(QStringLiteral("input/")+name)))return false;if(i<2&&!photo.save(dir.filePath(QStringLiteral("images/")+name)))return false;}
  for(int group=0;group<2;++group){const QString folder=group==0?QStringLiteral("sparse/0"):QStringLiteral("distorted/sparse/1");if(!dir.mkpath(folder))return false;const QDir model(dir.filePath(folder));
    if(!write(model.filePath(QStringLiteral("cameras.txt")),"91 PINHOLE 64 48 50 55 32 24\n"))return false;
    QByteArray records;for(int i=0;i<(group==0?2:5);++i){records+=QStringLiteral("%1 0.7071067811865476 0 0 0.7071067811865476 %2 0 0 91 %3\n\n").arg(i*7+3).arg(i*.45).arg(testPhotoName(i)).toUtf8();}
    if(!write(model.filePath(QStringLiteral("images.txt")),records))return false;
    QByteArray points;for(int i=0;i<31;++i)points+=QStringLiteral("%1 %2 %3 %4 120 140 160 0.5 3 0 10 0\n").arg(i+1).arg(i*.01).arg((i%4)*.04).arg(2+(i%5)*.1).toUtf8();
    if(!write(model.filePath(QStringLiteral("points3D.txt")),points))return false;
  }return true;
}

bool mainCameraPhotos(const QString &fixtureRoot,const QString &python,const QString &evidence) {
  QTemporaryDir project(QDir(fixtureRoot).filePath(QStringLiteral("gallery-XXXXXX")));
  if(!project.isValid())return false;
  const auto file=project.filePath(QStringLiteral("gallery.gsw.json"));
  // Match the existing saved-project contract, with the manifest beside (not
  // inside) its owned data directory. No Save-As migration is being tested.
  const QDir root(WorkspaceDocument::projectDataRootForFile(file));
  const auto dataset=root.filePath(QStringLiteral("datasets/two-photos"));
  const auto output=root.filePath(QStringLiteral("output/fixture"));
  const auto model=QDir(output).filePath(QStringLiteral("result.ply"));
  if(!QDir().mkpath(output)||!fixture(dataset))return false;
  // Independently surveyed quad. At camera 1, K projects these four world
  // corners onto (35,25), (41,25), (41,31), (35,31) in the 64x48 raster.
  const QByteArray quad =
      "ply\nformat ascii 1.0\nelement vertex 6\nproperty float x\nproperty float y\nproperty float z\n"
      "property uchar red\nproperty uchar green\nproperty uchar blue\n"
      "element face 2\nproperty list uchar int vertex_indices\nend_header\n"
      "0.07272727 0.21 4 255 100 20\n0.07272727 -0.27 4 255 100 20\n"
      "0.50909091 -0.27 4 255 100 20\n0.50909091 0.21 4 255 100 20\n"
      "-1 -1 -1 255 100 20\n1 1 4 255 100 20\n3 0 2 1\n3 0 3 2\n";
  const QColor firstRaster(46,179,12), secondRaster(14,27,233);
  const auto registeredPath=[&](int i) {
    return QDir(dataset).filePath(QStringLiteral("images/") + testPhotoName(i));
  };
  QImage registered(64,48,QImage::Format_RGB32);
  registered.fill(firstRaster);
  if(!write(model,quad)||!registered.save(registeredPath(0)))return false;
  registered.fill(secondRaster);
  if(!registered.save(registeredPath(1)))return false;
  QJsonArray cameras;
  for(int i=0;i<2;++i) {
    cameras.append(QJsonObject{{"id",i},{"img_name",testPhotoName(i)},{"width",64},{"height",48},
        {"fx",50},{"fy",55},{"position",QJsonArray{0,i*.45,0}},
        {"rotation",QJsonArray{QJsonArray{0,1,0},QJsonArray{-1,0,0},QJsonArray{0,0,1}}}});
  }
  if(!write(QDir(output).filePath(QStringLiteral("cameras.json")),QJsonDocument(cameras).toJson()))return false;
  WorkspaceDocument document;
  const auto scene=QStringLiteral("gallery-owned-output");
  QString error;
  const auto fixtureStep=[&](bool ok,const char *label) {
    if(!ok)std::fprintf(stderr,"Camera photo fixture setup: %s\n",qPrintable(error));
    return check(ok,label);
  };
  if(!fixtureStep(document.create(root.absolutePath(),&error),"create a disposable main project")||
     !fixtureStep(document.setDatasetPath(dataset,&error),"link its synthetic dataset")||
     !fixtureStep(document.publishGeneratedScene(model,scene,&error),"temporary project owns the synthetic result")||
     !fixtureStep(document.save(file,&error),"manifest uses the supported data directory"))return false;
  GenerationExperiment item;item.id=QStringLiteral("gallery-test");item.pipeline=QStringLiteral("training");
  item.backend=QStringLiteral("3dgs");item.displayName=QFileInfo(model).fileName();
  item.datasetPath=dataset;item.outputRoot=output;item.resultPath=model;item.resultSceneId=scene;
  item.status=QStringLiteral("completed");item.createdAt=item.updatedAt=QDateTime::currentDateTimeUtc();
  if(!check(GenerationHistoryStore(root.absolutePath()).upsert(item),"owned result has a scoped camera/photo association"))return false;
  const auto prior=qgetenv("GAUSSIAN_SPLATTING_CONDA_PREFIX");
  const auto restore=qScopeGuard([prior]{if(prior.isNull())qunsetenv("GAUSSIAN_SPLATTING_CONDA_PREFIX");else qputenv("GAUSSIAN_SPLATTING_CONDA_PREFIX",prior);});
  qputenv("GAUSSIAN_SPLATTING_CONDA_PREFIX",QFileInfo(python).absolutePath().toLocal8Bit());
  MainWindow window;
  window.resize(1050,730);window.show();
  if(!check(window.openProjectFile(file),"open the disposable camera project through the main window"))return false;
  auto *viewport=window.findChild<NativeViewport*>();
  auto *show=window.findChild<QAction*>(QStringLiteral("showCamerasAction"));
  auto *thumbs=window.findChild<QAction*>(QStringLiteral("showCameraPhotosAction"));
  auto *frusta=window.findChild<QAction*>(QStringLiteral("showCameraFrustumsAction"));
  auto *order=window.findChild<QAction*>(QStringLiteral("showCameraRecordOrderAction"));
  auto *gallery=window.findChild<QAction*>(QStringLiteral("cameraPhotoListAction"));
  auto *list=window.findChild<QListWidget*>(QStringLiteral("cameraPhotosList"));
  auto *pixels=window.findChild<QLabel*>(QStringLiteral("cameraPhotoPixels"));
  auto *locate=window.findChild<QPushButton*>(QStringLiteral("cameraPhotoLocate"));
  if(!check(viewport&&show&&thumbs&&frusta&&order&&gallery&&list&&pixels&&locate&&
            wait([&]{return show->isEnabled()&&viewport->cameraCount()==2;}),"real main-window camera controls see the owned poses"))return false;
  show->setChecked(true);thumbs->setChecked(true);frusta->setChecked(true);order->setChecked(false);
  auto *sizeSpin=window.findChild<QSpinBox*>(QStringLiteral("cameraMarkerSizeSpin"));
  auto *resetSize=window.findChild<QAction*>(QStringLiteral("resetCameraMarkerSizeAction"));
  if(!check(sizeSpin&&resetSize,"camera display menu exposes a numeric size and reset"))return false;
  resetSize->trigger(); sizeSpin->setValue(80);
  const auto distanceBeforeResize=viewport->viewDistance();
  const QPoint wheelPoint=viewport->rect().center();
  QWheelEvent markerWheel(wheelPoint,viewport->mapToGlobal(wheelPoint),{},QPoint(0,-120),Qt::NoButton,
                           Qt::ShiftModifier,Qt::NoScrollPhase,false);
  QApplication::sendEvent(viewport,&markerWheel);
  if(!check(sizeSpin->value()==75&&viewport->viewDistance()==distanceBeforeResize,
            "camera size editor stays in sync with Shift-wheel without zooming"))return false;
  resetSize->trigger();
  if(!check(sizeSpin->value()==50,"reset restores the standard camera size"))return false;
  if(!check(thumbs->isChecked()&&frusta->isChecked()&&!order->isChecked(),"main camera modes are independently switchable"))return false;
  frusta->setChecked(false);
  if(!list->isVisible())gallery->trigger();
  if(!check(wait([&]{return list->isVisible()&&list->count()==2;}),"main dock lists the linked camera photos"))return false;
  list->setCurrentRow(1);
  if(!check(wait([&]{return !pixels->pixmap().isNull()&&pixels->pixmap().toImage().pixelColor(0,0)==QColor(230,140,180);}),
            "main dock displays the verified second original and not the same-name neighbor"))return false;
  auto *labels=window.findChild<QAction *>(QStringLiteral("showCameraLabelsAction"));
  if(!check(labels&&labels->isEnabled()&&labels->isCheckable(),
            "camera name leaders have an independent viewport control"))return false;
  auto *overlay=window.findChild<QAction *>(QStringLiteral("showCalibratedPhotoAction"));
  auto *lock=window.findChild<QAction *>(QStringLiteral("lockCalibratedPhotoAction"));
  auto *behind=window.findChild<QAction *>(QStringLiteral("calibratedPhotoBehindAction"));
  auto *front=window.findChild<QAction *>(QStringLiteral("calibratedPhotoFrontAction"));
  auto *opaque=window.findChild<QAction *>(QStringLiteral("calibratedPhotoOpacity100Action"));
  auto *partial=window.findChild<QAction *>(QStringLiteral("calibratedPhotoOpacity25Action"));
  if(!check(overlay&&lock&&behind&&front&&opaque&&partial&&overlay->isEnabled()&&
            wait([&]{return viewport->isValid()&&viewport->meshRenderingAvailable();}),
            "real main viewport admits a calibrated photo comparison over visible geometry"))return false;
  viewport->setRenderMode(NativeViewport::RenderMode::Mesh);
  viewport->setShowFrameRate(false);
  viewport->setAxisView(NavigationAxis::PositiveZ);
  if(!check(wait([&]{return viewport->orthographicProjection()&&
           std::abs(viewport->viewOrbitAngles().pitchDegrees-90.F)<.01F;}),
            "the camera label view reaches its settled orthographic pose"))return false;
  const auto evidenceFile=[&](const QString &name) { return QDir(evidence).filePath(name); };
  if(!evidence.isEmpty()&&!QDir().mkpath(evidence))return false;
  labels->setChecked(false);
  const auto unlabelled=viewport->grabFramebuffer();
  labels->trigger();
  const auto labelled=viewport->grabFramebuffer();
  qsizetype added=0;
  if(unlabelled.size()==labelled.size())
    for(int y=90;y<labelled.height()-35;++y)
      for(int x=8;x<labelled.width()-70;++x)
        added += labelled.pixel(x,y)!=unlabelled.pixel(x,y);
  if(!check(added>150&&thumbs->isChecked()&&!overlay->isChecked(),
            "camera labels add visible leaders without enabling the separate photo overlay"))return false;
  if(!evidence.isEmpty()&&(!window.grab().save(evidenceFile(QStringLiteral("camera-photos-main-window.png")))||
      !labelled.save(evidenceFile(QStringLiteral("camera-labels-framebuffer.png")))))return false;
  const auto prevLanguage=AppLanguage::current();
  const auto resetLanguage=qScopeGuard([&]{ (void)AppLanguage::apply(prevLanguage,false); });
  const std::array<QString,3> languages{QStringLiteral("zh_CN"),QStringLiteral("en_US"),QStringLiteral("ja_JP")};
  const std::array<QString,3> captions{QString::fromUtf8("显示相机标签"),
      QString::fromLatin1("Show Camera Labels"),QString::fromUtf8("カメラのラベルを表示")};
  for(size_t i=0;i<languages.size();++i) {
    if(!check(AppLanguage::apply(languages[i],false)&&labels->text()==captions[i]&&labels->isChecked(),
              "camera label caption follows the live language without resetting its state"))return false;
    if(!evidence.isEmpty()&&!viewport->grabFramebuffer().save(evidenceFile(
           QStringLiteral("camera-labels-%1.png").arg(languages[i]))))return false;
  }
  labels->trigger();
  const auto transform=viewport->modelTranslation();
  locate->click();
  const auto frame=orbitFrame(viewport->viewOrbitAngles());
  const auto center=viewport->viewTarget()+frame.cameraOffsetDirection*viewport->viewDistance();
  if(!check((center-viewport->sceneCoordinates().localFromGlobal({0,.45,0})).length()<.0001F&&
            viewport->modelTranslation()==transform,"main photo panel locates the exact pose without editing its model"))return false;
  viewport->restoreSourceCameraView();
  show->setChecked(false);
  window.resize(1360,730); // show the calibrated test raster without horizontal clipping
  if(!check(viewport->setSourceCameraView(0),
            "enable the photo from a different view that sees the surveyed quad"))return false;
  const auto oldTarget=viewport->viewTarget();
  const auto oldAngles=viewport->viewOrbitAngles();
  const auto oldDistance=viewport->viewDistance();
  const auto oldProjection=viewport->orthographicProjection();
  const auto eye=[&] {
    return viewport->viewTarget()+orbitFrame(viewport->viewOrbitAngles()).cameraOffsetDirection*viewport->viewDistance();
  };
  const auto sample=[](const QImage &image,double u,double v) {
    if(image.isNull())return QColor();
    const double imageWidth=image.height()*64./48.;
    const QPoint p(int((image.width()-imageWidth)/2+imageWidth*u/64.),int(image.height()*v/48.));
    return image.valid(p)?image.pixelColor(p):QColor();
  };
  const auto paints=[&](const QColor &expected) {
    const auto image=viewport->grabFramebuffer();
    int hits=0, total=0;
    // An opaque flat fixture should occupy most of its calibrated rectangle.
    // Do not infer which photo is displayed from one pixel: the real viewport
    // also draws editable gizmos, bounds, labels and controls over the image.
    for(int v=7;v<43;v+=2) for(int u=7;u<59;u+=2) {
      const auto actual=sample(image,u,v);
      hits+=actual.isValid()&&std::abs(actual.red()-expected.red())<=2&&
             std::abs(actual.green()-expected.green())<=2&&std::abs(actual.blue()-expected.blue())<=2;
      ++total;
    }
    return hits*4>=total*3;
  };
  opaque->trigger();
  overlay->trigger();
  if(!check(wait([&]{return photoInkBounds(viewport->grabFramebuffer(),secondRaster).width()>12;})&&
             viewport->viewTarget()==oldTarget&&viewport->viewOrbitAngles()==oldAngles&&
             viewport->viewDistance()==oldDistance&&viewport->orthographicProjection()==oldProjection,
             "enabling a verified photo overlay leaves the current view alone"))return false;
  locate->click();
  if(!check((eye()-center).length()<.0001F&&wait([&]{return paints(secondRaster);}),
            "front overlay uses the exact registered pixels rather than archived original"))return false;
  auto frontFrame=viewport->grabFramebuffer();
  if(!evidence.isEmpty()&&!frontFrame.save(evidenceFile(QStringLiteral("calibrated-front.png"))))return false;
  behind->trigger();
  const auto behindFrame=viewport->grabFramebuffer();
  const auto inQuad=sample(behindFrame,38,28);
  if(!check(sample(frontFrame,38,28)==secondRaster&&inQuad.isValid()&&
            inQuad.red()>inQuad.blue()&&sample(behindFrame,33,28)==secondRaster&&
            sample(behindFrame,43,28)==secondRaster&&sample(behindFrame,38,22)==secondRaster,
            "the back layer exposes the surveyed quad at its independently known photo pixels"))return false;
  if(!evidence.isEmpty()&&!behindFrame.save(evidenceFile(QStringLiteral("calibrated-behind.png"))))return false;
  front->trigger();
  partial->trigger();
  const auto blended=sample(viewport->grabFramebuffer(),38,28);
  if(!check(blended.red()>secondRaster.red()&&blended.red()<inQuad.red()&&blended.blue()>inQuad.blue(),
            "lower front opacity blends the same calibrated pixels with the model"))return false;
  opaque->trigger();
  lock->trigger();
  const auto expectedEye=viewport->sceneCoordinates().localFromGlobal({0,0,0});
  if(!check(lock->isChecked()&&viewport->setSourceCameraView(0)&&
             wait([&]{return photoInkBounds(viewport->grabFramebuffer(),secondRaster).width()>12;})&&
             (eye()-expectedEye).length()<.0001F,
             "the locked overlay holds its verified photo without restoring the previous camera pose"))return false;
  lock->trigger();
  const bool positioned=viewport->setSourceCameraView(0);
  const auto beforeFollow=eye();
  if(!check(!lock->isChecked()&&positioned&&wait([&]{
              return paints(firstRaster)&&(eye()-expectedEye).length()<.0001F;}),
            "unlocked comparison follows the closest calibrated camera after navigation")) {
    const auto actualFrame=viewport->grabFramebuffer();
    const auto actualEye=eye();
    const auto point=sample(actualFrame,20,36);
    qsizetype firstPixels=0,secondPixels=0;
    for(int y=0;y<actualFrame.height();y+=4) for(int x=0;x<actualFrame.width();x+=4) {
      const auto color=actualFrame.pixelColor(x,y);
      firstPixels+=color==firstRaster; secondPixels+=color==secondRaster;
    }
    std::fprintf(stderr,"Comparison witness: lock=%d positioned=%d eye before=[%.9g,%.9g,%.9g]"
        " after=[%.9g,%.9g,%.9g] expected=[%.9g,%.9g,%.9g] sample=[%d,%d,%d]"
        " frame-quarter-samples first=%lld second=%lld\n",
        lock->isChecked(),positioned,beforeFollow.x(),beforeFollow.y(),beforeFollow.z(),
        actualEye.x(),actualEye.y(),actualEye.z(),expectedEye.x(),expectedEye.y(),expectedEye.z(),
        point.red(),point.green(),point.blue(),static_cast<long long>(firstPixels),static_cast<long long>(secondPixels));
    if(!evidence.isEmpty()) (void)actualFrame.save(evidenceFile(QStringLiteral("auto-follow-failed.png")));
    list->setCurrentRow(0);
    const bool manual=wait([&]{return paints(firstRaster);});
    std::fprintf(stderr,"Comparison witness: explicit selection independently finds first raster=%d\n",manual);
    if(!evidence.isEmpty()) (void)viewport->grabFramebuffer().save(evidenceFile(QStringLiteral("manual-first-witness.png")));
    return false;
  }
  if(!evidence.isEmpty()&&!viewport->grabFramebuffer().save(evidenceFile(QStringLiteral("calibrated-auto-follow.png"))))return false;
  const auto beforePhotoChange=navigationState(*viewport);
  list->setCurrentRow(0);
  list->setCurrentRow(1);
  if(!check(wait([&]{return photoInkBounds(viewport->grabFramebuffer(),secondRaster).width()>12;})&&
             navigationState(*viewport)==beforePhotoChange,
             "choosing a verified photo changes the scene overlay without changing the current camera"))return false;
  locate->click();
  if(!check(wait([&]{return paints(secondRaster);}),"Locate Camera still provides the exact registered comparison"))return false;
  const auto rawRef=viewport->cameraPhotoReference(1);
  const auto wrongRaster=readCameraPhoto(rawRef,QSize(64,48),{},QSize(64,47));
  if(!check(wrongRaster.status==CameraPhotoStatus::InvalidCalibration&&wrongRaster.pixels.isNull(),
            "even successfully hashed photo bytes cannot overlay with a different calibrated raster size"))return false;
  registered.fill(Qt::yellow);
  if(!check(registered.save(registeredPath(1))&&wait([&]{return !paints(secondRaster)&&!paints(Qt::yellow);}),
            "replacement pixels invalidate the comparison without replacing the verified photo"))return false;
  const auto beforeClose=navigationState(*viewport);
  overlay->trigger();
  return check(navigationState(*viewport)==beforeClose&&viewport->modelTranslation()==transform&&
                !lock->isChecked(),"closing the overlay preserves the current navigation and model");
}

// Observe only the external OS location request. Photo association, byte
// verification, controls and background completion are the real application.
struct PhotoLocationRequests {
  QMutex mutex;
  QStringList paths;
  QStringList snapshot() {
    const QMutexLocker lock(&mutex);
    return paths;
  }
};

template<class Window>
std::unique_ptr<Window> cameraPhotoWindow(const std::shared_ptr<PhotoLocationRequests> &requests) {
  const std::function<bool(const QString &)> open = [requests](const QString &path) {
    const QMutexLocker lock(&requests->mutex);
    requests->paths.append(path);
    return true;
  };
  if constexpr (std::is_constructible_v<Window, QWidget *, decltype(open)>)
    return std::make_unique<Window>(nullptr, open);
  else
    return std::make_unique<Window>(); // Old product: the visible action is absent.
}

bool completedCheckpointPhotos(const QString &fixtures, const QString &python,
                               const QString &evidence, const QString &backend,
                               bool depthWitness = false, bool noOverlapWitness = false) {
  QTemporaryDir project(QDir(fixtures).filePath(QStringLiteral("cp-XXXXXX")));
  if (!project.isValid()) return false;
  const auto file = project.filePath(QStringLiteral("checkpoint.gsw.json"));
  const QDir root(WorkspaceDocument::projectDataRootForFile(file));
  const auto scene = QStringLiteral("completed-protected-") + backend +
      (depthWitness ? QStringLiteral("-photo-depth")
                    : noOverlapWitness ? QStringLiteral("-photo-no-overlap") : QString());
  const auto dataset = root.filePath(QStringLiteral("data/owned"));
  const auto unrelated = root.filePath(QStringLiteral("data/current"));
  const auto output = root.filePath(QStringLiteral("out/task"));
  const auto outputStep = QDir(output).filePath(QStringLiteral("point_cloud/iteration_10000"));
  const auto group = QStringLiteral("task-") + QString::fromLatin1(
      QCryptographicHash::hash(scene.toUtf8(), QCryptographicHash::Sha256).toHex().left(32));
  const QDir checkpoint(root.filePath(QStringLiteral(".gsw/checkpoints/training/%1/iteration_10000").arg(group)));
  const auto model = checkpoint.filePath(QStringLiteral("point_cloud.ply"));
  const auto internal = QDir(outputStep).filePath(QStringLiteral("point_cloud.ply"));
  const auto name = testPhotoName(1);
  const auto archive = QString::fromUtf8("source/originals/別/原图 写真.png");
  const auto registered = QStringLiteral("images/") + name;
  const QDir images(dataset);
  const QColor archiveInk(207, 43, 141), archiveCorner(33, 182, 88), registeredInk(18, 37, 229);
  const std::array<QColor, 3> depthPhotoInks{
      QColor(239, 17, 206), QColor(13, 221, 233), QColor(244, 126, 25)};
  constexpr int weakSurfaceSplatCount = 24;
  QImage photo(64, 48, QImage::Format_RGB32);
  const auto savePhoto = [&](const QString &absolute, const QColor &ink) {
    photo.fill(ink);
    if (depthWitness && ink == registeredInk) {
      QPainter picker(&photo);
      // Known optical-axis projections at (16,14) and (47,33), not positions
      // derived from NativeViewport or sampled from its current output.
      picker.fillRect(13, 11, 6, 6, depthPhotoInks[0]);
      picker.fillRect(44, 30, 6, 6, depthPhotoInks[1]);
      // (16,35), with independent source geometry given below.
      picker.fillRect(13, 32, 6, 6, depthPhotoInks[2]);
    }
    return QDir().mkpath(QFileInfo(absolute).absolutePath()) && photo.save(absolute);
  };
  // The archived camera image is deliberately much larger than the dock and
  // its separately calibrated raster. Its far corner must stay in view.
  QImage archivePhoto(1800, 1350, QImage::Format_RGB32);
  archivePhoto.fill(archiveInk);
  {
    QPainter painter(&archivePhoto);
    painter.fillRect(1350, 1012, 450, 338, archiveCorner);
  }
  const auto archiveFile = images.filePath(archive);
  QByteArray splats = "ply\nformat ascii 1.0\nelement vertex " +
      QByteArray::number(depthWitness ? 7 + weakSurfaceSplatCount : noOverlapWitness ? 2 : 4) + "\n"
      "property float x\nproperty float y\nproperty float z\n"
      "property float f_dc_0\nproperty float f_dc_1\nproperty float f_dc_2\n"
      "property float opacity\nproperty float scale_0\nproperty float scale_1\n";
  const bool volume = backend == QStringLiteral("3dgs");
  if (volume) splats += "property float scale_2\n";
  splats += "property float rot_0\nproperty float rot_1\nproperty float rot_2\nproperty float rot_3\nend_header\n";
  if (noOverlapWitness) {
    // Two visible weak splats share the central capture ray but occupy
    // different planes. Their sum would meet 20% only if incorrectly pooled.
    for (const auto *position : {"0 .45 4", "0 .45 4.25"}) {
      splats += position;
      splats += " 1.58 -1.72 -1.72 -2 -1.7 -1.7";
      if (volume) splats += " -1.7";
      splats += " 1 0 0 0\n";
    }
  } else {
    for (const auto *position : {"0 0 4", "0.4 0 4", "0 0.4 4", "0 0 4.4"}) {
      splats += position;
      // Give the real splat renderer a color witness independent of the blue
      // registered photo, white/gray grid and pink archived original.
      splats += " 1.4 -1.1 -1.4 2 -3 -3";
      if (volume) splats += " -3";
      splats += " 1 0 0 0\n";
    }
  }
  if (depthWitness) {
    // Camera 1: t=(0,.45,0), right=(0,-1,0), down=(1,0,0),
    // forward=(0,0,1), intrinsics (50,55,32,24). These two independent
    // reference positions project as documented above, but have depths 2.8 and 5.6.
    for (const auto *row : {
        "-0.50909 1.346 2.8 1.58 -1.72 -1.72 6 -2.6 -2.6",
         "0.91636 -1.23 5.6 -1.72 1.58 -1.72 6 -2.6 -2.6",
         // A smaller yellow marker directly behind the near one, on the
         // same capture ray (16,14). Orbit disoccludes it only in the view.
         "-0.8363636 1.922 4.6 1.59 1.55 -1.72 6 -3.25 -3.25"}) {
      splats += row;
      if (volume) splats += " -2.6";
      splats += " 1 0 0 0\n";
    }
    // Center obtains >95% composed opacity from 24 coincident alpha=.119
    // contributors. Ordinary viewing can clearly see this blue patch even
    // though each individual contributor fails a .20 opacity test. Neither
    // the opaque landmark controls nor the hidden yellow marker use it.
    for (int i = 0; i < weakSurfaceSplatCount; ++i) {
      splats += "0.78 1.698 3.9 -1.72 -1.72 1.58 -2 -2.4 -2.4";
      if (volume) splats += " -2.4";
      splats += " 1 0 0 0\n";
    }
  }
  QJsonArray cameras;
  for (int i = 0; i < 2; ++i) {
    cameras.append(QJsonObject{{"id",i},{"img_name",testPhotoName(i)},{"width",64},{"height",48},
        {"fx",50},{"fy",55},{"position",QJsonArray{0,i*.45,0}},
        {"rotation",QJsonArray{QJsonArray{0,1,0},QJsonArray{-1,0,0},QJsonArray{0,0,1}}}});
  }
  const auto outputCameras = QDir(output).filePath(QStringLiteral("cameras.json"));
  if (!check(fixture(dataset) && QDir().mkpath(outputStep) && QDir().mkpath(checkpoint.absolutePath()) &&
             QDir().mkpath(QFileInfo(archiveFile).absolutePath()) && archivePhoto.save(archiveFile) &&
             savePhoto(images.filePath(registered), registeredInk) &&
             savePhoto(images.filePath(QStringLiteral("input/") + name), Qt::yellow) &&
             savePhoto(QDir(unrelated).filePath(archive), Qt::cyan) && write(internal, splats) &&
             QFile::copy(internal, model) && write(outputCameras, QJsonDocument(cameras).toJson()) &&
             QFile::copy(outputCameras, checkpoint.filePath(QStringLiteral("cameras.json"))),
             "build a disposable protected Gaussian result and three distinguishable photo roles")) return false;
  const QJsonObject media{{"kind","image"},{"relativePath",name},{"archivePath",archive},
      {"trainingPath",registered},{"byteSize",QFileInfo(images.filePath(archive)).size()}};
  if (!write(images.filePath(QStringLiteral("source/metadata_manifest.json")),
             QJsonDocument(QJsonObject{{"version",1},{"files",QJsonArray{media}}}).toJson())) return false;
  WorkspaceDocument document;
  QString error;
  if (!check(document.create(root.absolutePath(), &error) && document.setDatasetPath(unrelated, &error) &&
             document.publishGeneratedScene(model, scene, &error) && document.save(file, &error),
             "save the exact protected result while another project dataset is selected")) return false;
  GenerationExperiment owner;
  owner.id = QStringLiteral("checkpoint-owner");
  owner.pipeline = QStringLiteral("training");
  owner.backend = backend;
  owner.status = QStringLiteral("completed");
  owner.datasetPath = dataset;
  owner.outputRoot = output;
  owner.resultPath = model;
  owner.resultSceneId = scene;
  owner.displayName = owner.id;
  owner.createdAt = owner.updatedAt = QDateTime::currentDateTimeUtc();
  owner.parameters = QJsonObject{{"nativeCheckpoint",true},{"posePolicy","solve"},
    {"resultDeliveryOutcome",QJsonObject{{"training_status","done"},{"export_status","failed"},
      {"association_status","ready"},{"iteration",10000},{"internal_model_path",internal},
      {"reason","camera_scale_export_metadata_missing"}}}};
  GenerationHistoryStore history(root.absolutePath());
  if (!check(history.upsert(owner), "record native completion separately from the failed export")) return false;
  const auto before = snapshot(dataset);
  const auto savedModel = snapshot(checkpoint.absolutePath());
  const auto previousPrefix = qgetenv("GAUSSIAN_SPLATTING_CONDA_PREFIX");
  const auto restorePrefix = qScopeGuard([previousPrefix] {
    if (previousPrefix.isNull()) qunsetenv("GAUSSIAN_SPLATTING_CONDA_PREFIX");
    else qputenv("GAUSSIAN_SPLATTING_CONDA_PREFIX",previousPrefix);
  });
  qputenv("GAUSSIAN_SPLATTING_CONDA_PREFIX",QFileInfo(python).absolutePath().toLocal8Bit());

  const auto reopen = [&](bool ambiguous) {
    auto requests = std::make_shared<PhotoLocationRequests>();
    auto holder = cameraPhotoWindow<MainWindow>(requests);
    auto &window = *holder;
    window.resize(1050,730);
    window.show();
    auto *viewport = window.findChild<NativeViewport *>();
    auto *gallery = window.findChild<QAction *>(QStringLiteral("cameraPhotoListAction"));
    auto *list = window.findChild<QListWidget *>(QStringLiteral("cameraPhotosList"));
    auto *pixels = window.findChild<QLabel *>(QStringLiteral("cameraPhotoPixels"));
    auto *dock = window.findChild<QDockWidget *>(QStringLiteral("cameraPhotoDock"));
    auto *photoView = dock ? dock->findChild<QScrollArea *>() : nullptr;
    auto *status = window.findChild<QLabel *>(QStringLiteral("cameraPhotoStatus"));
    auto *original = window.findChild<QPushButton *>(QStringLiteral("cameraPhotoOriginal"));
    auto *locate = window.findChild<QPushButton *>(QStringLiteral("cameraPhotoLocate"));
    auto *location = window.findChild<QToolButton *>(QStringLiteral("cameraPhotoLocation"));
    auto *overlay = window.findChild<QAction *>(QStringLiteral("showCalibratedPhotoAction"));
    auto *opaque = window.findChild<QAction *>(QStringLiteral("calibratedPhotoOpacity100Action"));
    auto *behind = window.findChild<QAction *>(QStringLiteral("calibratedPhotoBehindAction"));
    auto *lock = window.findChild<QAction *>(QStringLiteral("lockCalibratedPhotoAction"));
    if (!check(viewport && gallery && list && pixels && photoView && status && original && locate &&
         overlay && opaque && behind && lock &&
         window.openProjectFile(file) && wait([&]{
           return viewport->cameraCount()==2 && !viewport->displayingProcessingPreview() &&
                  viewport->gaussianRenderingAvailable() && overlay->isEnabled();
         }), "reopened protected completion displays its owned camera poses")) return false;
    if (!list->isVisible()) gallery->trigger();
    const auto select = [&](const QString &requested) {
      const auto matches = list->findItems(requested,Qt::MatchExactly);
      if (matches.size()!=1) return false;
      list->setCurrentItem(matches[0]);
      return true;
    };
    if (!check(wait([&]{return list->isVisible() && select(name);}),
               "select the completed checkpoint camera by its full relative name")) return false;
    const auto originalPixels = [&] {
      return original->isEnabled() && !pixels->pixmap().isNull() &&
          pixels->pixmap().toImage().pixelColor(0,0)==archiveInk;
    };
    if (depthWitness || noOverlapWitness) {
      auto *front = window.findChild<QAction *>(QStringLiteral("calibratedPhotoFrontAction"));
      if (!check(front && wait(originalPixels), "depth witness has an actual linked photo")) return false;
      window.resize(1360, 730);
      // Dock/layout negotiation may otherwise resize the backing framebuffer
      // between the two captures, invalidating raw pixel comparisons.
      viewport->setFixedSize(880, 494);
      if (!check(wait([&]{return viewport->size() == QSize(880,494);}),
                 "photo registration witness owns a fixed comparison canvas")) return false;
      viewport->setShowCameras(false);
      viewport->setShowObservationTrackball(false);
      viewport->setEditToolsLocked(true);
      locate->click();
      front->trigger();
      opaque->trigger();
      const auto drag = [&](Qt::MouseButton button, const QPointF &shift) {
        const QPointF start = viewport->rect().center(), target = start + shift;
        const auto send = [&](QEvent::Type type, const QPointF &p, Qt::MouseButton pressed,
                              Qt::MouseButtons held) {
          QMouseEvent event(type,p,viewport->mapToGlobal(p.toPoint()),pressed,held,Qt::NoModifier);
          QApplication::sendEvent(viewport,&event);
        };
        send(QEvent::MouseButtonPress,start,button,button);
        send(QEvent::MouseMove,target,Qt::NoButton,button);
        send(QEvent::MouseButtonRelease,target,button,Qt::NoButton);
      };
      if (noOverlapWitness) {
        const auto source = navigationState(*viewport);
        overlay->setChecked(true);
        if (!check(wait([&]{return photoInkBounds(viewport->grabFramebuffer(),registeredInk).width()>200;}),
                    "the exact capture eye shows the verified full photo without a surface")) return false;
        overlay->setChecked(false);
        drag(Qt::LeftButton, QPointF(83,11));
        const auto offAxis = navigationState(*viewport);
        const QImage modelOnly = viewport->grabFramebuffer();
        // Real orbit translates this tiny fixture to the left; don't assert
        // that its model stays centered. Inspect a wide band clear of the
        // top status badge and separate right-side preview.
        const QRect modelArea(8,96,modelOnly.width()*2/3-8,modelOnly.height()-156);
        int redModel = 0, broadRedRows = 0;
        for (int y=modelArea.top(); y<=modelArea.bottom(); y+=2) {
          int row = 0;
          for (int x=modelArea.left(); x<=modelArea.right(); x+=2) {
            const auto c = modelOnly.pixelColor(x,y);
            row += c.red()>c.green()+18 && c.red()>c.blue()+18;
          }
          redModel += row;
          broadRedRows += row >= 8; // Exclude a solitary thin red grid axis.
        }
        overlay->setChecked(true);
        QImage comparison;
        const bool sideOnly = wait([&] {
          comparison = viewport->grabFramebuffer();
          if (comparison.isNull() || comparison.size()!=modelOnly.size()) return false;
          const QRect blue = photoInkBounds(comparison,registeredInk);
          return blue.width()>70 && blue.left()>comparison.width()*2/3 &&
              blue.top()>comparison.height()*3/5 && blue.bottom()<comparison.height();
        });
        if (!evidence.isEmpty() && (!comparison.save(QDir(evidence).filePath(
                QStringLiteral("photo-registration-%1-no-overlap-preview.png").arg(backend))) ||
            !modelOnly.save(QDir(evidence).filePath(
                QStringLiteral("photo-registration-%1-no-overlap-model.png").arg(backend))))) return false;
        const bool unchangedModel = !comparison.isNull() && modelOnly.copy(modelArea)==comparison.copy(modelArea);
        std::fprintf(stderr,"PHOTO_NO_OVERLAP_EVIDENCE %s red=%d broadRows=%d previewOnly=%d unchanged=%d\n",
                     qPrintable(backend), redModel, broadRedRows, sideOnly, unchangedModel);
        const bool safe = check(source != offAxis && navigationState(*viewport) == offAxis &&
            sideOnly && redModel>40 && broadRedRows>=8 && unchangedModel,
            "unrelated weak layers leave the model intact and show the photo only in a separate preview");
        if (safe) std::fprintf(stderr,"PHOTO_NO_OVERLAP %s\n",qPrintable(backend));
        if (safe && volume) {
          const auto previousLanguage = AppLanguage::current();
          const auto restoreLanguage = qScopeGuard([&] { (void)AppLanguage::apply(previousLanguage,false); });
          const std::array<const char *,3> fragments{"没有重合时仅在一旁预览", "show a separate preview", "別枠でプレビュー"};
          const std::array<QString,3> locales{QStringLiteral("zh_CN"),QStringLiteral("en_US"),QStringLiteral("ja_JP")};
          for (size_t i=0;i<locales.size();++i) {
            if (!check(AppLanguage::apply(locales[i],false) &&
                overlay->toolTip().contains(QString::fromUtf8(fragments[i])) &&
                navigationState(*viewport)==offAxis,
                "photo guidance updates immediately in each locale without moving the view")) return false;
            if (!evidence.isEmpty() && !viewport->grabFramebuffer().save(QDir(evidence).filePath(
                QStringLiteral("photo-no-overlap-%1.png").arg(locales[i])))) return false;
          }
        }
        return safe;
      }
      const auto modelMarkers = [](const QImage &frame) {
        std::array<QRect, 4> boxes;
        for (int y=2; y<frame.height()-2; y+=2) {
          for (int x=2; x<frame.width()-2; x+=2) {
            const auto c=frame.pixelColor(x,y);
            if (c.red()>170 && c.green()<32 && c.blue()<28) boxes[0]|=QRect(x,y,1,1);
            if (c.green()>170 && c.red()<32 && c.blue()<28) boxes[1]|=QRect(x,y,1,1);
            if (c.red()>175 && c.green()>175 && c.blue()<28) boxes[2]|=QRect(x,y,1,1);
            if (c.blue()>170 && c.red()<38 && c.green()<38) boxes[3]|=QRect(x,y,1,1);
          }
        }
        return boxes;
      };
      const auto compareDepths = [&](const QString &view, const char *assertion) {
        const auto state = navigationState(*viewport);
        const QImage modelFrame = viewport->grabFramebuffer();
        const auto modelBoxes = modelMarkers(modelFrame);
        front->trigger();
        overlay->setChecked(true);
        QImage photoFrame;
        std::array<QRect, 3> photoBoxes;
        const bool visible = wait([&] {
          photoFrame = viewport->grabFramebuffer();
          photoBoxes = {photoInkBounds(photoFrame, depthPhotoInks[0]),
                        photoInkBounds(photoFrame, depthPhotoInks[1]),
                        photoInkBounds(photoFrame, depthPhotoInks[2])};
          return photoBoxes[0].width() > 4 && photoBoxes[1].width() > 4;
        });
        if (!evidence.isEmpty()) {
          const auto tag = QStringLiteral("photo-registration-%1-%2").arg(backend, view);
          if (!modelFrame.save(QDir(evidence).filePath(tag + "-model.png")) ||
              !photoFrame.save(QDir(evidence).filePath(tag + "-overlay.png"))) return false;
        }
        const auto delta = [&](int index) {
          const auto diff = modelBoxes[index].center() - photoBoxes[index].center();
          return std::hypot(double(diff.x()), double(diff.y()));
        };
        std::fprintf(stderr,
                     "PHOTO_REGISTRATION %s %s near=%.2f far=%.2f model=%dx%d image=%dx%d markers=%dx%d\n",
                     qPrintable(backend), qPrintable(view), delta(0), delta(1),
                     modelFrame.width(), modelFrame.height(),
                     photoFrame.width(), photoFrame.height(), photoBoxes[0].width(), photoBoxes[1].width());
        const bool registration =
            check(navigationState(*viewport) == state && visible && modelFrame.size() == photoFrame.size() &&
                  modelBoxes[0].width()>4 && modelBoxes[1].width()>4,
                  "front at 100% and visible photo/model landmarks at an unchanged view") &&
            check(delta(0) <= 8. && delta(1) <= 8., assertion);
        const auto weakDelta = modelBoxes[3].center() - photoBoxes[2].center();
        const double weakError = std::hypot(double(weakDelta.x()), double(weakDelta.y()));
        std::fprintf(stderr, "PHOTO_COMPOSED_SUPPORT %s %s model=%dx%d photo=%dx%d error=%.2f\n",
                     qPrintable(backend), qPrintable(view), modelBoxes[3].width(), modelBoxes[3].height(),
                     photoBoxes[2].width(), photoBoxes[2].height(), weakError);
        bool layers = true;
        if (registration && view == QStringLiteral("orbit")) {
          // The source cannot see the yellow center, although it is visible
          // in this orbit. Foreground projection must not recolor it.
          const auto yellow = modelBoxes[2].center();
          layers = check(modelBoxes[2].width()>4 &&
                         modelFrame.pixelColor(yellow) == photoFrame.pixelColor(yellow),
                         "visible but source-occluded marker remains its original color");
          behind->trigger();
          const auto behindFrame = viewport->grabFramebuffer();
          const auto nearColor = behindFrame.pixelColor(modelBoxes[0].center());
          const auto farColor = behindFrame.pixelColor(modelBoxes[1].center());
          layers = check(navigationState(*viewport) == state && nearColor.red()>170 &&
                         nearColor.blue()<55 && farColor.green()>170 && farColor.blue()<55,
                         "behind compositing keeps both real landmark colors in front") && layers;
          if (layers) std::fprintf(stderr, "PHOTO_DEPTH_OCCLUSION %s\n", qPrintable(backend));
          if (!evidence.isEmpty() && !behindFrame.save(QDir(evidence).filePath(
                  QStringLiteral("photo-registration-%1-orbit-behind.png").arg(backend)))) layers = false;
        }
        overlay->setChecked(false);
        return registration && layers &&
            check(modelBoxes[3].width() > 6, "the layered weak-splat patch is visible in the ordinary model") &&
            check(photoBoxes[2].width() > 4 && weakError <= 8.,
                  "registered photo visibly covers the same composed splat surface without moving the view") &&
            check(photoBoxes[2].width()*2 >= modelBoxes[3].width() &&
                  photoBoxes[2].height()*2 >= modelBoxes[3].height(),
                  "composed coverage contains an area, not just a token landmark");
      };
      if (!compareDepths(QStringLiteral("source"),
              "landmarks at two different depths agree at the explicit source camera")) return false;
      const auto before = navigationState(*viewport);
      drag(Qt::LeftButton, QPointF(105,18));
      if (!check(navigationState(*viewport) != before, "use an actual off-axis mouse orbit") ||
          !compareDepths(QStringLiteral("orbit"),
              "PHOTO_DEPTH_REGISTRATION: both landmarks stay on the same objects after orbit")) return false;
      const auto orbit = navigationState(*viewport);
      drag(Qt::MiddleButton, QPointF(12,9));
      const auto panned = navigationState(*viewport);
      const QPoint center = viewport->rect().center();
      QWheelEvent zoom(center,viewport->mapToGlobal(center),{},QPoint(0,-120),Qt::NoButton,
                       Qt::NoModifier,Qt::NoScrollPhase,false);
      QApplication::sendEvent(viewport,&zoom);
      return check(panned != orbit && navigationState(*viewport) != panned, "photo comparison permits pan and zoom") &&
          compareDepths(QStringLiteral("pan-zoom"),
              "landmarks and composed photo coverage stay aligned through pan and zoom");
    }
    const auto fittedOriginal = [&] {
      if (!originalPixels() || photoView->horizontalScrollBar()->maximum() != 0 ||
          photoView->verticalScrollBar()->maximum() != 0)
        return false;
      const QImage frame = photoView->viewport()->grab().toImage();
      if (frame.isNull()) return false;
      // Inspect the actual visible frame, not the pixmap's uncropped bytes.
      const QSizeF fit = QSizeF(4, 3).scaled(QSizeF(frame.size()), Qt::KeepAspectRatio);
      const auto colorAt = [&](double x, double y) {
        return frame.pixelColor(qRound((frame.width() - fit.width()) / 2 + fit.width() * x),
                                qRound((frame.height() - fit.height()) / 2 + fit.height() * y));
      };
      const auto near = [](const QColor &actual, const QColor &expected) {
        return std::abs(actual.red()-expected.red()) <= 4 &&
               std::abs(actual.green()-expected.green()) <= 4 &&
               std::abs(actual.blue()-expected.blue()) <= 4;
      };
      return near(colorAt(.12,.12), archiveInk) && near(colorAt(.88,.12), archiveInk) &&
             near(colorAt(.12,.88), archiveInk) && near(colorAt(.88,.88), archiveCorner);
    };
    const auto overlayPixels = [&] {
      const auto frame = viewport->grabFramebuffer();
      if (frame.isNull()) return false;
      const double imageWidth = frame.height() * 64. / 48.;
      int count=0, total=0;
      for (int v=7;v<43;v+=2) for (int u=7;u<59;u+=2) {
        const QPoint p(int((frame.width()-imageWidth)/2+imageWidth*u/64.),int(frame.height()*v/48.));
        const auto c=frame.valid(p)?frame.pixelColor(p):QColor();
        count += c.isValid() && std::abs(c.red()-registeredInk.red())<=2 &&
                 std::abs(c.green()-registeredInk.green())<=2 &&
                 std::abs(c.blue()-registeredInk.blue())<=2;
        ++total;
      }
      return count*4>=total*3;
    };
    const auto unlinked = [&] {
      QElapsedTimer stable; stable.start();
      return wait([&] {
        if (original->isEnabled() || (location && location->isEnabled()) || !pixels->pixmap().isNull() ||
            status->text()!=cameraPhotoStatusText(CameraPhotoStatus::Unlinked) || overlayPixels()) {
          stable.restart();
          return false;
        }
        return stable.elapsed()>=400;
      });
    };
    if (ambiguous) {
      opaque->trigger();
      overlay->setChecked(true);
      return check(unlinked(), "competing protected completion leaves photos unlinked");
    }
    if (!check(wait(originalPixels), "completed checkpoint opens its verified archived original")) return false;
    original->click();
    if (!check(wait(originalPixels), "View Original reads the archive, not input, registered or current-project pixels")) return false;
    const bool fits = wait(fittedOriginal);
    const QSize shown = photoView->viewport()->size();
    const QSize raw = pixels->pixmap().size();
    std::fprintf(stderr, "ORIGINAL_PHOTO_DOCK %s pane=%dx%d decoded=%dx%d scroll_x=%d scroll_y=%d\n",
                 qPrintable(backend), shown.width(), shown.height(), raw.width(), raw.height(),
                 photoView->horizontalScrollBar()->maximum(), photoView->verticalScrollBar()->maximum());
    if (!evidence.isEmpty() && !photoView->grab().save(QDir(evidence).filePath(
            QStringLiteral("completed-checkpoint-%1-original-fit.png").arg(backend)))) return false;
    if (!check(fits, "View Original fits the entire archive in the dock without scrollbars")) return false;
    const QSize windowSize = window.size();
    window.resize(windowSize.width(), windowSize.height() - 140);
    if (!check(wait([&]{return photoView->viewport()->height() < shown.height() && fittedOriginal();}),
               "resizing the dock refits the same original without scrollbars")) return false;
    if (!evidence.isEmpty() && !photoView->grab().save(QDir(evidence).filePath(
            QStringLiteral("completed-checkpoint-%1-original-refit.png").arg(backend)))) return false;
    window.resize(windowSize);
    if (!check(location && location->isVisible() && location->isEnabled() && !location->toolTip().isEmpty(),
               "the verified camera photo has an enabled file location action")) return false;
    const auto sourcePixmap = pixels->pixmap().cacheKey();
    const auto target = viewport->viewTarget();
    const auto angles = viewport->viewOrbitAngles();
    const auto row = list->currentRow();
    location->click();
    if (!check(wait([&]{return location->isEnabled() && requests->snapshot()==QStringList{archiveFile};}) &&
               pixels->pixmap().cacheKey()==sourcePixmap && viewport->viewTarget()==target &&
               viewport->viewOrbitAngles()==angles && list->currentRow()==row,
               "file location requests the exact verified archive without changing the preview or camera")) return false;
    if (!evidence.isEmpty() && !dock->grab().save(QDir(evidence).filePath(
          QStringLiteral("completed-checkpoint-%1-file-location.png").arg(backend)))) return false;
    if (!evidence.isEmpty() && !pixels->pixmap().save(QDir(evidence).filePath(
            QStringLiteral("completed-checkpoint-%1-original.png").arg(backend)))) return false;
    // Explicitly enter the capture view when testing fixed-raster pixel
    // correspondence; the overlay itself must never select this viewpoint.
    window.resize(1360,730);
    locate->click();
    const auto recordedView=navigationState(*viewport);
    opaque->trigger();
    overlay->setChecked(true);
    if (!check(wait([&]{return overlayPixels() && originalPixels();}),
               "completed checkpoint overlays the distinct registered picture after reopen")) return false;
    if (!check(navigationState(*viewport)==recordedView,
               "projecting a photo does not change the explicitly located camera")) return false;
    if (!evidence.isEmpty() && !viewport->grabFramebuffer().save(QDir(evidence).filePath(
            QStringLiteral("completed-checkpoint-%1-overlay.png").arg(backend)))) return false;
    behind->trigger();
    lock->trigger();
    viewport->setShowCameras(false);
    viewport->setEditToolsLocked(true);
    viewport->setZoomToCursorEnabled(false);
    const auto renderedSplat = [](const QImage &frame) {
      const auto orange = [&](int x, int y) {
        const auto c=frame.pixelColor(x,y);
        return c.red()>75 && c.red()>c.green()+28 && c.red()>c.blue()+18;
      };
      int pixels=0;
      for(int y=frame.height()/6+3;y<frame.height()*5/6-3;y+=3)
        for(int x=frame.width()/6+3;x<frame.width()*5/6-3;x+=3)
          if(orange(x,y)&&orange(x+3,y)&&orange(x,y+3)) ++pixels;
      return pixels>=6;
    };
    const auto projectedBlue = [](const QImage &frame) {
      QRect bounds;
      // Away from capture, the rear photo is visible through translucent
      // splats, not as an opaque calibrated rectangle behind empty space.
      for (int y=frame.height()/6; y<frame.height()*5/6; y+=2) {
        for (int x=frame.width()/6; x<frame.width()*5/6; x+=2) {
          const auto c=frame.pixelColor(x,y);
          if(c.blue()>145 && c.blue()>c.red()+65 && c.blue()>c.green()+65)
            bounds |= QRect(x,y,1,1);
        }
      }
      return bounds;
    };
    const auto visiblePhotoAndModel=[&]{
      const auto frame=viewport->grabFramebuffer();
      return projectedBlue(frame).width()>12 && renderedSplat(frame);
    };
    const auto drag = [&](const QPointF &delta, Qt::KeyboardModifiers modifiers) {
      const QPointF start=viewport->rect().center();
      const auto send=[&](QEvent::Type type,const QPointF &p,Qt::MouseButton button,Qt::MouseButtons held) {
        QMouseEvent event(type,p,viewport->mapToGlobal(p.toPoint()),button,held,modifiers);
        QApplication::sendEvent(viewport,&event);
      };
      send(QEvent::MouseButtonPress,start,Qt::LeftButton,Qt::LeftButton);
      send(QEvent::MouseMove,start+delta,Qt::NoButton,Qt::LeftButton);
      const bool during=visiblePhotoAndModel();
      send(QEvent::MouseButtonRelease,start+delta,Qt::LeftButton,Qt::NoButton);
      return during;
    };
    const auto remains = [&](const auto &state) {
      QElapsedTimer timer;
      timer.start();
      return wait([&]{return navigationState(*viewport)!=state||timer.elapsed()>=320;}) &&
          navigationState(*viewport)==state && visiblePhotoAndModel();
    };
    if(!check(wait(visiblePhotoAndModel),"behind overlay exposes the geometry of this reopened Gaussian backend"))
      return false;
    const auto beforeZoom=navigationState(*viewport);
    const auto wide=projectedBlue(viewport->grabFramebuffer());
    const QPoint point=viewport->rect().center();
    QWheelEvent wheel(point,viewport->mapToGlobal(point),{},QPoint(0,-120),Qt::NoButton,
                      Qt::NoModifier,Qt::NoScrollPhase,false);
    QApplication::sendEvent(viewport,&wheel);
    const auto afterZoom=navigationState(*viewport);
    const auto narrow=projectedBlue(viewport->grabFramebuffer());
    if(!check(afterZoom!=beforeZoom&&remains(afterZoom)&&narrow.width()<wide.width(),
              "zoom changes the projected photo footprint without snapping or hiding the Gaussian model")) return false;
    const bool panning=drag(QPointF(18,5),Qt::ControlModifier);
    const auto afterPan=navigationState(*viewport);
    const auto shifted=projectedBlue(viewport->grabFramebuffer());
    if(!check(panning&&afterPan!=afterZoom&&remains(afterPan)&&shifted.center()!=narrow.center(),
              "pan repositions the projected photo and keeps the Gaussian model visible")) return false;
    const bool orbiting=drag(QPointF(14,10),Qt::NoModifier);
    const auto afterOrbit=navigationState(*viewport);
    if(!check(orbiting&&afterOrbit!=afterPan&&remains(afterOrbit),
              "orbit does not snap the camera or drop the projected photo and Gaussian model")) return false;
    if (!evidence.isEmpty() && !viewport->grabFramebuffer().save(QDir(evidence).filePath(
            QStringLiteral("completed-checkpoint-%1-overlay-orbit.png").arg(backend)))) return false;
    lock->trigger();
    const auto beforeUnlinked=navigationState(*viewport);
    if (!check(select(testPhotoName(0)) && unlinked(),
               "same-basename camera without an owning import record cannot borrow old original or overlay")) return false;
    if (!check(navigationState(*viewport)==beforeUnlinked&&renderedSplat(viewport->grabFramebuffer()),
               "selecting an unlinked camera does not move the view or hide the Gaussian model")) return false;
    overlay->setChecked(false);
    if (!check(select(name) && wait([&]{return originalPixels() && location->isEnabled();}),
               "reselect the exact original to observe file replacement")) return false;
    QFile originalFile(archiveFile), replacement(images.filePath(registered));
    if (!originalFile.open(QIODevice::ReadOnly) || !replacement.open(QIODevice::ReadOnly)) return false;
    const QByteArray originalBytes = originalFile.readAll();
    const QByteArray replacementBytes = replacement.readAll();
    originalFile.close();
    replacement.close();
    if (originalBytes.isEmpty() || replacementBytes.isEmpty() || originalBytes==replacementBytes) return false;
    const auto restoreArchive = qScopeGuard([&] { (void)write(archiveFile, originalBytes); });
    if (!write(archiveFile, replacementBytes)) return false;
    location->click();
    if (!check(wait([&] {
          return !location->isEnabled() &&
                 status->text().contains(cameraPhotoStatusText(CameraPhotoStatus::Changed));
        }) && requests->snapshot()==QStringList{archiveFile},
        "a changed original cannot dispatch a file location request")) return false;
    std::fprintf(stderr,"Reconstruction review PASS: completed protected %s original and registered pixels after reopen\n",
                 qPrintable(backend));
    std::fflush(stderr);
    return true;
  };
  if (!reopen(false)) return false;
  if (volume && !depthWitness && !noOverlapWitness) {
    auto duplicate = owner;
    duplicate.id = QStringLiteral("competing-checkpoint-owner");
    if (!check(history.upsert(duplicate),"record a competing terminal owner for the same result") ||
        !reopen(true)) return false;
  }
  return check(!before.isEmpty() && snapshot(dataset)==before && snapshot(checkpoint.absolutePath())==savedModel,
               "reopened checkpoint photo review leaves its source images and model bytes unchanged");
}
}
bool runReconstructionReviewSmokeTest(const QString &python,const QString &backend) {
  const auto fixtureRoot=qEnvironmentVariable("GSW_RECONSTRUCTION_REVIEW_ROOT",QDir(backend).filePath(QStringLiteral(".tmp/reconstruction-review-fixtures")));
  if(!QDir().mkpath(fixtureRoot))return false;
  if(!cameraCardScaleWitness(fixtureRoot))return false;
  if(!denseCameraOverviewWitness(fixtureRoot))return false;
  QTemporaryDir temp(QDir(fixtureRoot).filePath(QStringLiteral("source-XXXXXX")));if(!temp.isValid()||!fixture(temp.path()))return false;
  const auto before=snapshot(temp.path());
  ReconstructionReviewDialog dialog(temp.path(),python,backend,QProcessEnvironment::systemEnvironment());dialog.show();
  if(!check(wait([&]{return !dialog.busy()&&dialog.report().value(QStringLiteral("ready")).toBool();}),"real read-only process returns a report"))return false;
  const auto report=dialog.report();
  NativeViewport unrelated;unrelated.resize(400,300);unrelated.setScene(QDir(temp.path()).filePath(QStringLiteral("owned-main.ply")),3);unrelated.show();
  if(!check(wait([&]{return unrelated.renderedPointCount()==3;}),"independent main-model fixture loads actual geometry"))return false;
  unrelated.selectModel();unrelated.setModelTranslation(QVector3D(2,3,4));const auto mainPath=unrelated.scenePath();const auto mainIds=unrelated.selectedSceneIds();const auto mainTarget=unrelated.viewTarget();
  if(!check(!unrelated.setReconstructionReviewData(report)&&unrelated.scenePath()==mainPath&&unrelated.selectedSceneIds()==mainIds&&unrelated.modelTranslation()==QVector3D(2,3,4)&&unrelated.viewTarget()==mainTarget,"review data cannot repurpose an existing model viewport or change model state"))return false;
  unrelated.close();
  if(!check(report.value(QStringLiteral("originalCount")).toInt()==9&&report.value(QStringLiteral("registeredCount")).toInt()==2&&report.value(QStringLiteral("unregisteredCount")).toInt()==7&&report.value(QStringLiteral("trainingCount")).toInt()==2,"nine originals, two registered, seven unregistered and two training images remain separate"))return false;
  auto *table=dialog.findChild<QTableView*>(QStringLiteral("reviewImages"));auto *filter=dialog.findChild<QComboBox*>(QStringLiteral("reviewFilter"));auto *groups=dialog.findChild<QComboBox*>(QStringLiteral("reviewGroups"));
  auto *locate=dialog.findChild<QPushButton*>(QStringLiteral("reviewLocateCamera"));auto *restore=dialog.findChild<QPushButton*>(QStringLiteral("reviewRestoreView"));auto *photo=dialog.findChild<QPushButton*>(QStringLiteral("reviewOpenPhoto"));auto *thumb=dialog.findChild<QLabel*>(QStringLiteral("reviewThumbnail"));auto *viewport=dialog.findChild<NativeViewport*>(QStringLiteral("reviewSparseViewport"));
  if(!table||!filter||!groups||!locate||!restore||!photo||!thumb||!viewport)return false;
  if(!check(filter->findData(QStringLiteral("unregistered"))>=0&&groups->findData(QStringLiteral("distorted/sparse/1"))>=0,"filters and components retain exact string user-data identities"))return false;
  filter->setCurrentIndex(filter->findData(QStringLiteral("unregistered")));
  if(!check(table->model()->rowCount()==7,"actual filter exposes all seven unregistered originals"))return false;
  table->setCurrentIndex(table->model()->index(0,0));table->selectRow(0);
  const auto originalTarget=viewport->viewTarget();
  if(!check(!viewport->setSourceCameraView(0)&&viewport->viewTarget()==originalTarget,"the generic first-camera shortcut cannot bypass review-row identity checks"))return false;
  if(!check(!locate->isEnabled()&&photo->isEnabled()&&wait([&]{return !thumb->pixmap().isNull();}),"unregistered original previews without a camera pose"))return false;
  if(!check(thumb->pixmap().toImage().pixelColor(0,0)==QColor(64,140,180),"thumbnail reads the selected third original's independent color, not the prepared subset"))return false;
  bool originalOpened=false;QTimer photoCloser;photoCloser.setInterval(10);QObject::connect(&photoCloser,&QTimer::timeout,&dialog,[&]{auto *viewer=dialog.findChild<QDialog*>(QStringLiteral("reviewOriginalImageDialog"));if(!viewer)return;const auto *image=viewer->findChild<QLabel*>(QStringLiteral("reviewOriginalImagePixels"));originalOpened=image&&!image->pixmap().isNull()&&image->pixmap().toImage().pixelColor(0,0)==QColor(64,140,180)&&viewer->property("reviewOriginalPath")==QString::fromUtf8("input/写真/frame2.png");viewer->reject();photoCloser.stop();});photoCloser.start();photo->click();
  if(!check(wait([&]{return originalOpened;}),"View Original opens the actual selected original in an owned native image window"))return false;photoCloser.stop();
  QMetaObject::invokeMethod(table,"doubleClicked",Qt::DirectConnection,Q_ARG(QModelIndex,table->model()->index(0,0)));
  if(!check(viewport->viewTarget()==originalTarget,"double click on an unregistered image cannot move the camera"))return false;
  filter->setCurrentIndex(filter->findData(QStringLiteral("registered")));table->setCurrentIndex(table->model()->index(0,0));table->selectRow(0);
  if(!check(locate->isEnabled()&&wait([&]{return viewport->renderedPointCount()==31;}),"registered row has a pose and real sparse geometry is displayed"))return false;
  viewport->setAxisView(NavigationAxis::PositiveZ);
  // Switching to orthographic is immediate; the snap animation is not.
  // Compare real frames only once the independently known +Z axis is reached.
  if(!check(wait([&]{
    return viewport->orthographicProjection()&&
      (orbitFrame(viewport->viewOrbitAngles()).cameraOffsetDirection-QVector3D(0,0,1)).length()<.0002F;
  }),"orthographic view has reached the +Z axis before capturing camera pixels"))return false;
  viewport->setShowCameras(false);
  const QImage cardsOff=viewport->grabFramebuffer();
  viewport->setShowCameras(true);
  const QImage cardsOn=viewport->grabFramebuffer();
  if(!check(!cardsOff.isNull()&&cardsOff.size()==cardsOn.size(),"real viewport captures the same orthographic comparison"))return false;
  const auto overlayEvidence=qEnvironmentVariable("GSW_SMOKE_OUTPUT_DIR");
  if(!overlayEvidence.isEmpty()&&(!QDir().mkpath(overlayEvidence)||
     !cardsOff.save(QDir(overlayEvidence).filePath(QStringLiteral("camera-overlay-off.png")))||
     !cardsOn.save(QDir(overlayEvidence).filePath(QStringLiteral("camera-overlay-on.png")))))return false;
  int blue=0,green=0;
  for(int y=cardsOn.height()/4;y<cardsOn.height()*3/4;++y)for(int x=cardsOn.width()/6;x<cardsOn.width()*5/6;++x){
    const QColor a=cardsOn.pixelColor(x,y),b=cardsOff.pixelColor(x,y);
    if(std::abs(a.red()-b.red())+std::abs(a.green()-b.green())+std::abs(a.blue()-b.blue())<30)continue;
    blue+=a.blue()-a.red()>28&&a.blue()-a.green()>14;
    green+=a.green()-a.red()>35&&a.green()-a.blue()>18;
  }
  std::fprintf(stderr,"Reconstruction review camera overlay pixels: blue=%d green=%d\n",blue,green);
  if(!check(blue>=24&&green==0,"default camera overlay shows blue cards without green diagnostic rays"))return false;
  auto *showPhotos=dialog.findChild<QCheckBox*>(QStringLiteral("reviewShowCameraPhotos"));
  if(!check(showPhotos&&showPhotos->isEnabled()&&!showPhotos->isChecked(),"corresponding photos have an independent initially-off control"))return false;
  showPhotos->click();
  const auto coloredPhotoPixels=[&]{
    const QImage image=viewport->grabFramebuffer();
    bool left=false,right=false;
    for(int y=image.height()/4;y<image.height()*3/4;++y)for(int x=image.width()/6;x<image.width()*5/6;++x) {
      const auto px=image.pixelColor(x,y);
      left|=px==QColor(30,140,180);right|=px==QColor(230,140,180);
    }
    return left&&right;
  };
  if(!check(wait(coloredPhotoPixels),"same basename in two folders renders both independently verified photo colors"))return false;
  const auto thumbFrame=viewport->grabFramebuffer();
  const auto evidencePath=qEnvironmentVariable("GSW_SMOKE_OUTPUT_DIR");
  if(!evidencePath.isEmpty()&&(!QDir().mkpath(evidencePath)||
      !thumbFrame.save(QDir(evidencePath).filePath(QStringLiteral("camera-photos-on.png")))))return false;
  QPointF secondCenter;
  int secondPixels=0;
  for(int y=thumbFrame.height()/4;y<thumbFrame.height()*3/4;++y)for(int x=thumbFrame.width()/6;x<thumbFrame.width()*5/6;++x)
    if(thumbFrame.pixelColor(x,y)==QColor(230,140,180)){secondCenter+=QPointF(x,y);++secondPixels;}
  if(!check(secondPixels>=12,"second photo has a visible pickable interior"))return false;
  secondCenter /= secondPixels;
  secondCenter=QPointF(secondCenter.x()*viewport->width()/thumbFrame.width(),
                       secondCenter.y()*viewport->height()/thumbFrame.height());
  const auto sendPhotoMouse=[&](QEvent::Type type,Qt::MouseButtons buttons){
    QMouseEvent event(type,secondCenter,viewport->mapToGlobal(secondCenter.toPoint()),
                      Qt::LeftButton,buttons,Qt::NoModifier);
    QApplication::sendEvent(viewport,&event);
  };
  const auto beforeCardClick=viewport->viewTarget();
  sendPhotoMouse(QEvent::MouseButtonPress,Qt::LeftButton);
  sendPhotoMouse(QEvent::MouseButtonRelease,Qt::NoButton);
  const auto chosen=table->currentIndex().siblingAtColumn(0).data(Qt::UserRole).toJsonObject();
  if(!check(chosen.value(QStringLiteral("name"))==QJsonValue(testPhotoName(1))&&
            viewport->viewTarget()==beforeCardClick,"clicking the painted second card selects its exact photo without orbiting"))return false;
  bool cardOriginalOpened=false;
  QTimer cardPhotoCloser;cardPhotoCloser.setInterval(10);
  QObject::connect(&cardPhotoCloser,&QTimer::timeout,&dialog,[&]{
    auto *viewer=dialog.findChild<QDialog*>(QStringLiteral("reviewOriginalImageDialog"));if(!viewer)return;
    auto *label=viewer->findChild<QLabel*>(QStringLiteral("reviewOriginalImagePixels"));
    cardOriginalOpened=label&&!label->pixmap().isNull()&&label->pixmap().toImage().pixelColor(0,0)==QColor(230,140,180)&&
        viewer->property("reviewOriginalPath").toString()==QStringLiteral("input/")+testPhotoName(1);
    viewer->reject();cardPhotoCloser.stop();
  });
  cardPhotoCloser.start();
  sendPhotoMouse(QEvent::MouseButtonDblClick,Qt::LeftButton);
  sendPhotoMouse(QEvent::MouseButtonRelease,Qt::NoButton);
  if(!check(wait([&]{return cardOriginalOpened;}),"double clicking the card opens the same real photo, not its same-name neighbor"))return false;
  cardPhotoCloser.stop();
  showPhotos->click();
  table->setCurrentIndex(table->model()->index(0,0));table->selectRow(0);
  const auto target=viewport->viewTarget();const auto distance=viewport->viewDistance();const auto angles=viewport->viewOrbitAngles();const auto orthographic=viewport->orthographicProjection();
  locate->click();if(!check(wait([&]{return !dialog.busy()&&!viewport->orthographicProjection();}),"locate independently revalidates report identity before native navigation"))return false;
  const auto frame=orbitFrame(viewport->viewOrbitAngles());const auto center=viewport->viewTarget()+frame.cameraOffsetDirection*viewport->viewDistance();
  const auto wanted=viewport->sceneCoordinates().localFromGlobal({0,0,0});
  // COLMAP stores world-to-camera q, not camera-to-world q. Here R_w2c is
  // [[0,-1,0],[1,0,0],[0,0,1]], so R_c2w=transpose(R_w2c), and image-up
  // is -column_Y(R_c2w)=(-1,0,0). This expectation is independent of the loader.
  const QVector3D wantedUp(-1,0,0);const float centerError=(center-wanted).length(),forwardError=(-frame.cameraOffsetDirection-QVector3D(0,0,1)).length(),upError=(frame.upDirection-wantedUp).length();
  std::fprintf(stderr,"Reconstruction review pose evidence: centerError=%.9g forwardError=%.9g upError=%.9g actualUp=(%.9g,%.9g,%.9g) expectedUp=(-1,0,0) tolerance=0.0001\n",double(centerError),double(forwardError),double(upError),double(frame.upDirection.x()),double(frame.upDirection.y()),double(frame.upDirection.z()));
  if(!check(centerError<.0001F&&forwardError<.0001F&&upError<.0001F,"native camera center, forward and roll match independently computed COLMAP source pose"))return false;
  restore->click();if(!check((viewport->viewTarget()-target).length()<.0001F&&std::abs(viewport->viewDistance()-distance)<.0001F&&viewport->viewOrbitAngles()==angles&&viewport->orthographicProjection()==orthographic,"restore returns projection, target, orbit and distance"))return false;
  const QString originalLanguage=AppLanguage::current();const auto originalTheme=AppTheme::currentTheme();
  const int originalScale=QCoreApplication::instance()->property("gswUiScalePercent").toInt();
  const auto stableId=table->model()->index(0,0).data(Qt::UserRole).toJsonObject().value(QStringLiteral("id"));
  const QString output=qEnvironmentVariable("GSW_SMOKE_OUTPUT_DIR");if(!output.isEmpty())QDir().mkpath(output);
  for(const auto theme:{UiTheme::Light,UiTheme::Dark}){AppTheme::applyTheme(*qobject_cast<QApplication*>(QCoreApplication::instance()),theme,false);
    for(const auto &language:AppLanguage::supported()){AppLanguage::apply(language,false);QApplication::processEvents();
      if(!check(table->model()->rowCount()==2&&filter->currentData()==QStringLiteral("registered")&&table->model()->index(0,0).data(Qt::UserRole).toJsonObject().value(QStringLiteral("id"))==stableId&&viewport->viewTarget()==target&&dialog.report()==report,"live language/theme changes preserve selection, filter, data and view"))return false;
      for(int width:{1080,560}){AppTheme::apply(*qobject_cast<QApplication*>(QCoreApplication::instance()),width==560?150:originalScale,false);dialog.resize(width,740);QApplication::processEvents();if(!check(dialog.width()==width&&locate->isVisible()&&restore->isVisible()&&groups->isVisible(),"normal and narrow 150-percent native windows keep controls available"))return false;
        if(!output.isEmpty()&&!dialog.grab().save(QDir(output).filePath(QStringLiteral("reconstruction-review-%1-%2-%3.png").arg(language,theme==UiTheme::Light?QStringLiteral("light"):QStringLiteral("dark")).arg(width))))return false;
      }
    }
  }
  AppLanguage::apply(originalLanguage,false);AppTheme::apply(*qobject_cast<QApplication*>(QCoreApplication::instance()),originalScale,false);AppTheme::applyTheme(*qobject_cast<QApplication*>(QCoreApplication::instance()),originalTheme,false);
  groups->setCurrentIndex(groups->findData(QStringLiteral("distorted/sparse/1")));
  if(!check(wait([&]{return !dialog.busy()&&dialog.report().value(QStringLiteral("registeredCount")).toInt()==5;})&&dialog.report().value(QStringLiteral("trainingCount")).toInt()==2&&dialog.report().value(QStringLiteral("actualTrainingGroup"))==QStringLiteral("sparse/0"),"inspecting another component does not change the training component or subset"))return false;
  dialog.close();if(!check(snapshot(temp.path())==before,"all original images, models and dataset files remain byte-identical"))return false;
  // An old report must not drive a different context; repeated inspection and
  // hide cancel old QProcess/image callbacks, even when delivered late.
  ReconstructionReviewDialog cancelled(temp.path(),python,backend,QProcessEnvironment::systemEnvironment());cancelled.show();cancelled.inspect(QStringLiteral("sparse/0"));cancelled.close();QApplication::processEvents();
  if(!check(!cancelled.busy(),"closing cancels the read-only helper and invalidates late callbacks"))return false;
  QTemporaryDir otherRoot(QDir(fixtureRoot).filePath(QStringLiteral("other-XXXXXX")));if(!otherRoot.isValid()||!fixture(otherRoot.path()))return false;
  for(int i=3;i<9;++i)if(!QFile::remove(QDir(otherRoot.path()).filePath(QString::fromUtf8("input/写真/frame%1.png").arg(i))))return false;
  ReconstructionReviewDialog other(otherRoot.path(),python,backend,QProcessEnvironment::systemEnvironment());other.show();
  if(!check(wait([&]{return !other.busy()&&other.report().value(QStringLiteral("ready")).toBool();})&&other.report().value(QStringLiteral("originalCount")).toInt()==3&&QDir::cleanPath(other.report().value(QStringLiteral("dataset")).toString())==QDir::cleanPath(otherRoot.path()),"new project context cannot adopt the closed inspection's nine-image response"))return false;
  auto *otherTable=other.findChild<QTableView*>(QStringLiteral("reviewImages"));auto *otherLocate=other.findChild<QPushButton*>(QStringLiteral("reviewLocateCamera"));auto *otherViewport=other.findChild<NativeViewport*>(QStringLiteral("reviewSparseViewport"));
  if(!otherTable||!otherLocate||!otherViewport)return false;otherTable->setCurrentIndex(otherTable->model()->index(0,0));otherTable->selectRow(0);
  if(!check(otherLocate->isEnabled(),"fresh registered image permits navigation before source mutation"))return false;
  const auto otherTarget=otherViewport->viewTarget();QFile changed(QDir(otherRoot.path()).filePath(QStringLiteral("sparse/0/cameras.txt")));if(!changed.open(QIODevice::Append)||changed.write("\n")!=1)return false;changed.close();
  otherLocate->click();if(!check(!otherLocate->isEnabled()&&!otherViewport->isEnabled()&&otherViewport->viewTarget()==otherTarget,"changed source expires the real UI report and prevents old camera navigation"))return false;
  const auto otherRefs=cameraPhotoReferences(other.report());
  const auto otherPath=QStringLiteral("input/")+testPhotoName(0);
  CameraPhotoReference expectedPhoto;
  for(const auto &ref:otherRefs)if(ref.relativePath==otherPath)expectedPhoto=ref;
  if(!check(readCameraPhoto(expectedPhoto,QSize(64,48)).status==CameraPhotoStatus::Available,"original photo still matches its recorded bytes"))return false;
  QImage replacement(64,48,QImage::Format_RGB32);replacement.fill(Qt::red);
  const auto path=QDir(otherRoot.path()).filePath(otherPath);
  if(!replacement.save(path))return false;
  const auto refusedPhoto=readCameraPhoto(expectedPhoto,QSize(64,48));
  if(!check(refusedPhoto.status==CameraPhotoStatus::Changed&&refusedPhoto.pixels.isNull(),"replaced original falls back without displaying replacement pixels"))return false;
  if(!QFile::remove(path))return false;
  const auto missingPhoto=readCameraPhoto(expectedPhoto,QSize(64,48));
  if(!check(missingPhoto.status==CameraPhotoStatus::Missing&&missingPhoto.pixels.isNull(),"missing original produces no substituted photo"))return false;
  other.close();
  for(const auto &id:{QStringLiteral("3dgs"),QStringLiteral("2dgs")}){TrainingDialog training(temp.path(),QStringLiteral("owned"),temp.path(),true,true);auto *backendCombo=training.findChild<QComboBox*>(QStringLiteral("trainingBackendCombo"));auto *button=training.findChild<QPushButton*>(QStringLiteral("trainingReconstructionReview"));if(!backendCombo||!button)return false;backendCombo->setCurrentIndex(backendCombo->findData(id));const auto config=training.configurationDocument();int requests=0;QObject::connect(&training,&TrainingDialog::reconstructionReviewRequested,&training,[&](const QString &path,const QString &,const QString &){if(path==temp.path())++requests;});button->click();if(!check(requests==1&&training.configurationDocument()==config,"3DGS/2DGS shared review entry never changes training settings or starts a worker"))return false;}
  MeshGenerationDialog mesh(temp.path());auto *button=mesh.findChild<QPushButton*>(QStringLiteral("meshReconstructionReview"));auto *method=mesh.findChild<QComboBox*>(QStringLiteral("meshMethodCombo"));if(!button||!method)return false;int requests=0;QObject::connect(&mesh,&MeshGenerationDialog::reconstructionReviewRequested,&mesh,[&]{++requests;});for(int i=0;i<method->count();++i){method->setCurrentIndex(i);const auto config=mesh.configuration();button->click();if(!check(mesh.configuration()==config,"all mesh/depth/texture methods retain their existing configuration and compatibility gate"))return false;}
  if (!(check(requests==method->count()&&snapshot(temp.path())==before,"shared entry emits observation requests only; no task or source write")&&
      mainCameraPhotos(fixtureRoot,python,output) &&
      completedCheckpointPhotos(fixtureRoot,python,output,QStringLiteral("3dgs")) &&
      completedCheckpointPhotos(fixtureRoot,python,output,QStringLiteral("2dgs")))) return false;
  const bool volumeDepth=completedCheckpointPhotos(fixtureRoot,python,output,QStringLiteral("3dgs"),true);
  const bool surfelDepth=completedCheckpointPhotos(fixtureRoot,python,output,QStringLiteral("2dgs"),true);
  const bool volumeNoOverlap=completedCheckpointPhotos(fixtureRoot,python,output,QStringLiteral("3dgs"),false,true);
  const bool surfelNoOverlap=completedCheckpointPhotos(fixtureRoot,python,output,QStringLiteral("2dgs"),false,true);
  return volumeDepth && surfelDepth && volumeNoOverlap && surfelNoOverlap;
}
}
