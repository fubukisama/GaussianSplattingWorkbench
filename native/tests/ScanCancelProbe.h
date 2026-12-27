// Included only by the standalone ScanImportUiTests executable. The two
// observers below forward every production callback and result unchanged.
#pragma once
#include "E57Import.h"
#include "PtxImport.h"
#include <QSemaphore>
#include <atomic>
#include <mutex>

namespace {
struct CancelTrace final : Monitor {
  QString mode;
  QElapsedTimer clock;
  QJsonArray timeline;
  std::mutex lock;
  QSemaphore resume;
  std::atomic_int checkpoint{-1};
  int presses=0, signalsSeen=0, refused=0, workers=0, staged=0;
  bool interrupted=false, decoded=false;
  qint64 displayed=-1;
  QJsonObject atClick;
  QString manifestAtClick;

  qint64 record(const QString &event, int value=-1) {
    std::lock_guard guard(lock);
    const auto us=clock.nsecsElapsed()/1000;
    timeline.append(QJsonArray{us,event,value});
    // require() exits immediately. Preserve the prefix of a failed trace.
    std::fprintf(stderr,"trace %lld %s %d\n",static_cast<long long>(us),qPrintable(event),value);
    return us;
  }
  void waitForUi(int p) {
    record("reader.wait",p);
    checkpoint.store(p);
    require(resume.tryAcquire(1,10000),"no matching visible cancel button within ten seconds");
    record("reader.resume",p);
  }
  bool eventFilter(QObject *obj,QEvent *event) override {
    const auto prior=shown;
    if(Monitor::eventFilter(obj,event))return true;
    if(event->type()==QEvent::Hide&&obj==current)record("dialog.hide");
    if(shown==prior)return false;
    record("dialog.show");
    auto *button=current->findChild<QPushButton *>();
    require(button,"cancel button exists");
    connect(button,&QPushButton::pressed,this,[this]{++presses;record("button.pressed");});
    connect(current,&QProgressDialog::canceled,this,[this]{++signalsSeen;record("dialog.canceled");});
    connect(current->findChild<QProgressBar *>(),&QProgressBar::valueChanged,this,[this](int p){
      const auto us=record("dialog.value",p);
      if((mode=="checkpoint"&&p>=90&&p<100)||(mode=="handoff"&&p==100))displayed=us;
    });
    return false;
  }
  void operate(WorkspaceDocument &doc) {
    auto *modal=QApplication::activeModalWidget();
    if(auto *box=qobject_cast<QMessageBox *>(modal)) {
      require(box->objectName()=="ptxFormatChoice","unexpected import message");
      box->findChild<QPushButton *>("ptxAcceptCyclone")->click();
      return;
    }
    if(clicked||displayed<0||clock.nsecsElapsed()/1000-displayed<38000)return;
    const int p=checkpoint.load();
    if(p<0||!current||modal!=current||current->value()!=p)return;
    require(current->isVisible()&&!current->wasCanceled(),"live modal progress");
    auto *button=current->findChild<QPushButton *>();
    require(button&&button->isEnabled()&&button->isVisible(),"enabled visible cancel button");
    const auto dirs=stages(doc);
    require(dirs.size()==1,"only one pending scan");
    staged=QDir(QDir(doc.rootPath()).filePath(dirs.first())).entryList({"station-*.ply"},QDir::Files).size();
    atClick=doc.sceneCollectionJson();
    manifestAtClick=digest(doc.workingManifestPath());
    record("layers.before.click",int(doc.sceneObjects().size()));
    record("staged.stations",staged);
    clicked=ms();
    record("button.click",p);
    button->click();
    require(presses==1&&signalsSeen==1&&current->wasCanceled(),"one real Qt cancellation");
    record("button.return");
    resume.release();
  }
};

// Only one foreground scan is instrumented per process. Retry takes the
// ordinary route. The worker never touches a widget or forces a stop value.
std::atomic<CancelTrace *> activeTrace{nullptr};
template<typename Reader>
auto observeScan(Reader reader,const QString &path,const QString &root,
                 const std::function<bool(int)> &next) {
  auto *t=activeTrace.load();
  if(!t)return reader(path,root,next);
  require(QThread::currentThread()!=qApp->thread()&&next&&++t->workers==1,"one real reader thread");
  t->record("reader.begin");
  auto result=reader(path,root,[&](int p) {
    const bool keep=next(p);
    if(!keep) {
      ++t->refused;
      t->record("callback.stop",p);
    } else if(t->mode=="checkpoint"&&p>=90&&p<100&&t->checkpoint.load()<0) {
      // The window has this real percentage. Synchronize the *next* reader
      // poll with the button event, never synthesize progress or cancellation.
      t->waitForUi(p);
    }
    return keep;
  });
  t->interrupted=result.cancelled&&result.error.isEmpty()&&!result.stage&&result.layers.isEmpty();
  t->decoded=!result.cancelled&&result.error.isEmpty()&&result.stage&&!result.layers.isEmpty();
  t->record(t->interrupted?"reader.canceled":t->decoded?"reader.decoded":"reader.failed",
            int(result.layers.size()));
  if(t->mode=="handoff"&&t->decoded)t->waitForUi(100);
  t->record("reader.return");
  return result;
}
} // namespace

