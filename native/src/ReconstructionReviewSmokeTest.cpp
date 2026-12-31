#include "ReconstructionReviewSmokeTest.h"
#include "ReconstructionReviewDialog.h"
#include "ReviewLayoutSmoke.h"
#include "TrainingDialog.h"
#include "MeshGenerationDialog.h"
#include "NativeViewport.h"
#include "AppLanguage.h"
#include "AppTheme.h"
#include "MainWindow.h"
#include "ViewportCamera.h"
#include <QAction>
#include <QApplication>
#include <QBuffer>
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
#include <QFileDialog>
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
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QScopeGuard>
#include <QTableView>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QToolBar>
#include <QWindow>
#include <QWheelEvent>
#include <algorithm>
#include <array>
#include <cstdio>
#include <cmath>
#include <functional>
#include <memory>
#include <tuple>
#include <type_traits>
// QtGui's window-system key input used by QtTest's QWindow keyClick overload.
// Drive only the smoke test's own window: no global SendInput, direct QAction
// trigger, extra runtime test DLL or key delivered to another application.
QT_BEGIN_NAMESPACE
Q_GUI_EXPORT void qt_handleKeyEvent(QWindow *, QEvent::Type, int, Qt::KeyboardModifiers,
                                    const QString &, bool, ushort);
