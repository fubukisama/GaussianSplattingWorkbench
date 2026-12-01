#include "MainWindow.h"
#include "AppLanguage.h"
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDebug>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFormLayout>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLineEdit>
#include <QMessageBox>
#include <QMenu>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QScopeGuard>
#include <QScrollArea>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <cmath>

namespace gsw {
namespace {
QByteArray fixtureFile(const QString &path) {
  QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray{};
}
bool writeFixture(const QString &path,const QByteArray &bytes) {
  QFile f(path);return f.open(QIODevice::WriteOnly|QIODevice::NewOnly)&&f.write(bytes)==bytes.size();
}
template<class F> bool waitForBatchFixture(F ready) {
  QElapsedTimer t;t.start();
  while(!ready()&&t.elapsed()<12000) {QCoreApplication::processEvents(QEventLoop::AllEvents,30);QThread::msleep(8);}
  return ready();
}
}

bool runMultiModelExportSmokeTest(MainWindow &window) {
  auto *v=qobject_cast<NativeViewport *>(window.centralWidget());
  auto *doc=window.findChild<WorkspaceDocument *>();
  auto *action=window.findChild<QAction *>("exportModelAction");
  auto *settings=window.findChild<QMenu *>("displaySettingsMenu");
  const auto scale=[settings](int percent){
    if(!settings)return false;
    for(auto *menu:settings->findChildren<QMenu *>())for(auto *item:menu->actions())
      if(item->isCheckable()&&item->data().toInt()==percent){
        item->trigger();return qApp->property("gswUiScalePercent").toInt()==percent;
      }
    return false;
  };
  const int originalScale=qApp->property("gswUiScalePercent").toInt();
  auto *automaticScale=window.findChild<QAction *>("autoUiScaleAction");
  const bool wasAutomatic=automaticScale&&automaticScale->isChecked();
  const auto restoreScale=qScopeGuard([&]{
    if(wasAutomatic && !automaticScale->isChecked())automaticScale->trigger();
    else if(!wasAutomatic && originalScale>0 && qApp->property("gswUiScalePercent").toInt()!=originalScale)scale(originalScale);
  });
  QTemporaryDir temp;QString error;
  const auto check=[](bool good,const char *msg){if(!good)qCritical().noquote()<<"BATCH_EXPORT FAIL:"<<msg;return good;};
  if(!check(temp.isValid()&&v&&doc&&action,"public export action available"))return false;
  QDir root(temp.path());root.mkdir("work");
  if(!doc->createUntitled(root.filePath("work"),QStringLiteral("BatchExportFixture"),&error))return false;
  QStringList paths,ids; QList<QByteArray> originals;
  for(int i=0;i<4;++i) {
    const QString sub=QString::number(i);if(!root.mkdir(sub))return false;
    QDir dir(root.filePath(sub));
    const QString path=dir.filePath(i<2?QString::fromUtf8(u8"模型.ply"):i==2?QStringLiteral("gaussian.ply"):QStringLiteral("surfel.ply"));
    QByteArray b="ply\nformat ascii 1.0\n";
    if(i==0)b+="comment TextureFile atlas.png\n";
    b+="element vertex "+QByteArray(i==0?"3":"2")+"\nproperty float x\nproperty float y\nproperty float z\n";
    if(i<2) {
      b+="property uchar red\nproperty uchar green\nproperty uchar blue\n";
      if(i==0)b+="element face 1\nproperty list uchar int vertex_indices\nproperty list uchar float texcoord\n";
      b+="end_header\n";b+=i==0?"0 0 0 200 40 10\n2 0 0 200 40 10\n0 2 0 200 40 10\n3 0 1 2 6 0 0 1 0 0 1\n":
                                 "100 0 0 10 40 200\n101 1 1 10 40 200\n";
      if(i==0){QImage im(2,2,QImage::Format_RGB32);im.fill(qRgb(203,22,97));if(!im.save(dir.filePath("atlas.png")))return false;}
    } else {
      b+="property float f_dc_0\nproperty float f_dc_1\nproperty float f_dc_2\nproperty float opacity\nproperty float scale_0\nproperty float scale_1\n";
      if(i==2)b+="property float scale_2\n";
      b+="property float rot_0\nproperty float rot_1\nproperty float rot_2\nproperty float rot_3\nproperty int fixture_tag\nend_header\n";
      for(int j=0;j<2;++j)b+=QByteArray::number(2*i+j)+" 0 0 0.1 0.2 0.3 1 -2 -3 "+(i==2?QByteArray("-4 "):QByteArray())+"1 0 0 0 357\n";
    }
    if(!writeFixture(path,b)||!doc->addScenePath(path,&error)) return false;
    paths<<path;ids<<doc->activeSceneId();originals<<b;
    if(!check(waitForBatchFixture([&]{return v->activeSceneId()==ids.last()&&v->exportableModelAvailable()&&v->scenePath()==path;}),"complete owned source loaded"))return false;
  }
  auto objects=doc->sceneObjects();objects[0].translation={10,0,0};objects[1].translation={-7,0,0};
  if(!doc->setSceneObjectTransforms(objects,&error)||!doc->setSceneObjectVisibility({ids[2]},false))return false;
  if(!check(scale(150),"production 150 percent display scale")||!v->setSceneSelection({ids[0],ids[1]},ids[0]))return false;
  const auto coordinate=[&](const QByteArray &bytes){return bytes.mid(bytes.indexOf("end_header\n")+11).split(' ').first().toDouble();};
  bool witnessed=false;
  const auto drive=[&](const QString &scope,const QString &dest,bool cancel=false) {
    bool submitted=false,observedDialog=false,handling=false;
    if(!action->isEnabled()){qCritical()<<"BATCH_EXPORT FAIL: Export Model action disabled";return false;}
    QTimer watch;watch.setInterval(25);
    QObject::connect(&watch,&QTimer::timeout,&watch,[&]{
      if(handling)return;QScopedValueRollback<bool> handlingGuard(handling,true);
      auto *w=QApplication::activeModalWidget();
      if(auto *box=qobject_cast<QMessageBox *>(w)){qWarning().noquote()<<"Batch dialog:"<<box->text();box->reject();return;}
      auto *dlg=qobject_cast<QDialog *>(w);
      if(!dlg||dlg->objectName()!=QStringLiteral("modelExportDialog"))return;
      observedDialog=true;
      auto *choose=dlg->findChild<QComboBox *>("modelExportScope");
      if(!choose){witnessed=true;dlg->reject();return;}
      auto *out=dlg->findChild<QLineEdit *>("modelCollectionDirectory");
      auto *go=dlg->findChild<QPushButton *>("confirmModelExport");
      const int index=choose->findData(scope);
      if(index<0||choose->findData("current")<0||choose->findData("selected")<0||choose->findData("visible")<0){
        qCritical().noquote()<<"BATCH_EXPORT FAIL: missing export scope identifier"<<scope;dlg->reject();return;
      }
      if(!out||!go||submitted){qCritical()<<"BATCH_EXPORT FAIL: missing or unresponsive export control";dlg->reject();return;}
      choose->setCurrentIndex(index);
      const auto language=AppLanguage::current();
      const auto label=scope=="selected"
          ? (language=="zh_CN"?QString::fromUtf8(u8"所选模型"):language=="ja_JP"?QString::fromUtf8(u8"選択したモデル"):QString::fromLatin1("Selected Models"))
          : (language=="zh_CN"?QString::fromUtf8(u8"全部可见模型"):language=="ja_JP"?QString::fromUtf8(u8"表示中のすべてのモデル"):QString::fromLatin1("All Visible Models"));
      if(choose->currentText()!=label||!out->isVisible()){qCritical()<<"BATCH_EXPORT FAIL: actual localized scope/controls";dlg->reject();return;}
      out->setText(dest);
      auto *scroll=dlg->findChild<QScrollArea *>("dialogBodyScroll");
      auto *buttons=dlg->findChild<QDialogButtonBox *>();
      if(!scroll||!buttons){qCritical()<<"BATCH_EXPORT FAIL: missing scroll or actions";dlg->reject();return;}
      for(auto *form:scroll->findChildren<QFormLayout *>()) {
        if(form->rowWrapPolicy()!=QFormLayout::WrapLongRows||!form->formAlignment().testFlag(Qt::AlignTop)){
          qCritical()<<"BATCH_EXPORT FAIL: export form must wrap and stay top-aligned";dlg->reject();return;
        }
      }
      for(const QSize size:{QSize(520,380),QSize(940,600)}){
        dlg->resize(size);
        for(int pass=0;pass<4;++pass)QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
        scroll->ensureWidgetVisible(out);
        QApplication::sendPostedEvents(nullptr,QEvent::LayoutRequest);
        const QRect input(out->mapTo(scroll->viewport(),QPoint()),out->size());
        if(scroll->horizontalScrollBar()->maximum()!=0 || !scroll->viewport()->rect().contains(input.center()) ||
           !dlg->rect().contains(QRect(buttons->mapTo(dlg,QPoint()),buttons->size())) ||
           out->text()!=dest || choose->currentData()!=scope){
          qCritical()<<"BATCH_EXPORT FAIL: collection controls clipped or state lost at"<<size;dlg->reject();return;
        }
      }
      submitted=true;
      if(cancel)dlg->reject();else go->click();
    });
    watch.start();action->trigger();watch.stop();
    if(!observedDialog)qCritical()<<"BATCH_EXPORT FAIL: action returned without a model export dialog";
    return submitted;
  };
  const QString first=root.filePath("selected-out");
  const bool submitted=drive("selected",first);
  if(witnessed){qCritical().noquote()<<"BATCH_EXPORT_WITNESS: actual export dialog has no multi-model scope";return false;}
  if(!check(submitted,"selected collection submitted"))return false;
  const auto inspect=[&](const QString &destination,const QStringList &expected,const QString &scope) {
    const QDir dir(destination);
    const auto m=QJsonDocument::fromJson(fixtureFile(dir.filePath("scene.json"))).object();
    if(m.value("scope").toString()!=scope||m.value("objects").toArray().size()!=expected.size())return false;
    QSet<QString> seen,files;
    for(const auto item:m.value("objects").toArray()) {
      const auto row=item.toObject();const auto id=row.value("id").toString();const auto rel=row.value("file").toString();
      const int index=ids.indexOf(id);
      if(index<0||!expected.contains(id)||seen.contains(id)||files.contains(rel)||QDir::isAbsolutePath(rel)||rel.contains(".."))return false;
      seen.insert(id);files.insert(rel);
      if(row.value("name").toString()!=QFileInfo(paths[index]).fileName())return false;
      const auto full=dir.filePath(rel);QByteArray bytes=fixtureFile(full);bytes.replace("\r\n","\n");
      if(!bytes.contains("end_header\n")||!bytes.contains(index==0?"element vertex 3":"element vertex 2"))return false;
      if(index<2&&std::abs(coordinate(bytes)-(index==0?10.:93.))>1e-5)return false;
      if(index==0) {
        QByteArray asset;for(const auto &line:bytes.split('\n'))if(line.startsWith("comment TextureFile "))asset=line.mid(20).trimmed();
        const QString image=QFileInfo(full).dir().filePath(QString::fromUtf8(asset));QImage im(image);
        if(asset.isEmpty()||im.isNull()||im.pixelColor(0,0)!=QColor(203,22,97)||!bytes.contains("texcoord")||!bytes.contains("element face 1"))return false;
      }
      if(index>=2&&(!bytes.contains("property float rot_3")||!bytes.contains("property int fixture_tag")||!bytes.contains(" 357")||
         bytes.contains("property float scale_2")!=(index==2)))return false;
    }
    return seen.size()==expected.size();
  };
  if(!check(inspect(first,{ids[0],ids[1]},"selected"),"selected duplicate-name layers preserve coordinates and texture"))return false;
  if(!doc->setSceneObjectVisibility({ids[2]},true)||!doc->setSceneObjectVisibility({ids[0]},false))return false;
  const QString all=root.filePath("visible-out");
  if(!check(drive("visible",all)&&inspect(all,{ids[1],ids[2],ids[3]},"visible"),"visible exports points, 3DGS and 2DGS without hidden mesh"))return false;
  qInfo().noquote()<<"BATCH_EXPORT REFLOW:"<<AppLanguage::current()<<"150 selected visible narrow wide";
  if(!check(scale(90),"production 90 percent display scale"))return false;
  auto *tree=window.findChild<QTreeWidget *>("projectTree");if(!tree)return false;
  QTreeWidgetItem *hidden=nullptr,*shown=nullptr;
  for(QTreeWidgetItemIterator it(tree);*it;++it) {
    const auto id=(*it)->data(0,Qt::UserRole+2).toString();
    if(id==ids[0])hidden=*it;if(id==ids[1])shown=*it;
  }
  if(!hidden||!shown)return false;
  tree->setCurrentItem(shown,0,QItemSelectionModel::ClearAndSelect|QItemSelectionModel::Rows);hidden->setSelected(true);
  const QString explicitHidden=root.filePath("explicit-selection");
  if(!check(hidden->isSelected()&&!v->sceneObjectVisible(ids[0])&&drive("selected",explicitHidden)&&
      inspect(explicitHidden,{ids[0],ids[1]},"selected"),"explicit tree selection includes hidden without changing visibility"))return false;
  const QString aborted=root.filePath("cancelled-out");
  if(!check(drive("visible",aborted,true)&&!QFileInfo::exists(aborted),"cancelled dialog publishes nothing"))return false;
  for(int i=0;i<paths.size();++i)if(!check(fixtureFile(paths[i])==originals[i],"original model unchanged"))return false;
  qInfo().noquote()<<"BATCH_EXPORT PASS:"<<AppLanguage::current()<<"selected visible coordinates texture 3DGS 2DGS sources";
  return true;
}
} // namespace gsw
