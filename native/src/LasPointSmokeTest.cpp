#include "LasPointSmokeTest.h"
#include "MainWindow.h"
#include "AppLanguage.h"
#include "ModelExport.h"
#include "PointColorQa.h"
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QJsonDocument>
#include <QLineEdit>
#include <QMessageBox>
#include <QMimeData>
#include <QProgressDialog>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>

namespace gsw {
namespace {
template<class T> bool waitFor(T f,int ms=14000){
  QElapsedTimer t;t.start();while(!f()&&t.elapsed()<ms){QApplication::processEvents(QEventLoop::AllEvents,25);QThread::msleep(8);}return f();
}
struct Exchange {
  bool chooser=false,cancelled=false,append=false;QString error;
};
Exchange openThrough(QAction *action,const QString &name,bool cancel=false){
  QTimer timer;Exchange o;bool inside=false;
  QObject::connect(&timer,&QTimer::timeout,[&]{
    if(inside)return;QScopedValueRollback guard(inside,true);auto *w=QApplication::activeModalWidget();
    if(auto *dialog=qobject_cast<QFileDialog*>(w);dialog&&!o.chooser){
      o.chooser=true;auto *edit=dialog->findChild<QLineEdit*>("fileNameEdit");auto *buttons=dialog->findChild<QDialogButtonBox*>();
      auto *go=buttons?buttons->button(QDialogButtonBox::Open):nullptr;auto filters=dialog->nameFilters().join(';');
      if(!go||!edit||!filters.contains("*.las")||!filters.contains("*.laz")||!filters.contains("*.xyz")||!filters.contains("*.e57")){
        o.error="missing filters";dialog->reject();return;}
      const QFileInfo f(name);dialog->setDirectory(f.absolutePath());edit->setFocus();edit->selectAll();edit->insert(f.fileName());
      QTimer::singleShot(0,go,&QPushButton::click);QTimer::singleShot(7000,dialog,&QDialog::reject);
    }else if(auto *m=qobject_cast<QMessageBox*>(w)){
      if(auto *append=m->findChild<QPushButton*>("appendSceneButton")){o.append=true;append->click();}
      else{o.error=m->text();m->accept();}
    }else if(auto *progress=qobject_cast<QProgressDialog*>(w);cancel&&progress&&progress->objectName()=="lasPointImportProgress"&&!o.cancelled){
      if(auto *button=progress->findChild<QPushButton*>()){o.cancelled=true;button->click();}
    }
  });timer.start(4);action->trigger();return o;
}
bool drop(QWidget &target,const QString &filename){
  QMimeData mime;mime.setUrls({QUrl::fromLocalFile(filename)});const QPoint p=target.rect().center();
  QDragEnterEvent enter(p,Qt::CopyAction,&mime,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(&target,&enter);
  QDropEvent e(QPointF(p),Qt::CopyAction,&mime,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(&target,&e);
  return enter.isAccepted()&&e.isAccepted();
}
bool exportThrough(QAction *action,ModelExportFormat fmt,const QString &dest,bool &languages,const QString &capture={}){
  QTimer timer;bool handled=false,accepted=false;QString error;
  QObject::connect(&timer,&QTimer::timeout,[&]{
    auto *modal=QApplication::activeModalWidget();if(auto *box=qobject_cast<QMessageBox*>(modal)){error=box->text();box->reject();return;}
    auto *dlg=qobject_cast<QDialog*>(modal);if(!dlg||dlg->objectName()!="modelExportDialog"||handled)return;handled=true;
    auto *choices=dlg->findChild<QComboBox*>("modelExportFormat");auto *coords=dlg->findChild<QComboBox*>("modelExportCoordinates");
    auto *edit=dlg->findChild<QLineEdit*>("modelExportPath");auto *confirm=dlg->findChild<QPushButton*>("confirmModelExport");
    if(!choices||!edit||!coords||!confirm||choices->findData(int(fmt))<0){dlg->reject();return;}
    choices->setCurrentIndex(choices->findData(int(fmt)));
    if(!capture.isEmpty()){
      auto check=[&](const QString &lang,const QString &label){return AppLanguage::apply(lang,false)&&choices->currentData().toInt()==int(fmt)&&choices->currentText()==label;};
      languages=check("ja_JP",QString::fromUtf8(u8"LAZ（可逆圧縮点群）"))&&check("zh_CN",QString::fromUtf8(u8"LAZ（无损压缩点云）"));
      if(!languages||!dlg->grab().save(capture)||!check("en_US","LAZ (Losslessly Compressed Point Cloud)")){languages=false;dlg->reject();return;}
    }
    edit->setText(dest);accepted=!coords->isEnabled()&&coords->currentIndex()==0&&confirm->isEnabled();if(accepted)confirm->click();else dlg->reject();
  });timer.start(15);action->trigger();
  if(!error.isEmpty())qWarning().noquote()<<"LAS export:"<<error;
  return handled&&accepted&&error.isEmpty()&&QFileInfo(dest).size()>0;
}
bool put(const QString &p,const QByteArray &b){QFile f(p);return f.open(QIODevice::WriteOnly|QIODevice::NewOnly)&&f.write(b)==b.size()&&f.flush();}
QByteArray read(const QString &p){QFile f(p);return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();}
}
bool runLasPointSmokeTest(MainWindow &w,const QString &path){
  const QDir input(path),out(qEnvironmentVariable("GSW_LAS_QA_OUTPUT"));QTemporaryDir tmp;
  if(!tmp.isValid()||!out.exists()||path.isEmpty()||qEnvironmentVariableIsEmpty("GSW_LAS_QA_OUTPUT"))return false;
  const bool paged=qgetenv("GSW_FORCE_POINT_PAGING")=="1";
  auto need=[&](bool value,const QString &why){QFile trace(out.filePath("trace.txt"));if(trace.open(QIODevice::WriteOnly|QIODevice::Append))
    trace.write(((value?"PASS ":"FAIL ")+why+'\n').toUtf8());if(!value)qCritical().noquote()<<"LAS WINDOW:"<<why;return value;};
  auto *doc=w.findChild<WorkspaceDocument*>();auto *v=qobject_cast<NativeViewport*>(w.centralWidget());
  auto *open=w.findChild<QAction*>("importSceneAction"),*exporter=w.findChild<QAction*>("exportModelAction"),*intensity=w.findChild<QAction*>("textPointIntensityAction");
  QString err;QDir dir(tmp.path());if(!need(doc&&v&&open&&exporter&&intensity&&dir.mkdir("work")&&dir.mkdir("moved")&&doc->createUntitled(dir.filePath("work"),"LaserSurvey",&err),"public file controls and workspace: "+err))return false;
  w.resize(1440,900);
  const auto active=[&]{for(const auto &o:doc->sceneObjects())if(o.id==doc->activeSceneId())return o;return SceneObject{};};
  const auto loaded=[&](const SceneObject &o){return waitFor([&]{return !o.path.isEmpty()&&QFileInfo(v->scenePath())==QFileInfo(o.path)&&v->exportableModelAvailable()&&exporter->isEnabled();});};
  auto first=openThrough(open,input.filePath("points-3.las"));auto initial=active();
  if(!need(first.chooser&&first.error.isEmpty()&&initial.lasCloud["pointFormat"].toInt()==3&&initial.vertexCount==5&&loaded(initial),"real chooser imports external LAS: "+first.error))return false;
  bool languages=false;
  if(!need(exportThrough(exporter,ModelExportFormat::Laz,out.filePath("menu-export.laz"),languages,out.filePath("export-chooser.png"))&&languages,"actual export dialog: trilingual LAZ, preserves source frame"))return false;
  const QString grid=input.filePath(QString::fromUtf8(u8"調査_測量.laz"));
  if(!need(drop(*v,grid)&&waitFor([&]{auto o=active();return doc->sceneObjects().size()==2&&o.lasCloud["name"].toString()==QFileInfo(grid).fileName();}),"viewport drop appends the actual compressed survey"))return false;
  auto layer=active();const auto id=layer.id;const auto metadata=layer.lasCloud;
  if(!need(loaded(layer)&&layer.vertexCount==1271&&doc->isolateSceneObjects({id})&&waitFor([&]{return v->visibleSceneObjectCount()==1&&intensity->isEnabled();}),"survey source ready"))return false;
  v->resetCamera();v->setAxisView(NavigationAxis::PositiveZ);
  if(!need(waitFor([&]{return v->viewOrbitAngles().pitchDegrees>89.99F && (paged?(v->residentPointCount()>0&&!v->hasEditableScene()):v->hasEditableScene());}),"actual resident/paged survey viewport"))return false;
  QImage rgb,gray;if(!need(waitFor([&]{rgb=v->grabFramebuffer();return pointqa::redPixels(rgb)>65;}),"native RGB survey points"))return false;
  intensity->trigger();
  const bool grayscale=waitFor([&]{gray=v->grabFramebuffer();return intensity->isChecked()&&pointqa::graySamples(rgb,gray);});
  const bool frames=rgb.save(out.filePath("rgb.png"))&&gray.save(out.filePath("intensity.png"));
  if(!need(grayscale&&frames,"same points rendered by original intensity"))return false;
  int preview=-1;if(!paged){const auto limited=PlyPointCloudLoader::load(layer.path,7);preview=int(limited.vertices.size());
    if(!need(preview>0&&preview<layer.vertexCount,"bounded renderer preview is strictly smaller than the source"))return false;}
  if(!need(exportThrough(exporter,ModelExportFormat::Las,out.filePath("drop-export.las"),languages)&&QFile::copy(layer.path,out.filePath("display.ply")),"full-source LAS export from original LAZ and display-only intensity"))return false;
  const auto collection=doc->sceneCollectionJson();
  auto stages=[&]{return QDir(doc->rootPath()).entryList({"las-points-*"},QDir::Dirs|QDir::NoDotAndDotDot);};const auto before=stages();
  auto aborted=openThrough(open,input.filePath("cancel.las"),true);
  if(!need(aborted.cancelled&&aborted.error.isEmpty()&&doc->sceneCollectionJson()==collection&&before==stages(),"cancel in actual import progress preserves the working scene"))return false;
  auto bad=openThrough(open,input.filePath("truncated.las"));
  if(!need(!bad.error.isEmpty()&&doc->sceneCollectionJson()==collection&&before==stages(),"broken survey leaves no partial layer"))return false;
  auto cut=openThrough(open,input.filePath("truncated.laz"));
  if(!need(!cut.error.isEmpty()&&doc->sceneCollectionJson()==collection&&before==stages(),"truncated compressed input cannot terminate the real GUI or publish a layer"))return false;
  const auto pack=dir.filePath("survey.gsw"),moved=dir.filePath("moved/portable.gsw");
  QDir parent=QFileInfo(path).dir();
  if(!need(doc->save(pack,&err)&&QFile::copy(pack,moved)&&QFile::copy(moved,out.filePath("portable.gsw")),"save and relocate the complete portable archive: "+err))return false;
  const auto intermediate=active().path;
  if(!need(parent.rename(QFileInfo(path).fileName(),"originals-away")&&w.openProjectFile(moved),"portable reopen without access to original LAS/LAZ: "+err))return false;
  layer=active();
  if(!need(layer.id==id&&layer.intensityView&&layer.lasCloud==metadata,"reopened active object retains ID, display mode and measurement metadata"))return false;
  const bool ready=loaded(layer);
  const QJsonObject reload{{"workingFileExists",QFileInfo::exists(layer.path)},{"surveyFileExists",QFileInfo::exists(QFileInfo(layer.path).dir().filePath("source.lasblob"))},
    {"workspacePathChanged",layer.path!=intermediate},{"viewportMatchesReopenedFile",QFileInfo(v->scenePath())==QFileInfo(layer.path)},
    {"viewportStillAtSaveSession",QFileInfo(v->scenePath())==QFileInfo(intermediate)},{"sourceExportable",v->exportableModelAvailable()},{"exportActionEnabled",exporter->isEnabled()}};
  if(!put(out.filePath("reopen-state.json"),QJsonDocument(reload).toJson())||!need(ready,"viewport binds the reopened source instead of the preceding Save As session"))return false;
  if(!need(exportThrough(exporter,ModelExportFormat::Laz,out.filePath("after-reopen.laz"),languages),"actual original-coordinate export from reopened portable survey"))return false;
  const auto plain=parent.filePath("originals-away/plain.ply");auto generic=openThrough(open,plain);
  if(!need(generic.error.isEmpty()&&loaded(active())&&exportThrough(exporter,ModelExportFormat::Laz,out.filePath("plain.laz"),languages),"non-LAS full source PLY can write real LAZ"))return false;
  const auto keep=out.filePath("generic-unchanged.las");if(!put(keep,"KEEP"))return false;
  auto options=v->modelExportOptions();options.sourcePath=parent.filePath("originals-away/unrepresentable.ply");options.destinationPath=keep;options.format=ModelExportFormat::Las;
  auto refused=exportModelFile(options);if(!need(!refused.success&&!refused.error.isEmpty()&&read(keep)=="KEEP","unrepresentable PLY property does not replace an existing file"))return false;
  QJsonObject report{{"actualMenu",true},{"actualDrop",true},{"savedReopened",true},{"cancelPreserved",true},{"badPreserved",true},{"languages",languages},
    {"displayMode",paged?"paged":"resident"},{"points",metadata["pointCount"]},{"boundedPreviewPoints",preview},{"metadata",metadata}};
  return put(out.filePath("ui.json"),QJsonDocument(report).toJson());
}
} // namespace gsw
