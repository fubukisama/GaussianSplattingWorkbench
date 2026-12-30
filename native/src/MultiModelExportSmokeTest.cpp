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
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMenu>
#include <QOpenGLContext>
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
#include <QtEndian>
#include <bit>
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
// Read actual GLB nodes/accessors. Do not use editor display transforms or
// refit a camera to each file: either would hide a per-object recentering bug.
bool sceneGlbFixture(const QString &path,int object) {
  const QByteArray b=fixtureFile(path);
  if(b.size()<28||b.left(4)!="glTF")return false;
  const auto word=[&](qsizetype off){return qFromLittleEndian<quint32>(b.constData()+off);};
  const qint64 size=word(12);
  if(word(4)!=2||word(8)!=b.size()||size<=0||size>b.size()-28||word(16)!=0x4e4f534aU)return false;
  const auto doc=QJsonDocument::fromJson(b.mid(20,size)).object();
  const auto obj=[](const QJsonArray &a,qint64 i){return i>=0&&i<a.size()?a.at(i).toObject():QJsonObject{};};
  const auto prim=obj(obj(doc["meshes"].toArray(),0)["primitives"].toArray(),0);
  const auto node=obj(doc["nodes"].toArray(),0);
  const auto req=doc["extensionsRequired"].toArray();
  if(prim["mode"].toInt(-1)!=(object==0?4:0)||req.contains("KHR_gaussian_splatting")!=(object>=2)||
     req.contains("GSW_gaussian_surfels")!=(object==3))return false;
  const auto acc=obj(doc["accessors"].toArray(),prim["attributes"].toObject()["POSITION"].toInt(-1));
  const auto views=doc["bufferViews"].toArray();const auto view=obj(views,acc["bufferView"].toInt(-1));
  const qint64 bin=28+size,at=bin+view["byteOffset"].toInteger(0)+acc["byteOffset"].toInteger(0);
  if(acc["count"].toInteger()!=(object==0?3:2)||acc["componentType"].toInt()!=5126||at<bin||at>b.size()-12)return false;
  QVector3D point(std::bit_cast<float>(word(at)),std::bit_cast<float>(word(at+4)),std::bit_cast<float>(word(at+8)));
  const auto q=node["rotation"].toArray(),t=node["translation"].toArray();
  if(q.size()==4)point=QQuaternion(q[3].toDouble(),q[0].toDouble(),q[1].toDouble(),q[2].toDouble()).rotatedVector(point);
  if(t.size()!=3)return false;
  point+=QVector3D(t[0].toDouble(),t[1].toDouble(),t[2].toDouble());
  const QVector3D firstWorld[]={{10,0,0},{93,0,0},{9,3,-4},{-2,1,-6}};
  if(!std::isfinite(point.lengthSquared())||(point-firstWorld[object]).length()>1e-4F)return false;
  if(object==0){
    const auto image=obj(doc["images"].toArray(),0);
    const auto v=obj(views,image["bufferView"].toInt(-1));
    const auto atlas=QImage::fromData(b.mid(bin+v["byteOffset"].toInteger(),v["byteLength"].toInteger()));
    if(atlas.isNull()||atlas.pixelColor(0,0)!=QColor(203,22,97))return false;
  }
  return true;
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
    QByteArray b="ply\nformat ascii 1.0\ncomment units m\n";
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
    // Observe the real wait without scheduling frames or logging fixture paths.
    auto *uploads = v->findChild<QTimer *>(QStringLiteral("viewportUploadRefreshTimer"));
    quint64 wakeups = 0;
    QObject observer;
    if (uploads)
      QObject::connect(uploads, &QTimer::timeout, &observer, [&] { ++wakeups; });
    if(!check(waitForBatchFixture([&]{return v->activeSceneId()==ids.last()&&v->exportableModelAvailable()&&v->scenePath()==path;}),"complete owned source loaded")) {
      const auto *gl = v->context();
      qCritical() << "BATCH_EXPORT readiness" << "index" << i
                  << "activeMatch" << (v->activeSceneId() == ids.last())
                  << "exportable" << v->exportableModelAvailable()
                  << "pathMatch" << (v->scenePath() == path)
                  << "widgetValid" << v->isValid()
                  << "contextPresent" << (gl != nullptr)
                  << "contextValid" << (gl && gl->isValid())
                  << "uploadTimerMs" << (uploads ? uploads->interval() : -1)
                  << "uploadTimerActive" << (uploads && uploads->isActive())
                  << "uploadWakeups" << wakeups << "renderedSerial" << v->renderedFrameSerial();
      return false;
    }
  }
  auto objects=doc->sceneObjects();objects[0].translation={10,0,0};objects[1].translation={-7,0,0};
  objects[2].translation={5,4,3};objects[3].translation={-8,6,1};
  if(!doc->setSceneObjectTransforms(objects,&error)||!doc->setSceneObjectVisibility({ids[2]},false))return false;
  if(!check(scale(150),"production 150 percent display scale")||!v->setSceneSelection({ids[0],ids[1]},ids[0]))return false;
  const auto coordinate=[&](const QByteArray &bytes){return bytes.mid(bytes.indexOf("end_header\n")+11).split(' ').first().toDouble();};
  bool witnessed=false;
  const auto drive=[&](const QString &scope,const QString &dest,bool cancel=false,ModelExportFormat format=ModelExportFormat::Ply) {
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
      auto *kind=dlg->findChild<QComboBox *>("modelCollectionFormat");
      auto *hint=dlg->findChild<QLabel *>("modelCollectionDescription");
      if(!kind||!kind->isVisible()||!hint||kind->currentData().toInt()!=int(ModelExportFormat::Ply)||
         kind->findData(int(format))<0){qCritical()<<"BATCH_EXPORT FAIL: batch file format or default";dlg->reject();return;}
      kind->setCurrentIndex(kind->findData(int(format)));
      const auto language=AppLanguage::current();
      if(format==ModelExportFormat::Glb){
        const auto title=language=="zh_CN"?QString::fromUtf8(u8"GLB（场景位置与高斯外观）"):
                         language=="ja_JP"?QString::fromUtf8(u8"GLB（シーン配置とガウシアンの外観）"):QString::fromLatin1("GLB (Scene Placement and Gaussian Appearance)");
        if(kind->currentText()!=title||!hint->text().contains("GSW_gaussian_surfels")){qCritical()<<"BATCH_EXPORT FAIL: localized GLB contract";dlg->reject();return;}
      }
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
           out->text()!=dest || choose->currentData()!=scope || kind->currentData().toInt()!=int(format)){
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
  if(!scale(150)||!doc->setSceneObjectVisibility({ids[0]},true)||!doc->setSceneObjectVisibility({ids[2]},false))return false;
  QTreeWidgetItem *volume=nullptr,*disc=nullptr;
  for(QTreeWidgetItemIterator it(tree);*it;++it) {
    const auto id=(*it)->data(0,Qt::UserRole+2).toString();
    if(id==ids[2])volume=*it;if(id==ids[3])disc=*it;
  }
  if(!volume||!disc)return false;
  tree->setCurrentItem(disc,0,QItemSelectionModel::ClearAndSelect|QItemSelectionModel::Rows);volume->setSelected(true);
  QDir evidence(root);
  const QString artifacts=qEnvironmentVariable("GSW_BATCH_GLB_EVIDENCE");
  if(!artifacts.isEmpty()){
    const QString dir=QDir(artifacts).filePath(AppLanguage::current());
    if(!QDir::isAbsolutePath(artifacts)||QFileInfo::exists(dir)||!QDir().mkpath(dir))return false;
    evidence=QDir(dir);
  }
  const auto glbs=[&](const QString &scope,const QString &folder,const QList<int> &members) {
    const auto dir=QDir(evidence.filePath(folder));if(!drive(scope,dir.path(),false,ModelExportFormat::Glb))return false;
    const auto info=QJsonDocument::fromJson(fixtureFile(dir.filePath("scene.json"))).object();
    const auto rows=info["objects"].toArray();
    if(info["format"]!="glb"||info["scope"]!=scope||info["referenceId"]!=ids[0]||info["unit"]!="m"||
       info["upAxis"]!="Y"||rows.size()!=members.size()||dir.entryList(QDir::AllEntries|QDir::Hidden|QDir::NoDotAndDotDot).size()!=1+members.size())return false;
    QSet<QString> files;
    for(int j=0;j<members.size();++j){
      const int i=members[j];const auto row=rows[j].toObject();const auto name=row["file"].toString();
      if(row["id"]!=ids[i]||row["visible"].toBool()!=v->sceneObjectVisible(ids[i])||row["name"]!=QFileInfo(paths[i]).fileName()||
         QFileInfo(name).fileName()!=name||!name.endsWith(".glb")||files.contains(name)||!sceneGlbFixture(dir.filePath(name),i))return false;
      files.insert(name);
    }
    return true;
  };
  if(!check(volume->isSelected()&&!v->sceneObjectVisible(ids[2])&&glbs("selected","selected-glb",{2,3}),
            "selected hidden 3DGS and visible 2DGS GLBs retain scene position and distinct kernels"))return false;
  if(!check(glbs("visible","visible-glb",{0,1,3})&&!v->sceneObjectVisible(ids[2]),
            "visible GLBs keep textured mesh, points and 2DGS; hidden layer is not written"))return false;
  qInfo().noquote()<<"BATCH_GLB PASS:"<<AppLanguage::current()<<"selected-hidden-volume visible-disc mixed-textured-mesh points common-placement";
  const QString aborted=root.filePath("cancelled-out");
  if(!check(drive("visible",aborted,true)&&!QFileInfo::exists(aborted),"cancelled dialog publishes nothing"))return false;
  for(int i=0;i<paths.size();++i)if(!check(fixtureFile(paths[i])==originals[i],"original model unchanged"))return false;
  qInfo().noquote()<<"BATCH_EXPORT PASS:"<<AppLanguage::current()<<"selected visible coordinates texture 3DGS 2DGS sources";
  return true;
}
} // namespace gsw