QT_END_NAMESPACE
namespace gsw {
namespace {
// Keep a flushed boundary even when CTest kills the process at 120 seconds.
// Measure the actual GUI path, including fixture creation and destruction.
template<class Run>
bool timedReview(const char *stage, Run run) {
  QElapsedTimer timer;
  timer.start();
  std::fprintf(stderr, "REVIEW_STAGE begin=%s\n", stage);
  std::fflush(stderr);
  const bool passed = run();
  std::fprintf(stderr, "REVIEW_STAGE end=%s elapsed_ms=%lld pass=%d\n", stage,
               static_cast<long long>(timer.elapsed()), int(passed));
  std::fflush(stderr);
  return passed;
}

// A successful poll can itself capture a real framebuffer. Do not redraw
// it a second time without an intervening event or change to the camera.
bool wait(const std::function<bool()> &ready) {
  QElapsedTimer timer;
  timer.start();
  while (!ready()) {
    if (timer.elapsed() >= 20000) return false;
    QEventLoop loop;
    QTimer::singleShot(10, &loop, &QEventLoop::quit);
    loop.exec();
  }
  return true;
}
bool check(bool ok,const char *s){std::fprintf(stderr,"Reconstruction review %s: %s\n",ok?"PASS":"FAIL",s);std::fflush(stderr);return ok;}
bool write(const QString &p,const QByteArray &data){QFile f(p);return f.open(QIODevice::WriteOnly)&&f.write(data)==data.size();}

auto navigationState(const NativeViewport &view) {
  return std::tuple{view.viewTarget(), view.viewOrbitAngles(), view.viewDistance(),
                    view.orthographicProjection()};
}

// A unit direction can round to +/-1 on Z while X or Y still encodes tilt.
// Exercise the same navigation path as Go to camera, including both poles.
bool nearVerticalReviewCamera() {
  NativeViewport view;
  constexpr double s = .0002;
  for (const double sign : {-1., 1.}) {
    const double c = sign * std::sqrt(1. - s * s);
    const QJsonObject pose{
        {"width",800}, {"height",600},
        {"K",QJsonArray{QJsonArray{1050,0,391.25}, QJsonArray{0,985,305.75}, QJsonArray{0,0,1}}},
        {"c2w_opencv",QJsonArray{QJsonArray{1,0,0,.25}, QJsonArray{0,c,-s,-.5},
                                  QJsonArray{0,s,c,3}, QJsonArray{0,0,0,1}}}};
    const QJsonObject report{
        {"schema","gsw.reconstruction_review/1"}, {"ready",true}, {"frame","source"},
        // MSVC can pick the QJsonArray copy constructor for a single
        // braced QJsonArray. Keep the review schema [[x,y,z]], not [x,y,z].
        {"identity",QString(64,QLatin1Char('a'))}, {"points",QJsonArray{QJsonValue(QJsonArray{0,0,0})}},
        {"rows",QJsonArray{QJsonObject{{"id","tilted"}, {"pose",pose}}}}};
    if (!view.setReconstructionReviewData(report)) {
      std::fprintf(stderr, "REVIEW_CAMERA pole=%.0f invalid review data\n", sign);
      return false;
    }
    const auto before = navigationState(view);
    if (!view.setReviewCameraView(QStringLiteral("tilted"))) {
      std::fprintf(stderr, "REVIEW_CAMERA pole=%.0f camera unavailable\n", sign);
      return false;
    }
    const auto frame = orbitFrame(view.viewOrbitAngles());
    const auto eye = view.viewTarget() + frame.cameraOffsetDirection * view.viewDistance();
    const auto expected = view.sceneCoordinates().localFromGlobal({.25,-.5,3});
    const QVector3D forward(0, float(-s), float(c));
    const QVector3D imageDown(0, float(c), float(s));
    const float directionError = (frame.cameraOffsetDirection + forward).length();
    const float upError = (frame.upDirection + imageDown).length();
    const float eyeError = (eye - expected).length();
    view.restoreSourceCameraView();
    const bool restored = navigationState(view) == before;
    std::fprintf(stderr, "REVIEW_CAMERA pole=%.0f direction=%.9g up=%.9g eye=%.9g restored=%d\n",
                 sign, double(directionError), double(upError), double(eyeError), int(restored));
    if (!(directionError <= 1.e-6F && upError <= 1.e-6F && eyeError <= 1.e-5F && restored)) return false;
  }
  return true;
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

// Only count pixels from the known solid background of the *registered*
// photograph, changed from the same free view with its overlay off. Camera
// cards, the corner preview, HUD captions and isolated landmarks do not count.
struct PhotoFieldInk { int hits = 0, samples = 0, broadRows = 0; };
PhotoFieldInk photoFieldInk(const QImage &before, const QImage &after, QColor ink) {
  PhotoFieldInk out;
  if (before.isNull() || before.size() != after.size()) return out;
  const int w = after.width(), h = after.height();
  for (int y = h/5; y < h*4/5; y += 2) {
    int run = 0, longest = 0;
    for (int x = w/7; x < w*5/7; x += 2) {
      const QColor a = before.pixelColor(x,y), b = after.pixelColor(x,y);
      const bool photo = std::max({std::abs(b.red()-ink.red()), std::abs(b.green()-ink.green()),
                                   std::abs(b.blue()-ink.blue())}) <= 12 &&
          std::max({std::abs(b.red()-a.red()),std::abs(b.green()-a.green()),std::abs(b.blue()-a.blue())}) >= 24;
      ++out.samples;
      if (photo) { ++out.hits; longest = std::max(longest, ++run); } else run = 0;
    }
    out.broadRows += longest * 2 >= w/12;
  }
  return out;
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
  view.setShowFrameRate(false);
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
  view.setShowFrameRate(false);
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
  auto *viewport=window.findChild<NativeViewport*>();
  if (viewport) viewport->setShowFrameRate(false);
  window.resize(1050,730);window.show();
  if(!check(window.openProjectFile(file),"open the disposable camera project through the main window"))return false;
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
  QImage comparisonFrame;
  const auto paints=[&](const QColor &expected) {
    comparisonFrame=viewport->grabFramebuffer();
    const auto &image=comparisonFrame;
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
  // The four survey points predict scene pixels, not the QPainter guides
  // drawn over them. In a 896x501 viewport (33,28) is inside the transparent
  // orbit ball. Isolate the scene here; exercise the *visible* guide below.
  viewport->setEditToolsLocked(true);
  viewport->setShowObservationTrackball(false);
  const auto layerPose=navigationState(*viewport);
  const auto frontFrame=viewport->grabFramebuffer();
  if(!evidence.isEmpty()&&!frontFrame.save(evidenceFile(QStringLiteral("calibrated-front.png"))))return false;
  behind->trigger();
  const auto behindFrame=viewport->grabFramebuffer();
  const auto inQuad=sample(behindFrame,38,28);
  if(!evidence.isEmpty()&&!behindFrame.save(evidenceFile(QStringLiteral("calibrated-behind.png"))))return false;
  if(!check(sample(frontFrame,38,28)==secondRaster&&inQuad.isValid()&&
            inQuad.red()>inQuad.blue()&&sample(behindFrame,33,28)==secondRaster&&
            sample(behindFrame,43,28)==secondRaster&&sample(behindFrame,38,22)==secondRaster,
            "the back layer exposes the surveyed quad at its independently known photo pixels"))return false;
  // A navigation decoration must remain on top of BOTH layers. Compare the
  // same pixel in a pair, rather than requiring the decorated background to
  // equal the source RGB. The surveyed foreground is still independently red.
  viewport->setShowObservationTrackball(true);
  const auto guidedBehind=viewport->grabFramebuffer();
  front->trigger();
  const auto guidedFront=viewport->grabFramebuffer();
  const auto clearNeighbor=sample(frontFrame,33,28);
  const auto guidedNeighbor=sample(guidedFront,33,28);
  if(!evidence.isEmpty()&&(!guidedFront.save(evidenceFile(QStringLiteral("calibrated-guide-front.png")))||
      !guidedBehind.save(evidenceFile(QStringLiteral("calibrated-guide-behind.png")))))return false;
  if(!check(viewport->observationTrackballVisible()&&navigationState(*viewport)==layerPose&&
            clearNeighbor==secondRaster&&guidedNeighbor.isValid()&&
            sample(guidedBehind,33,28)==guidedNeighbor&&
            sample(guidedFront,43,28)==sample(guidedBehind,43,28)&&
            sample(guidedFront,38,22)==sample(guidedBehind,38,22)&&
            sample(guidedFront,38,28).blue()>sample(guidedFront,38,28).red()&&
            sample(guidedBehind,38,28).red()>sample(guidedBehind,38,28).blue(),
            "the visible orbit guide preserves the calibrated background and the surveyed front/back order"))return false;
  viewport->setShowObservationTrackball(false);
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
  if(!evidence.isEmpty()&&!comparisonFrame.save(evidenceFile(QStringLiteral("calibrated-auto-follow.png"))))return false;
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

// Analytic turntable, unrelated to user data. Draw the two calibrated photos
// from polygon faces, and sample separate 3D Gaussian / oriented surfel models
// from the same surfaces. The reference background has no corresponding splats.
struct ReferenceBoard {
  QByteArray ply;
  std::array<QImage,2> photos;
};
ReferenceBoard syntheticReferenceBoard(bool volume) {
  ReferenceBoard board;
  const QVector3D base(0,.48F,4.35F), ex(.866F,.286F,-.410F),
       ey(.500F,-.495F,.710F), up(0,-.820F,-.572F);
  const QColor backgrounds[]{QColor(102,75,98),QColor(76,103,123)};
  const auto project=[](QVector3D p,int camera) {
    return QPointF(320.+500.*(p.x()-(camera?0.:.45))/p.z(),240.+550.*p.y()/p.z());
  };
  for(int cam=0;cam<2;++cam) {
    auto &img=board.photos[cam]; img=QImage(640,480,QImage::Format_RGB32);img.fill(backgrounds[cam]);
    QPainter paint(&img); paint.setPen(QPen(QColor(214,225,231),3));
    paint.drawRoundedRect(QRectF(12,12,616,456),10,10);
    for(const int x:{28,612})for(const int y:{28,452}) {
      paint.drawLine(x,y,x+(x<320?18:-18),y);paint.drawLine(x,y,x,y+(y<240?18:-18));
    }
  }
  QByteArray rows;int count=0;
  const auto point=[&](QVector3D p,QVector3D n,QColor c,float sigma) {
    const QVector3D w(p.y(),.45F-p.x(),p.z()), normal(n.y(),-n.x(),n.z());
    const auto q=QQuaternion::rotationTo({0,0,1},normal.normalized());
    const auto number=[&](float v){rows+=QByteArray::number(v,'g',7);rows+=' ';};
    for(const float v:{w.x(),w.y(),w.z(),(float(c.redF())-.5F)/.2820948F,
          (float(c.greenF())-.5F)/.2820948F,(float(c.blueF())-.5F)/.2820948F,4.F,
          std::log(sigma),std::log(sigma)})number(v);
    if(volume)number(std::log(sigma*.65F));
    number(q.scalar());number(q.x());number(q.y());rows+=QByteArray::number(q.z(),'g',7);rows+='\n';++count;
  };
  constexpr float tau=6.2831853F;
  const QColor disk(177,185,190);
  const auto polar=[&](float r,float a){return base+r*(std::cos(a)*ex+std::sin(a)*ey);};
  for(int i=0;i<=27;++i)for(int j=0;j<100;++j)point(polar(i*1.22F/27.F,j*tau/100.F),up,disk,.040F);
  for(int cam=0;cam<2;++cam) {
    QPolygonF ring;
    for(int j=0;j<100;++j)ring<<project(polar(1.22F,j*tau/100.F),cam);
    QPainter p(&board.photos[cam]);p.setRenderHint(QPainter::Antialiasing);p.setPen(Qt::NoPen);
    p.setBrush(disk);p.drawPolygon(ring);p.setBrush(QColor(48,57,65));
    for(int j=0;j<8;++j)p.drawEllipse(project(polar(.98F,j*tau/8.F),cam),3.,3.);
  }
  const auto face=[&](QVector3D origin,QVector3D a,QVector3D b,QVector3D n,QColor ink) {
    for(int y=0;y<=23;++y)for(int x=0;x<=23;++x) {
      const auto c=(x/6+y/6)%2?ink.lighter(112):ink;
      point(origin+a*(x/23.F)+b*(y/23.F),n,c,.033F);
    }
    for(int cam=0;cam<2;++cam) {
      QPainter p(&board.photos[cam]);p.setRenderHint(QPainter::Antialiasing);
      for(int j=0;j<4;++j)for(int i=0;i<4;++i) {
        const auto corner=origin+a*(i*.25F)+b*(j*.25F);
        QPolygonF patch;for(auto v:{corner,corner+a*.25F,corner+(a+b)*.25F,corner+b*.25F})
          patch<<project(v,cam);
        const auto c=(i+j)%2?ink.lighter(112):ink;
        p.setPen(QPen(c,1));p.setBrush(c);p.drawPolygon(patch);
      }
    }
  };
  const auto side=ex*.86F,depth=ey*.86F,rise=up*.80F,backLeft=base-(side+depth)*.5F;
  face(backLeft,side,rise,-ey,{202,116,66});
  face(backLeft+side,depth,rise,ex,{74,143,118});
  face(backLeft+rise,side,depth,up,{60,99,182});
  board.ply="ply\nformat ascii 1.0\nelement vertex "+QByteArray::number(count)+
     "\nproperty float x\nproperty float y\nproperty float z\nproperty float f_dc_0\nproperty float f_dc_1\n"
     "property float f_dc_2\nproperty float opacity\nproperty float scale_0\nproperty float scale_1\n";
  if(volume) board.ply+="property float scale_2\n";
  board.ply+="property float rot_0\nproperty float rot_1\nproperty float rot_2\nproperty float rot_3\nend_header\n"+rows;
  return board;
}

// Encode the identical large source once, never share an on-disk archive.
// Every project still hashes, decodes and (for the mutation checks) replaces
// its own files. No application caches or scene state cross case boundaries.
QByteArray checkpointOriginalPng() {
  QImage image(1800, 1350, QImage::Format_RGB32);
  if (image.isNull()) return {};
  image.fill(QColor(207, 43, 141));
  {
    QPainter painter(&image);
    painter.fillRect(1350, 1012, 450, 338, QColor(33, 182, 88));
  }
  QBuffer encoded;
  if (!encoded.open(QIODevice::WriteOnly) || !image.save(&encoded, "PNG")) return {};
  return encoded.data();
}

bool completedCheckpointPhotos(const QString &fixtures, const QString &python,
                               const QString &evidence, const QString &backend,
                               bool depthWitness = false, bool noOverlapWitness = false,
                               bool referenceWitness = false) {
  QTemporaryDir project(QDir(fixtures).filePath(QStringLiteral("cp-XXXXXX")));
  if (!project.isValid()) return false;
  const auto file = project.filePath(QStringLiteral("checkpoint.gsw.json"));
  const QDir root(WorkspaceDocument::projectDataRootForFile(file));
  const auto scene = QStringLiteral("completed-protected-") + backend +
      (referenceWitness ? QStringLiteral("-whole-reference") : depthWitness ? QStringLiteral("-photo-depth")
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
  const QColor archiveInk(207, 43, 141), archiveCorner(33, 182, 88);
  const QColor registeredInk = referenceWitness ? QColor(76,103,123) : QColor(18,37,229);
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
  static const QByteArray archivePng = checkpointOriginalPng();
  if (archivePng.isEmpty()) return false;
  const auto archiveFile = images.filePath(archive);
  QByteArray splats = "ply\nformat ascii 1.0\nelement vertex " +
      QByteArray::number(depthWitness ? 7 + weakSurfaceSplatCount : noOverlapWitness ? 2 : 4) + "\n"
      "property float x\nproperty float y\nproperty float z\n"
      "property float f_dc_0\nproperty float f_dc_1\nproperty float f_dc_2\n"
      "property float opacity\nproperty float scale_0\nproperty float scale_1\n";
  const bool volume = backend == QStringLiteral("3dgs");
  const auto board=referenceWitness?syntheticReferenceBoard(volume):ReferenceBoard{};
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
  if(referenceWitness) splats=board.ply;
  const int density=referenceWitness?10:1;
  for (int i = 0; i < 2; ++i) {
    cameras.append(QJsonObject{{"id",i},{"img_name",testPhotoName(i)},{"width",64*density},{"height",48*density},
        {"fx",50*density},{"fy",55*density},{"position",QJsonArray{0,i*.45,0}},
        {"rotation",QJsonArray{QJsonArray{0,1,0},QJsonArray{-1,0,0},QJsonArray{0,0,1}}}});
  }
  const auto outputCameras = QDir(output).filePath(QStringLiteral("cameras.json"));
  if (!check(fixture(dataset) && QDir().mkpath(outputStep) && QDir().mkpath(checkpoint.absolutePath()) &&
             QDir().mkpath(QFileInfo(archiveFile).absolutePath()) && write(archiveFile, archivePng) &&
             savePhoto(images.filePath(registered), registeredInk) &&
             savePhoto(images.filePath(QStringLiteral("input/") + name), Qt::yellow) &&
             savePhoto(QDir(unrelated).filePath(archive), Qt::cyan) && write(internal, splats) &&
             QFile::copy(internal, model) && write(outputCameras, QJsonDocument(cameras).toJson()) &&
             QFile::copy(outputCameras, checkpoint.filePath(QStringLiteral("cameras.json"))),
             "build a disposable protected Gaussian result and three distinguishable photo roles")) return false;
  const QJsonObject media{{"kind","image"},{"relativePath",name},{"archivePath",archive},
      {"trainingPath",registered},{"byteSize",QFileInfo(images.filePath(archive)).size()}};
  QJsonArray records{media};
  if(referenceWitness) {
    const QString otherName=testPhotoName(0),otherPath=QStringLiteral("images/")+otherName;
    const auto otherArchive=QStringLiteral("source/originals/other-archive.png");
    if(!write(images.filePath(QStringLiteral("sparse/0/cameras.txt")),"91 PINHOLE 640 480 500 550 320 240\n") ||
       !board.photos[1].save(images.filePath(registered)) || !board.photos[0].save(images.filePath(otherPath)) ||
       !write(images.filePath(otherArchive), archivePng)) return false;
    records.append(QJsonObject{{"kind","image"},{"relativePath",otherName},{"archivePath",otherArchive},
        {"trainingPath",otherPath},{"byteSize",QFileInfo(images.filePath(otherArchive)).size()}});
    if(!evidence.isEmpty() && !board.photos[1].save(QDir(evidence).filePath(
        QStringLiteral("photo-whole-%1-verified-source.png").arg(backend)))) return false;
  }
  if (!write(images.filePath(QStringLiteral("source/metadata_manifest.json")),
             QJsonDocument(QJsonObject{{"version",1},{"files",records}}).toJson())) return false;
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
    auto *viewport = window.findChild<NativeViewport *>();
    // The FPS display schedules another render on each swap. These temporary
    // views are driven by real input, upload completion and explicit grabs;
    // idle redraws only contend with those captures on software OpenGL.
    if (viewport) viewport->setShowFrameRate(false);
    const bool fixedCanvas = depthWitness || noOverlapWitness || referenceWitness;
    // Prepare the exact comparison size before the first show. Opening the
    // project and its dock must not allocate a second, unused backing size.
    window.resize(fixedCanvas ? 1360 : 1050, 730);
    if (fixedCanvas && viewport) viewport->setFixedSize(880, 494);
    window.show();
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
    auto *photoButton = window.findChild<QToolButton *>(QStringLiteral("calibratedPhotoToolbarButton"));
    if(referenceWitness && !check(photoButton && photoButton->defaultAction()==overlay &&
        !photoButton->isEnabled() && !photoButton->isChecked(),
        "empty photo shortcut is disabled before an eligible scene opens")) return false;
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
    if (depthWitness || noOverlapWitness || referenceWitness) {
      auto *front = window.findChild<QAction *>(QStringLiteral("calibratedPhotoFrontAction"));
      if (!check(front && wait(originalPixels), "depth witness has an actual linked photo")) return false;
      if (!check(wait([&]{return viewport->size() == QSize(880,494);}),
                 "photo registration witness owns a fixed comparison canvas")) return false;
      viewport->setShowCameras(false);
      viewport->setShowObservationTrackball(false);
      viewport->setEditToolsLocked(true);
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
      auto *whole = window.findChild<QAction *>(QStringLiteral("calibratedPhotoWholeReferenceAction"));
      auto *strict = window.findChild<QAction *>(QStringLiteral("calibratedPhotoStrictSurfaceAction"));
      if (referenceWitness) {
        auto *registered = window.findChild<QAction *>(QStringLiteral("calibratedPhotoRegisteredAction"));
        if (!check(registered && registered->isChecked() && whole && strict &&
                   !whole->isChecked() && !strict->isChecked(),
                   "spatial registration is the default; standalone and strict are independent choices")) return false;
        whole->trigger();
        // Enter as a regular user in free view. Never Locate Camera as a
        // prerequisite to seeing a selected photo. Every geometry-free gap
        // between markers used to disappear, even with a positive filename.
        viewport->setAxisView(NavigationAxis::NegativeZ);
        if (!check(wait([&]{return viewport->orthographicProjection() &&
            std::abs(viewport->viewOrbitAngles().pitchDegrees+90.F)<.01F;}),
            "the first selected photo starts in a settled free axis view")) return false;
        drag(Qt::LeftButton, QPointF(44,19));
        const QPoint overviewCenter=viewport->rect().center();
        QWheelEvent zoomOut(overviewCenter,viewport->mapToGlobal(overviewCenter),{},QPoint(0,-300),
                            Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
        QApplication::sendEvent(viewport,&zoomOut);
        const auto referenceView = navigationState(*viewport);
        const auto freeModel = viewport->grabFramebuffer();
        auto *toolbar=window.findChild<QToolBar *>(QStringLiteral("renderToolbar"));
        auto *cameraToggle=window.findChild<QAction *>(QStringLiteral("showCamerasAction"));
        auto *photoMenu=window.findChild<QMenu *>(QStringLiteral("calibratedPhotoMenu"));
        if(!check(photoButton&&toolbar&&photoMenu&&cameraToggle&&whole&&strict&&
            photoButton->isVisible()&&photoButton->isEnabled()&&photoButton->menu()==photoMenu&&
            photoButton->popupMode()==QToolButton::MenuButtonPopup&&
            toolbar->actions().indexOf(cameraToggle)>=0&&
            toolbar->actions().indexOf(overlay)==toolbar->actions().indexOf(cameraToggle)+1&&
            !photoButton->icon().isNull()&&overlay->shortcut()==QKeySequence(QStringLiteral("Ctrl+Shift+I"))&&
            !overlay->autoRepeat()&&!overlay->isChecked(),
            "Show Images has its own split button beside Show Cameras and an unambiguous window shortcut"))return false;
        const auto mouseClick=[](QWidget *w,QPointF pt){
          for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){
            QMouseEvent event(type,pt,w->mapToGlobal(pt.toPoint()),Qt::LeftButton,
              type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(w,&event);
          }
        };
        const bool camerasBefore=cameraToggle->isChecked();
        mouseClick(photoButton,QPointF(photoButton->width()/3,photoButton->height()/2));
        if(!check(overlay->isChecked()&&photoButton->isChecked()&&camerasBefore==cameraToggle->isChecked(),
            "one click toggles the shared photo action without touching camera visibility"))return false;
        PhotoFieldInk field;
        QImage freePhoto;
        const auto fieldVisible = [&] {
          freePhoto = viewport->grabFramebuffer();
          field = photoFieldInk(freeModel,freePhoto,registeredInk);
          return field.samples > 0 && field.hits*12 >= field.samples &&
                 field.broadRows >= freePhoto.height()/24;
        };
        const bool visible = wait(fieldVisible);
        std::fprintf(stderr,"WHOLE_REFERENCE_FIRST %s hits=%d samples=%d broadRows=%d\n",
            qPrintable(backend),field.hits,field.samples,field.broadRows);
        if (!evidence.isEmpty() && (!freeModel.save(QDir(evidence).filePath(
              QStringLiteral("photo-whole-%1-free-model.png").arg(backend))) ||
            !freePhoto.save(QDir(evidence).filePath(
              QStringLiteral("photo-whole-%1-free-photo.png").arg(backend))))) return false;
        if (!check(visible && navigationState(*viewport)==referenceView,
                   "default selected photo has a continuous recognizable field in free view without Locate Camera")) return false;
        if (!check(whole && strict && whole->isChecked() && !strict->isChecked(),
                   "standalone whole reference remains selectable independently of strict projection")) return false;
        if(!evidence.isEmpty() && (!window.grab().save(QDir(evidence).filePath(
              QStringLiteral("photo-whole-%1-window.png").arg(backend))) ||
            !toolbar->grab().save(QDir(evidence).filePath(
              QStringLiteral("photo-whole-%1-toolbar.png").arg(backend)))))return false;
        // Let the actual popup receive a pointer click. A QMenu may enter a
        // nested loop inside mousePressEvent; this timer is owned by the test
        // and only interacts with that exact menu.
        bool sawMenu=false,menuShot=evidence.isEmpty();
        QTimer menuClick;menuClick.setInterval(15);
        QObject::connect(&menuClick,&QTimer::timeout,&window,[&]{
          if(!photoMenu->isVisible()||sawMenu)return;
          sawMenu=true;menuClick.stop();
          if(!evidence.isEmpty())menuShot=photoMenu->grab().save(QDir(evidence).filePath(
                QStringLiteral("photo-whole-%1-options.png").arg(backend)));
          mouseClick(photoMenu,photoMenu->actionGeometry(strict).center());
          if(photoMenu->isVisible())photoMenu->close();
        });
        menuClick.start();
        mouseClick(photoButton,QPointF(photoButton->width()-4,photoButton->height()/2));
        const bool popupWorked=wait([&]{return sawMenu&&strict->isChecked();});
        menuClick.stop();
        if(!check(popupWorked&&menuShot&&overlay->isChecked()&&photoButton->isChecked()&&
            navigationState(*viewport)==referenceView,"photo dropdown selects strict mode without toggling photos or moving the view"))return false;
        QImage strictFrame;
        if (!check(wait([&]{strictFrame=viewport->grabFramebuffer();
            const auto clipped=photoFieldInk(freeModel,strictFrame,registeredInk);
            return strict->isChecked() && clipped.samples>0 && clipped.hits*4<field.hits;}) &&
            navigationState(*viewport)==referenceView,"strict mode does not fill unsupported photo background or move the view")) return false;
        if (!evidence.isEmpty() && !strictFrame.save(QDir(evidence).filePath(
              QStringLiteral("photo-whole-%1-free-strict.png").arg(backend)))) return false;
        whole->trigger();
        if (!check(wait(fieldVisible) && navigationState(*viewport)==referenceView,
                   "switching back restores the same reference photograph without changing navigation")) return false;
        window.activateWindow();viewport->setFocus(Qt::OtherFocusReason);
        if(!check(wait([&]{return window.isActiveWindow()&&window.windowHandle()!=nullptr;}),
              "the focused shortcut witness owns its own active native window"))return false;
        const auto key=[&]{
          auto *w=window.windowHandle();
          const auto both=Qt::ControlModifier|Qt::ShiftModifier;
          qt_handleKeyEvent(w,QEvent::KeyPress,Qt::Key_Shift,Qt::NoModifier,{},false,1);
          qt_handleKeyEvent(w,QEvent::KeyPress,Qt::Key_Control,Qt::ShiftModifier,{},false,1);
          qt_handleKeyEvent(w,QEvent::KeyPress,Qt::Key_I,both,QStringLiteral("I"),false,1);
          qt_handleKeyEvent(w,QEvent::KeyRelease,Qt::Key_I,both,QStringLiteral("I"),false,1);
          qt_handleKeyEvent(w,QEvent::KeyRelease,Qt::Key_Control,both,{},false,1);
          qt_handleKeyEvent(w,QEvent::KeyRelease,Qt::Key_Shift,Qt::ShiftModifier,{},false,1);
        };
        key();
        if(!check(wait([&]{return !overlay->isChecked()&&!photoButton->isChecked();})&&
            navigationState(*viewport)==referenceView,"Ctrl+Shift+I hides the visible photo through the actual window shortcut"))return false;
        key();
        if(!check(wait(fieldVisible)&&overlay->isChecked()&&photoButton->isChecked()&&
            camerasBefore==cameraToggle->isChecked()&&navigationState(*viewport)==referenceView,
            "Ctrl+Shift+I restores the same visible photo and both controls stay synchronized"))return false;
        if (!check(select(testPhotoName(0)) && wait([&]{const auto next=viewport->grabFramebuffer();
            const auto swapped=photoFieldInk(freeModel,next,QColor(102,75,98));
            return swapped.samples && swapped.hits*12>=swapped.samples && swapped.broadRows>=next.height()/24;})
            && navigationState(*viewport)==referenceView,
            "selecting a different reference photo changes the whole image without relocating the camera")) return false;
        if (!check(select(name) && wait(fieldVisible),"the original verified whole reference can be reselected")) return false;
        behind->trigger();
        const QImage back=viewport->grabFramebuffer();
        if(!evidence.isEmpty()&&!back.save(QDir(evidence).filePath(
            QStringLiteral("photo-whole-%1-free-behind.png").arg(backend)))) return false;
        int solid=0,preserved=0;int outsideLeft=0,outsideRight=0;
        if(back.size()==freeModel.size() && freePhoto.size()==back.size()) {
          for(int y=back.height()/3;y<back.height()*2/3;y+=2)for(int x=14;x<back.width()-14;x+=2) {
            const auto a=freeModel.pixelColor(x,y), b=back.pixelColor(x,y);
            if(x>back.width()/4 && x<back.width()*3/4 &&
               ((a.red()>140&&a.red()>a.blue()+65) || (a.blue()>120&&a.blue()>a.red()+60) ||
                (a.green()>100&&a.green()>a.red()+40))) {
              ++solid;preserved+=std::max({std::abs(a.red()-b.red()),std::abs(a.green()-b.green()),
                                          std::abs(a.blue()-b.blue())})<=16;
            }
            if(a==freePhoto.pixelColor(x,y)) {
              outsideLeft+=x<back.width()/10;outsideRight+=x>back.width()*9/10;
            }
          }
        }
        std::fprintf(stderr,"REFERENCE_LAYER %s solid=%d preserved=%d outside=%d/%d\n",
                     qPrintable(backend),solid,preserved,outsideLeft,outsideRight);
        if(!check(solid>=30 && preserved>=30 && outsideLeft>30 && outsideRight>30 &&
            navigationState(*viewport)==referenceView,"reference has a finite outline and the rear layer keeps real model pixels in front"))return false;
        front->trigger();
        lock->setChecked(true);
        const QRect fullBefore=photoInkBounds(viewport->grabFramebuffer(),registeredInk);
        const auto beforeOnlyZoom=navigationState(*viewport);
        QWheelEvent onlyZoom(overviewCenter,viewport->mapToGlobal(overviewCenter),{},QPoint(0,-120),
                             Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
        QApplication::sendEvent(viewport,&onlyZoom);
        QRect fullAfter;
        QImage zoomFront;
        const bool reduced=wait([&]{
              zoomFront=viewport->grabFramebuffer();
              fullAfter=photoInkBounds(zoomFront,registeredInk);
              return fullAfter.width()>40&&fullAfter.width()+4<fullBefore.width();});
        std::fprintf(stderr,"WHOLE_REFERENCE_ZOOM %s before=%d after=%d\n",qPrintable(backend),fullBefore.width(),fullAfter.width());
        if(!check(reduced&&navigationState(*viewport)!=beforeOnlyZoom&&whole->isChecked(),
              "whole-reference zoom reduces the full bounded photograph without using the strict surface crop"))return false;
        const auto zoomPose=navigationState(*viewport);
        // Two isolated specks can have the same bounding box as a complete
        // photograph. Save and measure the *actual* zoomed fields on both
        // sides of the model, against an independently drawn model-only frame.
        behind->trigger();
        const auto zoomRear=viewport->grabFramebuffer();
        const auto rearBounds=photoInkBounds(zoomRear,registeredInk);
        const auto rearBefore=photoInkBounds(back,registeredInk);
        overlay->setChecked(false);
        const auto zoomModel=viewport->grabFramebuffer();
        int colored=0, kept=0;
        if (zoomRear.size()==zoomModel.size())
          for(int y=zoomRear.height()/3;y<zoomRear.height()*2/3;y+=2)
            for(int x=zoomRear.width()/4;x<zoomRear.width()*3/4;x+=2) {
              const auto model=zoomModel.pixelColor(x,y), rear=zoomRear.pixelColor(x,y);
              if(!((model.red()>140&&model.red()>model.blue()+65) ||
                   (model.blue()>120&&model.blue()>model.red()+60) ||
                   (model.green()>100&&model.green()>model.red()+40)))continue;
              ++colored;
              kept+=std::max({std::abs(model.red()-rear.red()),std::abs(model.green()-rear.green()),
                              std::abs(model.blue()-rear.blue())})<=16;
            }
        std::fprintf(stderr,"WHOLE_REFERENCE_REAR_ZOOM %s before=%d after=%d model=%d kept=%d\n",
                     qPrintable(backend),rearBefore.width(),rearBounds.width(),colored,kept);
        if(!evidence.isEmpty()) {
          const QDir out(evidence);
          if(!zoomFront.save(out.filePath(QStringLiteral("photo-whole-%1-zoom-front.png").arg(backend)))||
             !zoomRear.save(out.filePath(QStringLiteral("photo-whole-%1-zoom-rear.png").arg(backend)))||
             !zoomModel.save(out.filePath(QStringLiteral("photo-whole-%1-zoom-model.png").arg(backend))))return false;
        }
        if(!check(rearBounds.width()>40&&rearBounds.width()+4<rearBefore.width()&&
                  colored>=30&&kept>=30&&navigationState(*viewport)==zoomPose,
                  "zoom shrinks the rear whole photo and keeps independently rendered model pixels visible"))return false;
        const auto continuous=[&](const QImage &model,const QImage &photo,const char *stage) {
          const auto ink=photoFieldInk(model,photo,registeredInk);
          std::fprintf(stderr,"PHOTO_FIELD %s %s hits=%d samples=%d broadRows=%d height=%d\n",
                       qPrintable(backend),stage,ink.hits,ink.samples,ink.broadRows,photo.height());
          // The same area and uninterrupted-row requirements as after orbit.
          return ink.samples && ink.hits*12>=ink.samples && ink.broadRows>=photo.height()/24;
        };
        const bool zoomFrontContinuous=continuous(zoomModel,zoomFront,"zoom-front");
        const bool zoomRearContinuous=continuous(zoomModel,zoomRear,"zoom-rear");
        front->trigger();
        lock->setChecked(false);
        const auto beforeDrag=navigationState(*viewport);
        drag(Qt::LeftButton,QPointF(45,19)); drag(Qt::MiddleButton,QPointF(11,7));
        const QPoint center=viewport->rect().center();
        QWheelEvent zoom(center,viewport->mapToGlobal(center),{},QPoint(0,-120),Qt::NoButton,
                         Qt::NoModifier,Qt::NoScrollPhase,false);
        QApplication::sendEvent(viewport,&zoom);
        const auto moved=navigationState(*viewport);
        const auto movedModel=viewport->grabFramebuffer();
        if(!check(select(name),"select the same verified reference after moving"))return false;
        overlay->setChecked(true);QImage movedPhoto;
        const bool visibleAfterMove=wait([&] {
          movedPhoto=viewport->grabFramebuffer();
          const auto ink=photoFieldInk(movedModel,movedPhoto,registeredInk);
          return ink.samples && ink.hits*12>=ink.samples && ink.broadRows>=movedPhoto.height()/24;
        });
        // Retain the exact deciding frames even on failure. Never re-grab a
        // possibly newer frame to explain a failed asynchronous comparison.
        const auto finalView=navigationState(*viewport);
        const bool movedField=continuous(movedModel,movedPhoto,"navigated");
        std::fprintf(stderr,"PHOTO_NAVIGATION %s visible=%d moved=%d target=%d angles=%d distance=%d projection=%d\n",
            qPrintable(backend),int(visibleAfterMove),int(moved!=beforeDrag),
            int(std::get<0>(finalView)==std::get<0>(moved)),int(std::get<1>(finalView)==std::get<1>(moved)),
            int(std::get<2>(finalView)==std::get<2>(moved)),int(std::get<3>(finalView)==std::get<3>(moved)));
        if(!evidence.isEmpty()) {
          const QDir out(evidence);
          if(!movedModel.save(out.filePath(QStringLiteral("photo-whole-%1-navigated-model.png").arg(backend)))||
             !movedPhoto.save(out.filePath(QStringLiteral("photo-whole-%1-navigated.png").arg(backend))))return false;
        }
        if(!check(visibleAfterMove && movedField && moved!=beforeDrag && finalView==moved,
                  "whole photograph remains recognizable after free orbit pan and zoom"))return false;
        if(!check(zoomFrontContinuous && zoomRearContinuous,
                  "zoomed reference retains a continuous field in front of and behind the model"))return false;
        const auto language=AppLanguage::current();
        const auto resetLang=qScopeGuard([&]{(void)AppLanguage::apply(language,false);});
        const std::array<QString,3> locales{QStringLiteral("zh_CN"),QStringLiteral("en_US"),QStringLiteral("ja_JP")};
        const std::array<const char *,3> titles{"整张场景参考照片","Whole Photo in Scene","シーンに写真全体を表示"};
        const std::array<const char *,3> shortcuts{"显示照片","Show Images","写真を表示"};
        for(size_t i=0;i<locales.size();++i) {
          if(!check(AppLanguage::apply(locales[i],false)&&whole->text()==QString::fromUtf8(titles[i])&&whole->isChecked()&&
              navigationState(*viewport)==moved,"reference choice translates immediately while keeping the scene and view")) return false;
          if(!check(photoButton->accessibleName()==QString::fromUtf8(shortcuts[i])&&
              photoButton->toolTip().contains(QStringLiteral("Ctrl+Shift+I"))&&photoButton->isChecked(),
              "visible photo shortcut translates immediately and retains its key and checked state")) return false;
        }
        std::fprintf(stderr,"PHOTO_QUICK_ACCESS %s click=1 key=1 dropdown=1 locales=3\n",qPrintable(backend));
        std::fprintf(stderr,"WHOLE_SCENE_REFERENCE %s PASS\n",qPrintable(backend));
        return true;
      }
      // All historical mutual-depth, occlusion, missing-data and no-overlap
      // assertions remain intact and now exercise the named strict mode.
      if (!check(strict!=nullptr,"strict surface projection can be selected independently")) return false;
      strict->trigger();
      locate->click();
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
    // The existing legacy crop below measures only mutually visible surface
    // ink, not the clear areas of the complete comparison photograph.
    auto *legacyStrict=window.findChild<QAction *>(QStringLiteral("calibratedPhotoStrictSurfaceAction"));
    if(!check(legacyStrict!=nullptr,"legacy protected-checkpoint projection is available in strict mode"))return false;
    legacyStrict->trigger();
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
    QImage checkedOverlay;
    const auto overlayPixels = [&] {
      checkedOverlay = viewport->grabFramebuffer();
      const auto &frame = checkedOverlay;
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
    auto *search = window.findChild<QLineEdit *>(QStringLiteral("cameraPhotoSearch"));
    auto *next = window.findChild<QPushButton *>(QStringLiteral("cameraPhotoFindNext"));
    auto *empty = window.findChild<QLabel *>(QStringLiteral("cameraPhotoNoMatch"));
    if (!check(search && next && empty && !next->isEnabled(), "photo search starts empty")) return false;
    const auto initialView = navigationState(*viewport);
    search->setText(QStringLiteral("frame0.png"));
    next->click();
    if (!check(list->currentRow()==0 && list->count()==2 && !original->isEnabled() && pixels->pixmap().isNull(),
               "same basename advances to the unlinked camera without borrowing pixels")) return false;
    search->setText(archive);
    next->click();
    if (!check(list->currentRow()==1 && wait(originalPixels), "archive search selects the exact camera")) return false;
    search->setText(QStringLiteral("no-matching-frame"));
    next->click();
    if (!check(empty->isVisible() && list->currentRow()==1 && originalPixels() && navigationState(*viewport)==initialView,
               "no match keeps the photo and navigation unchanged")) return false;
    search->clear();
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
    if (!evidence.isEmpty() && !checkedOverlay.save(QDir(evidence).filePath(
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
      checkedOverlay=viewport->grabFramebuffer();
      return projectedBlue(checkedOverlay).width()>12 && renderedSplat(checkedOverlay);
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
    const auto wide=projectedBlue(checkedOverlay);
    const QPoint point=viewport->rect().center();
    QWheelEvent wheel(point,viewport->mapToGlobal(point),{},QPoint(0,-120),Qt::NoButton,
                      Qt::NoModifier,Qt::NoScrollPhase,false);
    QApplication::sendEvent(viewport,&wheel);
    const auto afterZoom=navigationState(*viewport);
    const auto narrow=projectedBlue(viewport->grabFramebuffer());
    const bool modelAndViewRemain=remains(afterZoom);
    std::fprintf(stderr,"STRICT_REFERENCE_ZOOM %s moved=%d modelAndView=%d before=%d after=%d\n",
        qPrintable(backend),afterZoom!=beforeZoom,modelAndViewRemain,wide.width(),narrow.width());
    if(!check(afterZoom!=beforeZoom&&modelAndViewRemain&&narrow.width()<wide.width(),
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
    if (!evidence.isEmpty() && !checkedOverlay.save(QDir(evidence).filePath(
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
          return !location->isEnabled() && pixels->pixmap().isNull() &&
                 status->text().contains(cameraPhotoStatusText(CameraPhotoStatus::Changed)) &&
                 !status->text().contains(QCoreApplication::translate("Workbench",
                     "已按此训练任务的数据集核对原图，不使用处理后的训练图。"));
        }) && requests->snapshot()==QStringList{archiveFile},
        "a changed original cannot dispatch a file location request")) return false;
    std::fprintf(stderr,"Reconstruction review PASS: completed protected %s original and registered pixels after reopen\n",
                 qPrintable(backend));
    std::fflush(stderr);
    return true;
  };
  if (!reopen(false)) return false;
  if(referenceWitness) return check(before==snapshot(dataset) && savedModel==snapshot(checkpoint.absolutePath()),
      "whole-photo comparison never rewrites its sources or checkpoint");
  if (volume && !depthWitness && !noOverlapWitness) {
    auto duplicate = owner;
    duplicate.id = QStringLiteral("competing-checkpoint-owner");
    if (!check(history.upsert(duplicate),"record a competing terminal owner for the same result") ||
        !reopen(true)) return false;
  }
  return check(!before.isEmpty() && snapshot(dataset)==before && snapshot(checkpoint.absolutePath())==savedModel,
               "reopened checkpoint photo review leaves its source images and model bytes unchanged");
}

// Closing a stack-owned review may destroy it immediately after exec().
// A pending helper must survive its dialog until Qt reports NotRunning.
bool closePendingReview(ReconstructionReviewDialog &dialog) {
  int published = 0;
  QObject observer;
  QObject::connect(&dialog, &ReconstructionReviewDialog::inspectionFinished,
                   &observer, [&] { ++published; });
  dialog.show();
  dialog.inspect(QStringLiteral("sparse/0"));
  QPointer<QProcess> helper = dialog.findChild<QProcess *>();
  if (!helper || helper->state() == QProcess::NotRunning) return false;
  dialog.close();
  if (dialog.busy() || (helper && helper->state() != QProcess::NotRunning &&
                        helper->parent() == &dialog)) return false;
  return wait([&] { return !helper; }) && published == 0;
}

// close() hides a widget; it does not detach its live translation listeners.
// Retain the old dialogs through the cross-project cancellation check, then
// destroy them and their viewports before opening the checkpoint windows.
bool reviewDialogs(const QString &fixtureRoot, const QString &python, const QString &backend,
                   const QString &layoutEvidence, const QString &output) {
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
  if (!layoutEvidence.isEmpty())
    return reviewsmoke::exercise(dialog, *table, *viewport, *filter, *groups, layoutEvidence) &&
           snapshot(temp.path()) == before;
  const QString originalLanguage=AppLanguage::current();const auto originalTheme=AppTheme::currentTheme();
  const int originalScale=QCoreApplication::instance()->property("gswUiScalePercent").toInt();
  const auto stableId=table->model()->index(0,0).data(Qt::UserRole).toJsonObject().value(QStringLiteral("id"));
  auto *search = dialog.findChild<QLineEdit *>(QStringLiteral("reviewSearch"));
  auto *outer = dialog.findChild<QScrollArea *>();
  if (!check(search && outer, "review has a photo search field and a scroll viewport")) return false;
  dialog.activateWindow();
  const auto reviewKey = [&](Qt::Key key) {
    auto *window = dialog.windowHandle();
    const bool find = key == Qt::Key_F;
    const bool empty = search->text().isEmpty();
    const auto modifiers = find ? Qt::ControlModifier : Qt::NoModifier;
    if (find) qt_handleKeyEvent(window, QEvent::KeyPress, Qt::Key_Control, Qt::NoModifier, {}, false, 1);
    for (const auto type : {QEvent::KeyPress, QEvent::KeyRelease})
      qt_handleKeyEvent(window, type, key, modifiers, find ? QStringLiteral("f") : QString(), false, 1);
    if (find) qt_handleKeyEvent(window, QEvent::KeyRelease, Qt::Key_Control, modifiers, {}, false, 1);
    // Drain a queued key once if needed, without sleeping or polling on a missing shortcut.
    if (find && (!search->hasFocus() || (!empty && !search->hasSelectedText())))
      QApplication::processEvents();
    if (!find && (empty ? dialog.isVisible() : !search->text().isEmpty()))
      QApplication::processEvents();
  };
  const auto findPhoto = [&](const QString &language) {
    const auto group = groups->currentData();
    const auto view = navigationState(*viewport);
    const auto preserved = [&] {
      const auto row = table->currentIndex().siblingAtColumn(0);
      return dialog.isVisible() && !dialog.busy() && dialog.report() == report &&
             groups->currentData() == group && filter->currentData() == QStringLiteral("registered") &&
             row.data(Qt::UserRole).toJsonObject().value("id") == stableId &&
             table->selectionModel()->isSelected(row) && locate->isEnabled() && navigationState(*viewport) == view;
    };
    // Only the relative path distinguishes the two registered frame0.png originals.
    const auto query = testPhotoName(0);
    search->setText(query);
    table->setFocus(Qt::OtherFocusReason);
    outer->verticalScrollBar()->setValue(outer->verticalScrollBar()->maximum());
    if (!check(dialog.windowHandle() && dialog.isActiveWindow() && table->hasFocus() &&
               table->model()->rowCount() == 1 && preserved(),
               "focused review table has one exact relative-path match")) return false;
    reviewKey(Qt::Key_F);
    if (!check(search->hasFocus() && search->selectedText() == query && preserved(),
               "Ctrl+F focuses reviewSearch and selects the complete photo query")) return false;
    const QRect field(search->mapTo(outer->viewport(), QPoint()), search->size());
    if (!check(outer->viewport()->rect().contains(field), "Ctrl+F reveals the search field in the narrow review")) return false;
    search->deselect();
    reviewKey(Qt::Key_F);
    if (!check(search->selectedText() == query, "Ctrl+F reselects a query already in focus")) return false;
    reviewKey(Qt::Key_Escape);
    if (!check(search->hasFocus() && search->text().isEmpty() && table->model()->rowCount() == 2 && preserved(),
               "Escape clears only photo search and preserves the selected camera and filters")) return false;
    filter->setFocus(Qt::OtherFocusReason);
    if (!check(filter->hasFocus(), "review status filter takes keyboard focus")) return false;
    reviewKey(Qt::Key_F);
    const auto label = QCoreApplication::translate("Workbench", "按完整相对文件名搜索");
    if (!check(search->hasFocus() && search->text().isEmpty() && search->isClearButtonEnabled() &&
               AppLanguage::current() == language && search->placeholderText() == label &&
               search->accessibleName() == label && preserved(),
               "Ctrl+F from the filter focuses the empty localized photo search")) return false;
    std::fprintf(stderr, "REVIEW_FIND PASS locale=%s rows=1->2 focus=1 selected=1 view=1\n", qPrintable(language));
    std::fflush(stderr);
    return true;
  };
  if(!output.isEmpty())QDir().mkpath(output);
  for(const auto theme:{UiTheme::Light,UiTheme::Dark}){AppTheme::applyTheme(*qobject_cast<QApplication*>(QCoreApplication::instance()),theme,false);
    for(const auto &language:AppLanguage::supported()){AppLanguage::apply(language,false);QApplication::processEvents();
      if(!check(table->model()->rowCount()==2&&filter->currentData()==QStringLiteral("registered")&&table->model()->index(0,0).data(Qt::UserRole).toJsonObject().value(QStringLiteral("id"))==stableId&&viewport->viewTarget()==target&&dialog.report()==report,"live language/theme changes preserve selection, filter, data and view"))return false;
      for(int width:{1080,560}){AppTheme::apply(*qobject_cast<QApplication*>(QCoreApplication::instance()),width==560?150:originalScale,false);dialog.resize(width,740);QApplication::processEvents();if(!check(dialog.width()==width&&locate->isVisible()&&restore->isVisible()&&groups->isVisible(),"normal and narrow 150-percent native windows keep controls available"))return false;
        if(!output.isEmpty()&&!dialog.grab().save(QDir(output).filePath(QStringLiteral("reconstruction-review-%1-%2-%3.png").arg(language,theme==UiTheme::Light?QStringLiteral("light"):QStringLiteral("dark")).arg(width))))return false;
      }
      if (theme == UiTheme::Dark && !findPhoto(language)) return false;
    }
  }
  AppLanguage::apply(originalLanguage,false);AppTheme::apply(*qobject_cast<QApplication*>(QCoreApplication::instance()),originalScale,false);AppTheme::applyTheme(*qobject_cast<QApplication*>(QCoreApplication::instance()),originalTheme,false);
  groups->setCurrentIndex(groups->findData(QStringLiteral("distorted/sparse/1")));
  if(!check(wait([&]{return !dialog.busy()&&dialog.report().value(QStringLiteral("registeredCount")).toInt()==5;})&&dialog.report().value(QStringLiteral("trainingCount")).toInt()==2&&dialog.report().value(QStringLiteral("actualTrainingGroup"))==QStringLiteral("sparse/0"),"inspecting another component does not change the training component or subset"))return false;
  search->setFocus(Qt::OtherFocusReason);
  if (!check(search->hasFocus() && search->text().isEmpty(), "empty photo search has focus")) return false;
  reviewKey(Qt::Key_Escape);
  if (!check(!dialog.isVisible() && dialog.result() == QDialog::Rejected,
             "Escape on empty photo search still rejects the review dialog")) return false;
  dialog.close();if(!check(snapshot(temp.path())==before,"all original images, models and dataset files remain byte-identical"))return false;
  // An old report must not drive a different context; repeated inspection and
  // hide cancel old QProcess/image callbacks, even when delivered late.
  ReconstructionReviewDialog cancelled(temp.path(),python,backend,QProcessEnvironment::systemEnvironment());
  if (!check(closePendingReview(cancelled),
             "closing releases the review helper after exit without publishing a late result")) return false;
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
  if (!check(requests==method->count()&&snapshot(temp.path())==before,"shared entry emits observation requests only; no task or source write"))return false;
  return true;
}
}
#include "DiagnosticReviewSmoke.h"
bool runReconstructionReviewSmokeTest(const QString &python,const QString &backend) {
  const auto diagnosticFrames=qEnvironmentVariable("GSW_DIAGNOSTICS_EVIDENCE");
  if (!diagnosticFrames.isEmpty()) return diagnosticReviewSmoke(python,backend,diagnosticFrames);
  const auto fixtureRoot=qEnvironmentVariable("GSW_RECONSTRUCTION_REVIEW_ROOT",QDir(backend).filePath(QStringLiteral(".tmp/reconstruction-review-fixtures")));
  if(!QDir().mkpath(fixtureRoot))return false;
  if (!check(nearVerticalReviewCamera(), "near-vertical camera keeps tilt, image up and optical center at both poles")) return false;
  if (!timedReview("camera-cards", [&] { return cameraCardScaleWitness(fixtureRoot); })) return false;
  if (!timedReview("dense-overview", [&] { return denseCameraOverviewWitness(fixtureRoot); })) return false;
  const auto layoutEvidence = qEnvironmentVariable("GSW_REVIEW_LAYOUT_EVIDENCE");
  const auto output = qEnvironmentVariable("GSW_SMOKE_OUTPUT_DIR");
  if (!timedReview("review-dialogs", [&] {
        return reviewDialogs(fixtureRoot, python, backend, layoutEvidence, output);
      })) return false;
  if (!layoutEvidence.isEmpty()) return true;
  // Each independent window owns its project. Preserve all failures while
  // allowing the other backend and mode to retain their visual evidence.
  const bool volumeWhole = timedReview("3dgs-whole", [&] {
    return completedCheckpointPhotos(fixtureRoot, python, output, QStringLiteral("3dgs"), false, false, true);
  });
  const bool surfelWhole = timedReview("2dgs-whole", [&] {
    return completedCheckpointPhotos(fixtureRoot, python, output, QStringLiteral("2dgs"), false, false, true);
  });
  const bool gallery = timedReview("gallery", [&] {
    return mainCameraPhotos(fixtureRoot, python, output);
  });
  const bool volumeOriginal = timedReview("3dgs-original", [&] {
    return completedCheckpointPhotos(fixtureRoot, python, output, QStringLiteral("3dgs"));
  });
  const bool surfelOriginal = timedReview("2dgs-original", [&] {
    return completedCheckpointPhotos(fixtureRoot, python, output, QStringLiteral("2dgs"));
  });
  const bool volumeDepth = timedReview("3dgs-depth", [&] {
    return completedCheckpointPhotos(fixtureRoot, python, output, QStringLiteral("3dgs"), true);
  });
  const bool surfelDepth = timedReview("2dgs-depth", [&] {
    return completedCheckpointPhotos(fixtureRoot, python, output, QStringLiteral("2dgs"), true);
  });
  const bool volumeNoOverlap = timedReview("3dgs-no-overlap", [&] {
    return completedCheckpointPhotos(fixtureRoot, python, output, QStringLiteral("3dgs"), false, true);
  });
  const bool surfelNoOverlap = timedReview("2dgs-no-overlap", [&] {
    return completedCheckpointPhotos(fixtureRoot, python, output, QStringLiteral("2dgs"), false, true);
  });
  return volumeWhole && surfelWhole && gallery && volumeOriginal && surfelOriginal &&
      volumeDepth && surfelDepth && volumeNoOverlap && surfelNoOverlap;
}
}
