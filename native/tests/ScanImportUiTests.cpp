// Standalone, opt-in QA. Use only the synthetic directory produced by --generate.
// Replaces main.cpp in a separate test build. No production hooks.
#include "AppLanguage.h"
#include "MainWindow.h"
#include <E57SimpleWriter.h>
#include <QtWidgets>
#include <QOpenGLFunctions>
#include <QOpenGLContext>
#include <bit>
#include <QtEndian>
#include <chrono>
#include <cstdio>
#include <thread>
#include <vector>

namespace {
using namespace gsw;
void require(bool ok,const char *message) {
  if(!ok) { std::fprintf(stderr,"FAIL %s\n",message); std::exit(2); }
}
QString digest(const QString &path) {
  QFile f(path);
  QCryptographicHash h(QCryptographicHash::Sha256);
  require(f.open(QIODevice::ReadOnly)&&h.addData(&f),"read for SHA-256");
  return QString::fromLatin1(h.result().toHex());
}
void put(const QString &path,const QByteArray &data) {
  QFile f(path);
  require(f.open(QIODevice::WriteOnly|QIODevice::NewOnly)&&f.write(data)==data.size(),"exclusive write");
}
void generate(const QDir &out,const QString &tag,int scans,int n,bool emptyLast=false) {
  const QString path=out.filePath(tag+".e57");
  require(!QFileInfo::exists(path),"new E57 path");
  e57::Writer writer(path.toUtf8().toStdString(),e57::WriterOptions{});
  QFile ptx(out.filePath(tag+".ptx"));
  require(ptx.open(QIODevice::NewOnly|QIODevice::WriteOnly),"new PTX path");
  std::vector<double> x(n),y(n),z(n),v(n);
  std::vector<uint16_t> r(n),g(n),b(n);
  std::vector<int8_t> hole(n),noI(n),noRgb(n);
  for(int s=0;s<scans;++s) {
    e57::Data3D a;
    a.name="Wall "+std::to_string(s+1);
    a.pointCount=n;
    a.pose.translation.x=10+s;
    auto &f=a.pointFields;
    f.cartesianXField=f.cartesianYField=f.cartesianZField=f.cartesianInvalidStateField=true;
    f.isIntensityInvalidField=f.intensityField=true;
    f.colorRedField=f.colorGreenField=f.colorBlueField=f.isColorInvalidField=true;
    f.intensityNodeType=f.pointRangeNodeType=e57::NumericalNodeType::Double;
    a.colorLimits.colorRedMaximum=a.colorLimits.colorGreenMaximum=a.colorLimits.colorBlueMaximum=255;
    const auto t=QByteArray::number(10+s);
    QByteArray grid="16\n"+QByteArray::number(n/16)+"\n"+t+
      " 0 0\n1 0 0\n0 1 0\n0 0 1\n1 0 0 0\n0 1 0 0\n0 0 1 0\n"+t+" 0 0 1\n";
    for(int i=0;i<n;++i) {
      x[i]=i%16*.125; y[i]=1.; z[i]=i/16*.125;
      v[i]=(i%9)*.125; r[i]=120; g[i]=80; b[i]=150;
      hole[i]=i%97==3 || (emptyLast&&s==scans-1);
      noI[i]=i%17==4; noRgb[i]=i%19==5;
      if(hole[i]) grid+="0 0 0 0 0 0 0\n";
      else grid+=QByteArray::number(x[i])+" 1 "+QByteArray::number(z[i])+' '+QByteArray::number(v[i])+
                 (noRgb[i]?" 0 0 0\n":" 120 80 150\n");
    }
    require(ptx.write(grid)==grid.size(),"write PTX");
    e57::Data3DPointsDouble p;
    p.cartesianX=x.data();p.cartesianY=y.data();p.cartesianZ=z.data();
    p.intensity=v.data();p.cartesianInvalidState=hole.data();p.isIntensityInvalid=noI.data();
    p.colorRed=r.data();p.colorGreen=g.data();p.colorBlue=b.data();p.isColorInvalid=noRgb.data();
    writer.WriteData3DData(a,p);
  }
  writer.Close();
}
void drain(int ms) {
  QEventLoop wait;
  QTimer::singleShot(ms,&wait,&QEventLoop::quit);
  wait.exec();
}
QAction *action(MainWindow &w,const char *name) {
  auto *a=w.findChild<QAction *>(name);
  require(a&&a->isEnabled(),"menu item available");
  return a;
}
void choose(QAction *item,QString path) {
  QTimer::singleShot(75,qApp,[path]{
    auto *d=qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
    require(d,"file chooser");
    if(path.isEmpty()) return d->reject();
    auto *edit=d->findChild<QLineEdit *>("fileNameEdit");
    require(edit,"file name");
    edit->setText(path);
    QTimer::singleShot(80,d,[d]{QMetaObject::invokeMethod(d,"accept");});
    QTimer::singleShot(3500,d,[d]{d->reject();});
  });
  item->trigger();
}
void drop(QWidget &target,const QStringList &paths) {
  QMimeData mime;
  QList<QUrl> urls;
  for(const QString &s:paths)urls.append(QUrl::fromLocalFile(s));
  mime.setUrls(urls);
  QPoint p=target.rect().center();
  QDragEnterEvent enter(p,Qt::CopyAction,&mime,Qt::LeftButton,Qt::NoModifier);
  QApplication::sendEvent(&target,&enter);
  QDropEvent event(QPointF(p),Qt::CopyAction,&mime,Qt::LeftButton,Qt::NoModifier);
  QApplication::sendEvent(&target,&event);
  require(enter.isAccepted()&&event.isAccepted()&&event.dropAction()==Qt::CopyAction,"Qt copy drop accepted");
}
using Clock=std::chrono::steady_clock;
qint64 ms() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
}
qint64 memory(const QByteArray &field) {
  QFile status("/proc/self/status");
  if(status.open(QFile::ReadOnly))
    for(const auto &line:status.readAll().split('\n'))
      if(line.startsWith(field+':'))return line.simplified().split(' ').at(1).toLongLong();
  return -1;
}
// Probe event dispatch without invoking any action. Window modality still
// prevents ordinary workspace edits while the import dialog is open.
struct Monitor:QObject {
  QWidget *window=nullptr;
  QPointer<QProgressDialog> current;
  QString title;
  int shown=0,errors=0;
  qint64 start=0,hidden=0,modified=0,end=0,clicked=0;
  QJsonArray values,events;
  int reshow=0,updatesAfterCancel=0,paintedAfterCancel=0;
  qint64 ready=0;
  QList<QPair<qint64,qint64>> delivered;
  bool eventFilter(QObject *obj,QEvent *event) override {
    if(obj==window&&event->type()==QEvent::KeyRelease) {
      auto *key=static_cast<QKeyEvent *>(event);
      if(key->key()==Qt::Key_F24) {
        delivered.append({qint64(key->timestamp()),ms()});
        return true;
      }
    }
    if(event->type()==QEvent::Paint&&clicked&&hidden&&obj==current&&current->isVisible())++paintedAfterCancel;
    if(event->type()!=QEvent::Show&&event->type()!=QEvent::Hide)return false;
    const auto name=obj->objectName();
    if(name!="ptxImportProgress"&&name!="e57ImportProgress")return false;
    auto *progress=qobject_cast<QProgressDialog *>(obj);
    if(!progress)return false;
    events.append(QJsonArray{start?ms()-start:0,event->type()==QEvent::Hide?"hide":"show",progress->isVisible()});
    if(event->type()==QEvent::Show&&clicked&&hidden)++reshow;
    if(event->type()==QEvent::Hide)hidden=ms();
    else {
      if(current==progress)return false;
      current=progress;
      title=progress->windowTitle();
      ++shown;
      if(!start)start=ms();
      auto *bar=progress->findChild<QProgressBar *>();
      require(bar,"progress bar");
      connect(bar,&QProgressBar::valueChanged,this,[this](int value){
        if(!ready&&value>=70&&value<100)ready=ms();
        if(clicked)++updatesAfterCancel;
        values.append(QJsonArray{ms()-start,value});
      });
    }
    return false;
  }
};
// Exact decoded content, including display-independent scanner channels.
// This runs after the timing interval. Every measurement record is checked.
QString verifyStations(const QList<SceneObject> &layers,const QString &fmt,int n,const QString &source) {
  QCryptographicHash combined(QCryptographicHash::Sha256);
  const bool ptx=fmt=="ptx";
  for(int j=1;j<layers.size();++j) {
    const auto &layer=layers.at(j);
    const auto meta=ptx?layer.textCloud:layer.e57Station;
    const auto scan=ptx?meta["ptxSource"].toObject():meta;
    require(scan["index"].toInt()==j&&scan.value(ptx?"scannerPosition":"translationMetres").toArray()==
            QJsonArray{9+j,0,0},"station order and pose");
    if(ptx) {
      require(scan["sourceUnit"]=="m"&&scan["sourceSha256"]==source&&meta["sourceSha256"]==source&&
              scan["sourceCellCount"].toInteger()==n&&scan["pointMatrixRows"].toArray().last().toArray()==
              QJsonArray{9+j,0,0,1},"PTX source and point transform");
    } else require(scan["sourcePointCount"].toInteger()==n&&scan["rotationWxyz"].toArray()==QJsonArray{1,0,0,0},
                   "E57 pose and source count");
    combined.addData(digest(layer.path).toLatin1());
    QFile file(layer.path);
    require(file.open(QFile::ReadOnly),"open working copy");
    QByteArray line;
    bool metres=false;
    do {
      line=file.readLine();
      require(!line.isEmpty(),"PLY header");
      metres|=line=="comment unit m\n";
    } while(line!="end_header\n");
    const auto data=file.readAll();
    const auto real=[](const char *p){return std::bit_cast<double>(qFromLittleEndian<quint64>(p));};
    const int stride=ptx?90:62;
    int kept=0,valid=0,colors=0;
    for(int i=0;i<n;++i) {
      if(i%97==3)continue;
      require(qsizetype(kept+1)*stride<=data.size(),"complete scan row");
      const char *p=data.constData()+kept*stride;
      const auto x=i%16*.125,z=i/16*.125;
      const bool rgb=i%19!=5,iv=ptx||i%17!=4;
      const double scale=ptx&&!rgb?0.:1.;
      require(real(p)==x+9+j&&real(p+8)==1&&real(p+16)==z,"once-transformed double coordinates");
      require(real(p+27)==120*scale&&real(p+35)==80*scale&&real(p+43)==150*scale&&bool(p[51])==rgb,
              "raw and missing color");
      require(real(p+52)==(i%9)*.125&&bool(p[60])==iv&&bool(p[61])==iv,"raw intensity, valid zero, missing value");
      if(ptx) require(real(p+62)==x&&real(p+70)==1&&real(p+78)==z&&qFromLittleEndian<quint32>(p+86)==quint32(i),
                      "PTX local coordinates and cell order");
      ++kept;
      valid+=iv;
      colors+=rgb;
    }
    require(metres&&kept==layer.vertexCount&&kept*stride==data.size()&&meta["pointCount"].toInteger()==kept&&
            meta["validIntensityCount"].toInteger()==valid,"units, lengths and valid samples");
    if(ptx)require(scan["missingCells"].toInteger()==n-kept&&meta["validColorCount"].toInteger()==colors,
                   "PTX holes and colors");
  }
  return QString::fromLatin1(combined.result().toHex());
}

