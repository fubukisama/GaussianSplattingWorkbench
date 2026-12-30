#include "ModelImportDialog.h"
#include "AppLanguage.h"
#include "PtxImport.h"
#include "WorkspaceDocument.h"
#include <QCoreApplication>
#include <QEventLoop>
#include <QFileDialog>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QMessageBox>
#include <QProgressDialog>
#include <QPushButton>
#include <QTimer>
#include <QtConcurrent/QtConcurrentRun>
#include <atomic>

namespace gsw {
QString chooseModelFile(QWidget *parent,const QString &root) {
  return QFileDialog::getOpenFileName(
      parent, QCoreApplication::translate("Workbench", "导入模型"), root,
      QCoreApplication::translate("Workbench", "模型文件 (*.ply *.spz *.glb *.e57 *.ptx *.xyz *.csv *.las *.laz);;激光雷达点云 (*.las *.laz);;文本点云 (*.xyz *.csv);;E57 多站扫描 (*.e57);;Cyclone PTX 多站扫描 (*.ptx);;PLY 场景与网格 (*.ply);;SPZ 压缩高斯 (*.spz);;高斯 GLB (*.glb);;所有文件 (*.*)"));
}

QString ptxStationSummary(const QJsonObject &metadata) {
  const auto source=metadata.value("ptxSource").toObject();
  QStringList xyz;
  for (const auto &v:source.value("scannerPosition").toArray()) xyz<<QString::number(v.toDouble(),'g',17);
  return source.value("sourceFile").toString()+QLatin1Char('\n')+
      QCoreApplication::translate("Workbench","PTX 扫描站 %1 · 原网格 %2 列 × %3 行\n配准后站位（m）%4\n%5 个点，有效颜色 %6 个。坐标参考系未知。")
        .arg(source.value("index").toInt()).arg(source.value("columns").toInteger()).arg(source.value("rows").toInteger())
        .arg(xyz.join(QStringLiteral(", "))).arg(metadata.value("pointCount").toInteger()).arg(metadata.value("validColorCount").toInteger());
}

PtxImportStatus importCyclonePtx(QWidget *parent,WorkspaceDocument &document,const QString &path,
                                 bool append,const std::function<PtxAdoption()> &authorize) {
  const auto root=document.rootPath();
  const auto active=document.activeSceneId();
  QMessageBox choice(QMessageBox::Question,QString(),QString(),QMessageBox::Cancel,parent);
  choice.setObjectName(QStringLiteral("ptxFormatChoice"));
  choice.setTextFormat(Qt::PlainText);
  AppLanguage::bind(&choice,"windowTitle",AppLanguage::source("导入 Cyclone PTX"));
  const auto identify=[&] {
    choice.setText(QDir::toNativeSeparators(path)+QLatin1Char('\n')+
        QCoreApplication::translate("Workbench","请确认此文件采用 Leica Cyclone ASCII PTX 约定，坐标单位为米。"));
  };
  AppLanguage::onChanged(&choice,identify);
  identify();
  AppLanguage::bind(&choice,"informativeText",AppLanguage::source(
      "PTX 未标注单位。仅应用一次点矩阵，扫描仪位姿单独保留。全零 RGB 表示无色，显示为灰色。请使用保留源属性的 PLY 导出测量数据。其他导出约定可能不同，无法确认时请取消。"));
  const auto accept=AppLanguage::text(choice.addButton(QString(),QMessageBox::AcceptRole),AppLanguage::source("按 Cyclone 约定导入"));
  accept->setObjectName(QStringLiteral("ptxAcceptCyclone"));
  choice.setDefaultButton(QMessageBox::Cancel);
  choice.exec();
  if (choice.clickedButton()!=accept || document.rootPath()!=root) return {};

  std::atomic_bool cancelled{false};
  std::atomic_int completed{0};
  QProgressDialog progress(parent);
  progress.setWindowModality(Qt::WindowModal);
  progress.setObjectName(QStringLiteral("ptxImportProgress"));
  progress.setAutoClose(false);
  progress.setAutoReset(false);
  progress.setMinimumDuration(0);
  progress.setRange(0,100);
  AppLanguage::bind(&progress,"windowTitle",AppLanguage::source("导入 Cyclone PTX"));
  AppLanguage::bind(&progress,"labelText",AppLanguage::source("正在核对 PTX 网格并写入扫描站…"));
  QFutureWatcher<ptx::Result> watcher;
  QEventLoop loop;
  QTimer timer;
  QObject::connect(&progress,&QProgressDialog::canceled,&progress,[&]{ cancelled=true; });
  QObject::connect(&watcher,&QFutureWatcher<ptx::Result>::finished,&loop,&QEventLoop::quit);
  QObject::connect(&timer,&QTimer::timeout,&progress,[&] {
    // setValue() can show a dismissed modal again while staged files are removed.
    if (cancelled.load() || progress.wasCanceled()) {
      cancelled.store(true);
      timer.stop();
      return;
    }
    progress.setValue(completed.load());
  });
  watcher.setFuture(QtConcurrent::run([path,root,&completed,&cancelled] {
    return ptx::readCyclone(path,root,[&](int percent){ completed=percent; return !cancelled.load(); });
  }));
  timer.start(50);
  progress.show();
  if (!watcher.isFinished()) loop.exec();
  timer.stop();
  progress.hide();
  const auto result=watcher.result();
  if (cancelled || progress.wasCanceled() || result.cancelled) return {};
  if (!result.stage) return {0,result.error};
  const auto current=[&]{return root==document.rootPath() && (append || active==document.activeSceneId());};
  if (!current()) return {};
  const auto decision=authorize();
  if (decision==PtxAdoption::Cancel || !current()) return {};
  QString error;
  if (!document.adoptPtxStations(result.layers,append,decision==PtxAdoption::Activate,&error))
    return {0,error};
  result.stage->setAutoRemove(false);
  return {result.layers.size(),{}};
}
} // namespace gsw