namespace gsw::ptx {
Result observeCyclone(const QString &path,const QString &root,const std::function<bool(int)> &next) {
  return observeScan(readCyclone,path,root,next);
}
}
namespace gsw {
E57ImportResult observeE57(const QString &path,const QString &root,const std::function<bool(int)> &next) {
  return observeScan(readE57Stations,path,root,next);
}
}

namespace {
QJsonObject checkCancellation(MainWindow &win,WorkspaceDocument &doc,NativeViewport &view,
                              QAction *open,const QDir &home,const QString &model,const QString &path,
                              const QString &fmt,const QString &mode,bool many) {
  const auto project=doc.projectFilePath(),root=doc.rootPath(),manifest=digest(doc.workingManifestPath());
  const auto first=doc.sceneObjects().first();
  const auto initial=doc.sceneCollectionJson();
  const auto prefix=home.filePath("prefix.ply"),suffix=home.filePath("suffix.ply");
  require(QFile::copy(model,prefix)&&QFile::copy(model,suffix)&&stages(doc).isEmpty(),"clean fixture");
  // Save As creates a new project-owned extraction, so compare the
  // original working layer by digest against the *current* copy.
  const auto sources=[&] {
    return QStringList{digest(project),digest(model),digest(doc.sceneObjects().first().path),digest(prefix),digest(path),digest(suffix)};
  };
  const auto original=sources();
  if(!many) {
    for(int i=0;i<90&&!view.hasEditableScene();++i)drain(50);
    require(view.hasEditableScene(),"editable wall");
    view.setEditToolsLocked(false);
    view.clearSelection();
    view.invertSelection();
    view.deleteSelection();
    require(view.hasUnsavedSceneEdits()&&view.modelExportOptions().deletedVertices.count(true)==4,
            "four pending point deletions");
  }
  const auto deleted=view.modelExportOptions().deletedVertices;
  const auto history=view.editHistory();
  const auto position=view.editHistoryPosition();
  const auto preserved=[&] {
    const auto rows=doc.sceneObjects();
    require(!rows.isEmpty()&&first.id==doc.activeSceneId()&&first.id==rows.first().id&&
            first.path==rows.first().path&&first.translation==rows.first().translation&&
            first.rotation==rows.first().rotation&&first.scale==rows.first().scale&&
            first.visible==rows.first().visible&&doc.rootPath()==root&&doc.projectFilePath()==project,
            "original active layer and project");
    require(sources()==original&&view.hasUnsavedSceneEdits()==!many&&
            view.modelExportOptions().deletedVertices==deleted&&view.editHistory()==history&&
            view.editHistoryPosition()==position,"source hashes, edits and undo history");
  };
  const bool finish=mode=="finished";
  CancelTrace t;
  t.mode=mode;
  t.window=&win;
  t.clock.start();
  QTimer timer;
  timer.setTimerType(Qt::PreciseTimer);
  QObject::connect(&timer,&QTimer::timeout,&t,[&]{t.operate(doc);});
  qApp->installEventFilter(&t);
  activeTrace.store(&t);
  t.record("drop.begin");
  timer.start(5);
  drop(view,many?QStringList{path}:QStringList{prefix,path,suffix});
  const auto returned=t.record("drop.return",int(doc.sceneObjects().size()));
  timer.stop();
  activeTrace.store(nullptr);
  qApp->removeEventFilter(&t);
  const auto status=win.statusBar()->currentMessage();
  if(finish) {
    // A late attempt has no target. Never turn a missed click into a pass
    // in the two cancellation cases.
    t.record("intent.after.return");
    require(!t.current&&!win.findChild<QProgressDialog *>(fmt+"ImportProgress")&&
            !t.presses&&!t.signalsSeen&&!t.clicked,"no cancel control after completion");
  }
  require(t.start&&t.hidden&&t.shown==1&&t.workers==1&&!t.reshow&&!t.updatesAfterCancel&&
          !t.paintedAfterCancel,"one dialog and no progress after cancel");
  if(!finish) {
    require(t.clicked&&t.presses==1&&t.signalsSeen==1,"cancel reached window");
    require(doc.sceneCollectionJson()==t.atClick&&digest(doc.workingManifestPath())==t.manifestAtClick,
            "cancel preserves the completed prefix and manifest exactly");
    if(mode=="checkpoint")
      require(t.staged>=(many?800:12)&&t.staged<(many?1024:16)&&t.refused==1&&t.interrupted,
              "actual reader stopped with partial staging");
    else require(t.staged==16&&!t.refused&&t.decoded,"reader completed before window cancellation");
  } else require(t.decoded&&!t.refused,"reader completed normally");
  const int files=finish?3:many?0:1;
  const auto label=[](const char *key){return QCoreApplication::translate("Workbench",key);};
  require(status.contains(label("已追加 %1 / %2 个模型文件").arg(files).arg(many?1:3))&&
          (finish||status.contains(label("第 %1 个文件未导入。已保留此前的图层，后续文件未处理。").arg(files+1))),
          "correct completed files and stopping point");
  preserved();
  const auto kept=doc.sceneObjects();
  require(stages(doc).size()==(finish?1:0)&&kept.size()==(finish?19:many?1:2),
          "no partial layers or abandoned stage");
  t.record("drop.checked",int(stages(doc).size()));
  if(many) {
    require(doc.sceneCollectionJson()==initial&&!doc.isModified()&&digest(doc.workingManifestPath())==manifest,
            "unchanged clean scene and working manifest");
  } else {
    require(doc.isModified()&&kept[1].path==prefix&&(!finish||kept.last().path==suffix),
            "only the expected prefix and suffix were imported");
    if(!finish) {
      t.record("retry.begin");
      timer.start(5);
      drop(view,{path});
      timer.stop();
      t.record("retry.return");
      preserved();
    }
    const auto rows=doc.sceneObjects();
    require(rows.size()==(finish?19:18)&&stages(doc).size()==1&&rows[1].id==kept[1].id&&
            rows[1].path==prefix,"same input accepted exactly once");
    QList<SceneObject> scans{rows.first()};
    scans.append(rows.mid(2,16));
    verifyStations(scans,fmt,16,digest(path));
    const auto copy=home.filePath("checked.gsw");
    QStringList hashes;
    QSet<QString> ids,paths;
    for(const auto &row:rows){hashes<<digest(row.path);ids<<row.id;paths<<row.path;}
    require(ids.size()==rows.size()&&paths.size()==rows.size(),"unique layers and files");
    choose(action(win,"saveProjectAsAction"),copy);
    require(doc.projectFilePath()==copy&&!doc.isModified(),"Save As with edits");
    t.record("save.return");
    choose(open,copy);
    drain(300);
    const auto reopened=doc.sceneObjects();
    t.record(QFileInfo::exists(first.path)?"old.copy.present":"old.copy.released");
    require(doc.projectFilePath()==copy&&reopened.size()==rows.size()&&doc.activeSceneId()==first.id&&
            view.modelExportOptions().deletedVertices==deleted&&sources()==original,"reopened edits and inputs");
    for(int i=0;i<rows.size();++i) {
      const auto &a=rows[i],&b=reopened[i];
      require(a.id==b.id&&a.translation==b.translation&&a.rotation==b.rotation&&a.scale==b.scale&&
              a.visible==b.visible&&a.textCloud==b.textCloud&&a.e57Station==b.e57Station&&
              hashes[i]==digest(b.path),"reopened identity, provenance and bytes");
    }
    t.record("reopen.checked",int(view.modelExportOptions().deletedVertices.count(true)));
  }
  t.record("verified");
  return {{"timeline_us",t.timeline},{"profile",many?"late":"gate"},{"mode",mode},{"format",fmt},
          {"status",status},{"files",files},{"layers",kept.size()},{"staged",t.staged},
          {"clicks",t.presses},{"canceled_signals",t.signalsSeen},{"stop_callbacks",t.refused},
          {"reader_canceled",t.interrupted},{"reader_decoded",t.decoded},{"source_sha256",original[4]},
          {"drop_us",returned},{"save_reopen",!many},{"unchanged_sources",true}};
}
} // namespace