bool askClose(MainWindow &win,bool accept) {
  QTimer timer;
  bool seen=false;
  QObject::connect(&timer,&QTimer::timeout,[&]{
    auto *box=qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
    if(!box)return;
    require(box->objectName()=="exitConfirmationDialog","quit confirmation");
    for(auto *button:box->buttons()) {
      if(box->buttonRole(button)==(accept?QMessageBox::AcceptRole:QMessageBox::RejectRole)) {
        seen=true;
        button->click();
        return;
      }
    }
  });
  timer.start(30);
  const bool closed=win.close();
  require(seen,"explicit close decision");
  return closed;
}

QStringList stages(const WorkspaceDocument &doc) {
  return QDir(doc.rootPath()).entryList({"e57-stations-*","ptx-stations-*"},QDir::Dirs|QDir::NoDotAndDotDot);
}
#ifdef GSW_SCAN_CANCEL_QA
} // namespace
#include "ScanCancelProbe.h"
namespace {
#endif
QJsonObject exercise(const QDir &assets,const QString &profile,const QString &fmt,const QString &mode,const QString &language) {
  QTemporaryDir temp;
  QDir home(temp.path());
  require(temp.isValid()&&home.mkpath("cache")&&home.mkpath("work"),"temporary project");
  qputenv("GSW_UNTITLED_ROOT",home.filePath("cache").toUtf8());
  const auto model=home.filePath("wall.ply"),project=home.filePath("first.gsw");
  put(model,"ply\nformat ascii 1.0\ncomment unit m\nelement vertex 4\nproperty float x\nproperty float y\n"
            "property float z\nend_header\n0 0 0\n2 0 0\n2 0 3\n0 0 3\n");
  QString error;
  {
    WorkspaceDocument doc;
    require(doc.createUntitled(home.filePath("work"),"Wall",&error)&&doc.addScenePath(model,&error)&&
            !doc.sceneObjects().isEmpty(),"seed layer");
    auto wall=doc.sceneObjects().first();
    wall.translation={2,0,0};
    wall.scale={1,2,1};
    require(doc.setSceneObjectTransforms({wall},&error)&&doc.save(project,&error),"untouched original project");
  }
  const auto initialHash=digest(project),originalModel=digest(model);
  const QString small=assets.filePath("small."+fmt),smallHash=digest(small);
  const QString path=assets.filePath(profile+'.'+fmt),sourceHash=digest(path);
  const QString second=assets.filePath("empty-last."+fmt),otherHash=digest(second);
  MainWindow win;
  auto *doc=win.findChild<WorkspaceDocument *>();
  auto *viewport=win.findChild<NativeViewport *>();
  require(doc&&viewport,"main window");
  win.resize(1050,730);
  win.show();
  drain(240);
  QAction *open=nullptr;
  for(auto *a:win.findChildren<QAction *>())if(a->shortcut()==QKeySequence::Open)open=a;
  require(open,"Open menu");
  choose(open,project);
  drain(360);
  require(doc->projectFilePath()==project&&!doc->isModified()&&doc->sceneObjects().size()==1,"opened initial project");
  require(viewport->isValid(),"valid OpenGL viewport");
  viewport->makeCurrent();
  const auto renderer=QString::fromLatin1(reinterpret_cast<const char *>(
    viewport->context()->functions()->glGetString(GL_RENDERER)));
  viewport->doneCurrent();
#ifdef GSW_SCAN_CANCEL_QA
  if(mode=="checkpoint"||mode=="handoff"||mode=="finished") {
    auto result=checkCancellation(win,*doc,*viewport,open,home,model,path,fmt,mode,profile=="late");
    result["language"]=language;
    result["renderer"]=renderer;
    return result;
  }
#endif
  const auto before=doc->sceneCollectionJson();
  const auto first=doc->sceneObjects().first();
  const auto root=doc->rootPath();
  const auto originalStages=stages(*doc);
  const auto manifest=digest(doc->workingManifestPath());
  Monitor m;
  m.window=&win;
  qApp->installEventFilter(&m);
  QObject::connect(doc,&WorkspaceDocument::modifiedChanged,&m,[&](bool dirty){
    if(dirty&&!m.modified)m.modified=ms();
  });
  QTimer timer;
  timer.setTimerType(Qt::PreciseTimer);
  QObject::connect(&timer,&QTimer::timeout,[&]{
    auto *modal=QApplication::activeModalWidget();
    if(auto *box=qobject_cast<QMessageBox *>(modal)) {
      if(box->objectName()=="ptxFormatChoice")box->findChild<QPushButton *>("ptxAcceptCyclone")->click();
      else if(box->objectName()=="sceneImportChoiceDialog")box->findChild<QPushButton *>("appendSceneButton")->click();
      else {
        require(mode=="batch"&&box->icon()==QMessageBox::Critical,"second file reports a scan error");
        ++m.errors;
        box->accept();
      }
    } else if(auto *d=qobject_cast<QProgressDialog *>(modal)) {
      if(d->objectName()!="ptxImportProgress"&&d->objectName()!="e57ImportProgress")return;
      if((mode=="cancel"||mode=="retry")&&m.ready&&ms()-m.ready>=(mode=="retry"?0:38)&&d->value()<100&&!m.clicked) {
        m.clicked=ms();
        m.events.append(QJsonArray{m.clicked-m.start,"cancel",d->value()});
        d->findChild<QPushButton *>()->click();
      }
    }
  });
  timer.start(5);
  const auto rss=memory("VmRSS"),priorPeak=memory("VmHWM");
  const auto *keyboard=QInputDevice::primaryKeyboard();
  std::jthread sender([&](std::stop_token stop){
    while(!stop.stop_requested()) {
      auto *key=new QKeyEvent(QEvent::KeyRelease,Qt::Key_F24,Qt::NoModifier,0,0,0,QString(),false,1,keyboard);
      key->setTimestamp(ms());
      QCoreApplication::postEvent(&win,key);
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
  });
  if(mode=="batch")drop(*viewport,{path,second});
  else if(mode=="menu"||mode=="retry")choose(action(win,"importSceneAction"),path);
  else drop(*viewport,{path});
  m.end=ms();
  timer.stop();
  const auto peak=memory("VmHWM"),afterRss=memory("VmRSS");
  sender.request_stop();
  sender.join();
  QCoreApplication::sendPostedEvents(&win,QEvent::KeyRelease);
  qApp->removeEventFilter(&m);
  if(mode=="batch")require(win.statusBar()->currentMessage().contains(
      QCoreApplication::translate("Workbench","已追加 %1 / %2 个模型文件").arg(1).arg(2)),"correct file count in drop summary");
  require(m.start&&m.hidden&&m.shown==(mode=="batch"?2:1),"actual import dialog lifecycle");
  const QStringList titles=fmt=="ptx"?
    QStringList{"导入 Cyclone PTX","Import Cyclone PTX","Cyclone PTX のインポート"}:
    QStringList{"导入 E57 多站扫描","Import E57 Scan Stations","E57 スキャンステーションをインポート"};
  require(m.title==titles.at(language=="zh_CN"?0:language=="en_US"?1:2),"translated scan progress title");
  const auto layers=doc->sceneObjects();
  require(digest(model)==originalModel&&digest(project)==initialHash&&digest(path)==sourceHash&&
          digest(second)==otherHash&&root==doc->rootPath()&&project==doc->projectFilePath(),"input hashes and project identity");
  require(first.id==layers.first().id&&first.path==layers.first().path&&first.visible==layers.first().visible&&
          first.translation==layers.first().translation&&first.rotation==layers.first().rotation&&
          first.scale==layers.first().scale,"preserved existing layer");
  require(m.errors==(mode=="batch"?1:0),"expected file errors");
  const bool clean=doc->sceneCollectionJson()==before&&!doc->isModified()&&
                   manifest==digest(doc->workingManifestPath())&&originalStages==stages(*doc);
  if(mode=="cancel"||mode=="retry") {
    if (!m.clicked || !clean) {
      std::fprintf(stderr, "Cancel observation: clicked=%d added=%lld stages=%lld modified=%d events=%s progress=%s\n",
          int(bool(m.clicked)), static_cast<long long>(layers.size() - 1),
          static_cast<long long>(stages(*doc).size() - originalStages.size()), int(doc->isModified()),
          QJsonDocument(m.events).toJson(QJsonDocument::Compact).constData(),
          QJsonDocument(m.values).toJson(QJsonDocument::Compact).constData());
    }
    require(m.clicked, "cancel button clicked before import finished");
    require(clean, "cancel with no layers, manifest edits or staging");
  }
  else {
    const int count=profile=="many"?384:profile=="small"?2:8;
    require(layers.size()==count+1&&doc->isModified()&&stages(*doc).size()==originalStages.size()+1,"whole file published once");
  }
  QList<qint64> times;
  for(auto pair:m.delivered)if(pair.first>=m.start&&pair.first<=m.end)times.append(pair.second-pair.first);
  std::sort(times.begin(),times.end());
  QJsonObject result{{"mode",mode},{"profile",profile},{"title",m.title},{"format",fmt},{"language",language},{"renderer",renderer},
    {"sha256",sourceHash},{"other_sha256",otherHash},{"small_sha256",smallHash},{"size",QFileInfo(path).size()},{"unchanged",clean},{"added",layers.size()-1},
    {"errors",m.errors},{"progress",m.values},{"events",m.events},{"reshow",m.reshow},{"updated_after_cancel",m.updatesAfterCancel},{"painted_after_cancel",m.paintedAfterCancel},{"rss_before_kib",rss},{"peak_before_kib",priorPeak},
    {"rss_after_kib",afterRss},{"peak_kib",peak},{"elapsed_ms",m.end-m.start},
    {"after_hide_ms",m.end-m.hidden},{"hide_to_dirty_ms",m.modified&&mode!="batch"?m.modified-m.hidden:-1},
    {"cancel_ms",m.clicked?m.end-m.clicked:-1},{"sent",times.size()},
    {"p95_ms",times.isEmpty()?-1:times[(times.size()*95-1)/100]},{"max_ms",times.isEmpty()?-1:times.last()}};
  const bool testSave=mode=="batch"||mode=="retry";
  const bool cancelled=mode=="cancel"||mode=="retry";
  if(mode=="retry") {
    timer.start(5);
    choose(action(win,"importSceneAction"),assets.filePath("small."+fmt));
    timer.stop();
    require(doc->sceneObjects().size()==3&&doc->isModified()&&m.errors==0,"successful new file after cancel");
  }
  const auto kept=doc->sceneObjects();
  if(!cancelled||mode=="retry") {
    const auto expectedHash=mode=="retry"?smallHash:sourceHash;
    const int n=profile=="dense"&&mode!="retry"?32768:32;
    const auto bytes=verifyStations(kept,fmt,n,expectedHash);
    result["working_sha256"]=bytes;
    if(testSave) {
      auto *saveAs=action(win,"saveProjectAsAction");
      const auto beforeSave=doc->sceneCollectionJson();
      choose(saveAs,{});
      require(doc->sceneCollectionJson()==beforeSave&&doc->projectFilePath()==project&&doc->isModified()&&
              digest(project)==initialHash,"cancel Save As");
      const auto copy=home.filePath("copy.gsw");
      choose(saveAs,copy);
      require(doc->projectFilePath()==copy&&!doc->isModified()&&digest(project)==initialHash,"Save As new file");
      action(win,"saveProjectAction")->trigger();
      require(!doc->isModified()&&!askClose(win,false)&&win.isVisible(),"save followed by cancelled close");
      choose(open,copy);
      const auto restored=doc->sceneObjects();
      require(restored.size()==kept.size()&&doc->projectFilePath()==copy&&verifyStations(restored,fmt,n,expectedHash)==bytes,
              "reopened PLY bytes and channels");
      for(int i=0;i<restored.size();++i) {
        const auto &a=kept[i],&b=restored[i];
        require(a.id==b.id&&a.visible==b.visible&&a.intensityView==b.intensityView&&a.translation==b.translation&&
                a.rotation==b.rotation&&a.scale==b.scale,"reopened identities, transforms and display state");
      }
      require(digest(model)==originalModel&&digest(project)==initialHash&&digest(path)==sourceHash&&
              digest(second)==otherHash&&digest(small)==smallHash,"all originals still unchanged");
      require(askClose(win,true),"confirmed close");
      result["save_close_reopen"]=true;
    }
  }
  drain(180);
  return result;
}
} // namespace

int main(int argc,char **argv) {
  QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
  QSurfaceFormat gl;
  gl.setVersion(3,3);gl.setProfile(QSurfaceFormat::CoreProfile);
  gl.setDepthBufferSize(24);gl.setStencilBufferSize(8);gl.setSamples(4);gl.setSwapInterval(1);
  QSurfaceFormat::setDefaultFormat(gl);
  QApplication app(argc,argv);
  app.setQuitOnLastWindowClosed(false);
  QStandardPaths::setTestModeEnabled(true);
  app.setOrganizationName("ScanImportTest");
  app.setApplicationName("ScanLab");
  const auto args=app.arguments();
  require(args.size()>=3,"arguments");
  const QDir assets(args[1]);
#ifdef GSW_SCAN_CANCEL_QA
  if(args[2]=="--generate-cancel") {
    require(!assets.exists()&&QDir().mkpath(assets.path()),"new cancellation fixtures");
    generate(assets,"small",2,32);
    generate(assets,"empty-last",2,32,true);
    generate(assets,"gate",16,16);
    generate(assets,"late",1024,16);
    put(assets.filePath(".synthetic"),"scan checks\n");
    return 0;
  }
#endif
  if(args[2]=="--generate") {
    require(!assets.exists()&&QDir().mkpath(assets.path()),"fresh synthetic root");
    generate(assets,"small",2,32);
    generate(assets,"empty-last",2,32,true);
    generate(assets,"many",384,32);
    generate(assets,"dense",8,32768);
    generate(assets,"late",1024,16);
    put(assets.filePath(".synthetic"),"scan checks\n");
    return 0;
  }
  require(args.size()==6&&assets.exists(".synthetic")&&gsw::AppLanguage::initialize(args[5]),"synthetic inputs and locale");
  const bool valid=
#ifdef GSW_SCAN_CANCEL_QA
                   (args[2]=="gate"&&(args[4]=="checkpoint"||args[4]=="handoff"||args[4]=="finished"))||
                   (args[2]=="late"&&args[4]=="checkpoint")||
#endif
                   (args[2]=="late"&&args[4]=="cancel")||(args[2]=="many"&&args[4]=="drop")||
                   (args[2]=="dense"&&(args[4]=="menu"||args[4]=="retry"))||(args[2]=="small"&&args[4]=="batch");
  require(valid&&(args[3]=="ptx"||args[3]=="e57"),"known synthetic test case");
  auto result=exercise(assets,args[2],args[3],args[4],args[5]);
  std::puts(QJsonDocument(result).toJson(QJsonDocument::Compact).constData());
  // Keep the observation on stdout even if the original timing-dependent bug occurs.
  return result["reshow"].toInt()||result["updated_after_cancel"].toInt()||result["painted_after_cancel"].toInt()?3:0;
}
