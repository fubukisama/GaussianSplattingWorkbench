#include "MainWindow.h"
#include "AppLanguage.h"
#include "E57Import.h"
#include <QCoreApplication>
#include <QEventLoop>
#include <QFutureWatcher>
#include <QProgressDialog>
#include <QScopedValueRollback>
#include <QTimer>
#include <QtConcurrent>
#include <atomic>

namespace gsw {
QString MainWindow::e57StationDetails(const QJsonObject &station) const {
  const auto values=[](const QJsonValue &v) {
    QStringList s; for(const auto &n:v.toArray())s<<QString::number(n.toDouble(),'g',17);
    return s.join(QStringLiteral(", "));
  };
  QString pose=station.value("poseProvided").toBool()
      ?QCoreApplication::translate("Workbench","站位（m）：%1；朝向（w, x, y, z）：%2")
         .arg(values(station.value("translationMetres")),values(station.value("rotationWxyz")))
      :QCoreApplication::translate("Workbench","文件未声明站位姿；使用单位变换。");
  if (station.value("pointFrame") == "scene")
    pose += QLatin1Char('\n') + QCoreApplication::translate("Workbench", "点已采用场景坐标。位姿信息仅描述原始扫描站。");
  return QCoreApplication::translate("Workbench","%1 · 扫描站 %2\n%3\n有效坐标：%4 / %5；有效强度：%6")
      .arg(station.value("sourceFile").toString()).arg(station.value("index").toInt()).arg(pose)
      .arg(station.value("pointCount").toInteger()).arg(station.value("sourcePointCount").toInteger())
      .arg(station.value("validIntensityCount").toInteger());
}

bool MainWindow::importE57File(const QString &filePath,bool append) {
  QScopedValueRollback<bool> importLock(mPointImportActive,true);
  const auto root=mWorkspace.rootPath();
  std::atomic_bool cancelled{false};std::atomic_int completed{0};
  QProgressDialog dialog(this);
  dialog.setObjectName(QStringLiteral("e57ImportProgress"));dialog.setWindowModality(Qt::WindowModal);
  dialog.setRange(0,100);dialog.setAutoClose(false);dialog.setAutoReset(false);dialog.setMinimumDuration(0);
  AppLanguage::bind(&dialog,"windowTitle",AppLanguage::source("导入 E57 多站扫描"));
  AppLanguage::bind(&dialog,"labelText",AppLanguage::source("正在读取扫描站坐标、位姿和原始强度…"));
  connect(&dialog,&QProgressDialog::canceled,this,[&]{cancelled=true;});
  QFutureWatcher<E57ImportResult> watcher;
  QEventLoop loop;QTimer timer;
  connect(&watcher,&QFutureWatcher<E57ImportResult>::finished,&loop,&QEventLoop::quit);
  connect(&timer,&QTimer::timeout,&dialog,[&] {
    // setValue() can show a dismissed modal again while staged files are removed.
    if (cancelled.load() || dialog.wasCanceled()) {
      cancelled.store(true);
      timer.stop();
      return;
    }
    dialog.setValue(completed.load());
  });
  watcher.setFuture(QtConcurrent::run([filePath,root,&cancelled,&completed]{
    return readE57Stations(filePath,root,[&](int v){completed=v;return !cancelled.load();});
  }));
  timer.start(50);dialog.show();if(!watcher.isFinished())loop.exec();timer.stop();dialog.hide();
  auto result=watcher.result();
  if(cancelled||result.cancelled||dialog.wasCanceled())return false;
  if(!result.stage){showError(QCoreApplication::translate("Workbench","无法导入 E57"),result.error);return false;}
  if(root!=mWorkspace.rootPath()||mProcessSupervisor.isRunning()||(!append&&!confirmDiscardSceneEdits()))return false;
  QString error;
  if(!mWorkspace.adoptE57Stations(result.layers,append,!(append&&mViewport->hasUnsavedSceneEdits()),&error)){
    showError(QCoreApplication::translate("Workbench","无法导入 E57"),error);return false;
  }
  result.stage->setAutoRemove(false);
  appendTaskEvent(QCoreApplication::translate("Workbench","已导入 %1 个 E57 扫描站；各站位姿和原始强度已保留，源文件未修改。").arg(result.layers.size()));
  return true;
}
} // namespace gsw
