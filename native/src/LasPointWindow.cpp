#include "MainWindow.h"
#include "AppLanguage.h"
#include "LasPointProcess.h"
#include <QEventLoop>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QProgressDialog>
#include <QScopedValueRollback>
#include <QStatusBar>
#include <QTimer>
#include <QtConcurrent>
#include <atomic>

namespace gsw {
bool MainWindow::importLasFile(const QString &path,bool append){
  QScopedValueRollback guard(mPointImportActive,true);const auto root=mWorkspace.rootPath();
  lidar::ImportResult result;
  {
    // setValue(0) can arm Qt's delayed show timer. Destroy the dialog before
    // an error or confirmation starts another modal event loop.
    std::atomic_bool cancel{false};
    std::atomic_int percent{0};
    QProgressDialog dlg(this);
    dlg.setObjectName(QStringLiteral("lasPointImportProgress"));
    AppLanguage::bind(&dlg,"windowTitle",AppLanguage::source("导入 LAS/LAZ 点云"));
    AppLanguage::bind(&dlg,"labelText",AppLanguage::source("正在保存测量数据并生成点云工作副本…"));
    dlg.setWindowModality(Qt::WindowModal);
    dlg.setRange(0,100);
    dlg.setMinimumDuration(0);
    dlg.setAutoClose(false);
    dlg.setAutoReset(false);
    QFutureWatcher<lidar::ImportResult> watcher;
    QEventLoop loop;
    QTimer timer;
    connect(&dlg,&QProgressDialog::canceled,&timer,[&]{cancel=true;timer.stop();});
    connect(&watcher,&QFutureWatcher<lidar::ImportResult>::finished,&loop,&QEventLoop::quit);
    connect(&timer,&QTimer::timeout,&dlg,[&]{dlg.setValue(percent.load());});
    const auto language=AppLanguage::current();
    watcher.setFuture(QtConcurrent::run([&,root,path,language]{
      return lidar::importIsolated(path,root,language,[&](int p){percent=p;return cancel.load();});
    }));
    timer.start(60);
    dlg.show();
    if(!watcher.isFinished())loop.exec();
    timer.stop();
    result=watcher.result();
    if(cancel||result.cancelled||dlg.wasCanceled())return false;
  }
  if(!result.ok||!result.stage){showError(QCoreApplication::translate("Workbench","无法导入 LAS/LAZ 点云"),result.error);return false;}
  if(root!=mWorkspace.rootPath()||mProcessSupervisor.isRunning()||(!append&&!confirmDiscardSceneEdits()))return false;
  QString error;if(!mWorkspace.adoptLasPointCloud(result.path,result.metadata,append,!(append&&mViewport->hasUnsavedSceneEdits()),&error)){
    showError(QCoreApplication::translate("Workbench","无法导入 LAS/LAZ 点云"),error);return false;}
  result.stage->setAutoRemove(false);
  const auto msg=QCoreApplication::translate("Workbench","已导入 %1：%2 个点，源文件未修改。").arg(QFileInfo(path).fileName()).arg(result.metadata.value("pointCount").toInteger());
  appendTaskEvent(msg);statusBar()->showMessage(msg,7000);return true;
}
} // namespace gsw
