#include "MainWindow.h"
#include "AppLanguage.h"
#include "SourceCropPartition.h"
#include "SourceCropPlacement.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QGridLayout>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QProgressDialog>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QScopeGuard>
#include <QSpinBox>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTimer>
#include <QVBoxLayout>
#include <QtConcurrent>
#include <atomic>

namespace gsw {
bool MainWindow::canCropSourceCloud() const{
  if(!mViewport||mPointImportActive||mSelectionBusy||mRecoveryBlocked||mProcessSupervisor.isRunning()||
     mViewport->modelTransformActive()||mViewport->selectedModelCount()>1||!mViewport->exportableModelAvailable()||
     mViewport->activeSceneId()!=mWorkspace.activeSceneId()||QFileInfo(mViewport->scenePath())!=QFileInfo(mWorkspace.scenePath()))return false;
  const auto m=mWorkspace.sceneMetadata();return m.valid&&!m.looksLikeMesh()&&!m.looksLikeGaussianSplat()&&mViewport->sceneCoordinates().valid;
}
void MainWindow::openSourceCloudCrop(){
  if(!canCropSourceCloud()||!ensureProjectRecoveryReady())return;
  const auto id=mWorkspace.activeSceneId();SceneObject parent;
  for(const auto &o:mWorkspace.sceneObjects())if(o.id==id){parent=o;break;}
  if(parent.path.isEmpty())return;
  const auto root=mWorkspace.rootPath();const auto opt=mViewport->modelExportOptions();const auto &coords=opt.coordinates;
  crop::Request req;req.source=QFileInfo(parent.path).absoluteFilePath();req.survey=parent.lasCloud;
  const auto rev=mViewport->loadedSourceRevision();req.loadedBytes=rev[0];req.loadedModifiedMs=rev[1];
  if(!parent.pointEditKey.isEmpty()){
    req.editSourceSha256=pointEdits::boundSourceSha256(root,parent.pointEditKey,parent.vertexCount);
    if(req.editSourceSha256.isEmpty()){showError(QCoreApplication::translate("Workbench","未完成原始点云裁剪"),crop::changed());return;}
  }
  const QBitArray deleted=opt.deletedVertices.isEmpty()?parent.savedDeletion:opt.deletedVertices;
  const auto addTranslation=[](QObject *o,const char *key,const char *prop="text"){AppLanguage::bind(o,prop,key);};
  QDialog box(this);box.setObjectName("sourceCloudCropDialog");
  AppLanguage::bind(&box,"windowTitle",AppLanguage::source("原始点云分块裁剪…"));box.setSizeGripEnabled(true);
  auto *layout=new QVBoxLayout(&box);auto *intro=new QLabel;intro->setWordWrap(true);layout->addWidget(intro);
  addTranslation(intro,AppLanguage::source("以原始文件坐标输入范围。视口只预览裁剪框；后台逐块读取完整源记录，并排除已删除的点。"));
  auto *form=new QGridLayout;layout->addLayout(form);
  auto *minLabel=new QLabel,*maxLabel=new QLabel,*cellsLabel=new QLabel;
  addTranslation(minLabel,AppLanguage::source("最小坐标"));addTranslation(maxLabel,AppLanguage::source("最大坐标"));addTranslation(cellsLabel,AppLanguage::source("分块数"));
  form->addWidget(minLabel,0,1);form->addWidget(maxLabel,0,2);form->addWidget(cellsLabel,0,3);
  std::array<QLineEdit*,3> low{},high{};std::array<QSpinBox*,3> grid{};
  const crop::Point initialLow{coords.globalMinimum.x,coords.globalMinimum.y,coords.globalMinimum.z},initialHigh{coords.globalMaximum.x,coords.globalMaximum.y,coords.globalMaximum.z};
  for(int k=0;k<3;++k){form->addWidget(new QLabel(QString(QChar("XYZ"[k]))),k+1,0);
    low[k]=new QLineEdit(QString::number(initialLow[k],'g',17));high[k]=new QLineEdit(QString::number(initialHigh[k],'g',17));
    low[k]->setObjectName(QStringLiteral("cropMin%1").arg(k));high[k]->setObjectName(QStringLiteral("cropMax%1").arg(k));
    grid[k]=new QSpinBox;grid[k]->setRange(1,crop::Partition::MaxCells);grid[k]->setObjectName(QStringLiteral("cropCells%1").arg(k));
    form->addWidget(low[k],k+1,1);form->addWidget(high[k],k+1,2);form->addWidget(grid[k],k+1,3);
  }
  form->setColumnStretch(1,1);form->setColumnStretch(2,1);
  auto *outside=new QCheckBox;outside->setObjectName("cropOutside");addTranslation(outside,AppLanguage::source("保留框外点（单块）"));layout->addWidget(outside);
  auto *mode=new QComboBox;mode->setObjectName("cropDestinationMode");mode->addItem(QString());mode->addItem(QString());
  AppLanguage::bindComboItem(mode,0,AppLanguage::source("添加为工程中的新图层"));AppLanguage::bindComboItem(mode,1,AppLanguage::source("另存到新目录"));layout->addWidget(mode);
  auto *destLayout=new QHBoxLayout;auto *dest=new QLineEdit;dest->setObjectName("cropOutputDirectory");
  addTranslation(dest,AppLanguage::source("新目录的完整路径（必须尚不存在）"),"placeholderText");
  auto *browse=new QPushButton;addTranslation(browse,AppLanguage::source("选择保存位置…"));destLayout->addWidget(dest,1);destLayout->addWidget(browse);layout->addLayout(destLayout);
  connect(browse,&QPushButton::clicked,&box,[&]{
    auto p=QFileDialog::getSaveFileName(&box,QCoreApplication::translate("Workbench","选择新的裁剪结果目录"),QDir(QFileInfo(req.source).absolutePath()).filePath("crop-result"));
    if(!p.isEmpty())dest->setText(QDir::toNativeSeparators(p));});
  auto *hint=new QLabel;hint->setWordWrap(true);layout->addWidget(hint);
  addTranslation(hint,AppLanguage::source("相邻分块不重叠，外边界计入。网格结果只默认显示第一块，其他块可在工程树中显示。"));
  auto *status=new QLabel;status->setWordWrap(true);layout->addWidget(status);
  auto *buttons=new QDialogButtonBox;layout->addWidget(buttons);
  // Qt retranslates standard buttons after AppLanguage updates bound text.
  // An explicit accept-role button keeps our operation name in all three locales.
  auto *apply=buttons->addButton(QString{},QDialogButtonBox::AcceptRole);apply->setObjectName("applySourceCloudCrop");
  addTranslation(apply,AppLanguage::source("开始裁剪"));
  addTranslation(buttons->addButton(QString{},QDialogButtonBox::RejectRole),AppLanguage::source("取消"));
  bool preview=true;QString target;
  auto valid=[&]{
    bool ok=true;req.region.outside=outside->isChecked();
    for(int k=0;k<3;++k){bool a,b;req.region.low[k]=low[k]->text().trimmed().toDouble(&a);req.region.high[k]=high[k]->text().trimmed().toDouble(&b);
      ok&=a&&b;grid[k]->setEnabled(!req.region.outside);req.region.grid[k]=req.region.outside?1:grid[k]->value();}
    const bool region=ok&&crop::Partition::valid(req.region);req.prepareLayers=mode->currentIndex()==0;
    dest->setVisible(!req.prepareLayers);browse->setVisible(!req.prepareLayers);
    target=QDir::fromNativeSeparators(dest->text().trimmed());QFileInfo f(target);
    const bool newFolder=req.prepareLayers||(!target.isEmpty()&&f.isAbsolute()&&!f.exists()&&!f.isSymLink()&&!f.isJunction()&&f.dir().exists());
    status->setText(!region?crop::invalid():!newFolder?QCoreApplication::translate("Workbench","请选择已有父目录下尚不存在的新目录。"):
      QCoreApplication::translate("Workbench","原始点：%1 · 视口显示：%2 · 网格：%3 × %4 × %5").arg(parent.vertexCount).arg(mViewport->displayedPointSampleCount()).arg(req.region.grid[0]).arg(req.region.grid[1]).arg(req.region.grid[2]));
    apply->setEnabled(region&&newFolder);
    if(preview){if(region)mViewport->previewSourceCrop(req.region.low,req.region.high,req.region.grid);else mViewport->clearSourceCropPreview();}
  };
  for(int k=0;k<3;++k){connect(low[k],&QLineEdit::textChanged,&box,valid);connect(high[k],&QLineEdit::textChanged,&box,valid);connect(grid[k],&QSpinBox::valueChanged,&box,valid);}
  connect(mode,&QComboBox::currentIndexChanged,&box,valid);connect(outside,&QCheckBox::toggled,&box,valid);connect(dest,&QLineEdit::textChanged,&box,valid);
  connect(buttons,&QDialogButtonBox::accepted,&box,&QDialog::accept);connect(buttons,&QDialogButtonBox::rejected,&box,&QDialog::reject);
  AppLanguage::onChanged(&box,valid);valid();const auto accepted=box.exec()==QDialog::Accepted;preview=false;mViewport->clearSourceCropPreview();
  if(!accepted||!apply->isEnabled()||!canCropSourceCloud()||mWorkspace.activeSceneId()!=id||mWorkspace.rootPath()!=root)return;
  // Restore the action synchronously after the busy flag is rolled back,
  // including cancellation or an early return without a document change.
  auto refresh=qScopeGuard([this]{mSourceCloudCropAction->setEnabled(canCropSourceCloud());});
  QScopedValueRollback busy(mPointImportActive,true);
  QTemporaryDir holder(QDir(req.prepareLayers?root:QFileInfo(target).absolutePath()).filePath("cloud-crop-XXXXXX"));
  const auto fail=[&](const QString &e){showError(QCoreApplication::translate("Workbench","未完成原始点云裁剪"),e);};
  if(!holder.isValid()){fail(crop::io());return;}
  QDir dir(holder.path());std::atomic_bool cancelled{false};std::atomic_int percent{0};
  QProgressDialog dlg(this);dlg.setObjectName("sourceCropProgress");dlg.setAutoClose(false);dlg.setAutoReset(false);dlg.setRange(0,100);
  dlg.setWindowModality(Qt::WindowModal);dlg.setMinimumDuration(0);dlg.setValue(0);
  AppLanguage::bind(&dlg,"windowTitle",AppLanguage::source("原始点云分块裁剪…"));AppLanguage::bind(&dlg,"labelText",AppLanguage::source("正在逐块裁剪原始点云并校验结果…"));
  connect(&dlg,&QProgressDialog::canceled,&dlg,[&]{cancelled=true;});
  QFutureWatcher<crop::Result> watcher;QEventLoop loop;QTimer clock;const auto lang=AppLanguage::current();
  connect(&watcher,&QFutureWatcher<crop::Result>::finished,&loop,&QEventLoop::quit);connect(&clock,&QTimer::timeout,&dlg,[&]{dlg.setValue(percent.load());});
  watcher.setFuture(QtConcurrent::run([&,req,deleted,dir,lang]{return crop::runIsolated(req,deleted,dir,lang,[&](int n){percent=n;return cancelled.load();});}));
  clock.start(45);dlg.show();if(!watcher.isFinished())loop.exec();clock.stop();dlg.hide();
  auto result=watcher.result();if(cancelled||result.cancelled||dlg.wasCanceled())return;
  if(!result.ok){fail(result.error);return;}
  if(mWorkspace.activeSceneId()!=id||mWorkspace.rootPath()!=root||mProcessSupervisor.isRunning()){fail(crop::changed());return;}
  const auto rows=result.manifest["tiles"].toArray();
  if(req.prepareLayers){
    if(mWorkspace.scenePath()!=parent.path||mWorkspace.sceneTranslation()!=parent.translation||
       mWorkspace.sceneRotation()!=parent.rotation||mWorkspace.sceneScale()!=parent.scale){fail(crop::changed());return;}
    const auto translations=crop::tileTranslations(parent,opt.pivot,rows);
    if(!translations){fail(crop::changed());return;}
    QList<SceneObject> additions;
    for(const auto &v:rows){const auto t=v.toObject();SceneObject o;const auto name=t["file"].toString();o.vertexCount=t["count"].toInteger();o.intensityView=parent.intensityView;
      if(t.contains("working")){o.path=dir.filePath(t["working"].toString());o.lasCloud=t["lasCloud"].toObject();}
      else {o.path=dir.filePath("tiles/"+name);o.e57Station=parent.e57Station;o.textCloud=parent.textCloud;
        for(auto *m:{&o.e57Station,&o.textCloud}){if(m->isEmpty())continue;
          if(m==&o.e57Station)(*m)["cropTile"]=name;else (*m)["name"]=name;
          (*m)["pointCount"]=o.vertexCount;(*m)["validIntensityCount"]=t["validIntensityCount"];
          if(m==&o.textCloud){(*m)["validColorCount"]=t["validColorCount"];m->remove("intensityRange");if(t.contains("intensityRange"))(*m)["intensityRange"]=t["intensityRange"];}}
      }additions.append(o);}
    QString err;
    if(!mWorkspace.appendSourceCrop(id,additions,!mViewport->hasUnsavedSceneEdits(),&err,*translations)){fail(err.isEmpty()?crop::changed():err);return;}
    holder.setAutoRemove(false);
  }else if(!crop::publishDirectory(dir,target)){fail(crop::io());return;}
  const auto msg=QCoreApplication::translate("Workbench","已从 %1 个原始点中保留 %2 个，生成 %3 个非空分块。")
      .arg(result.manifest["sourcePoints"].toInteger()).arg(result.manifest["keptPoints"].toInteger()).arg(rows.size());
  appendTaskEvent(msg);statusBar()->showMessage(msg,9000);
}
} // namespace gsw
