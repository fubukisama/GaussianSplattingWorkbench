#include "E57StationSmokeTest.h"
#include "MainWindow.h"
#include "AppLanguage.h"
#include "E57Import.h"
#include <QAction>
#include <QApplication>
#include <QCryptographicHash>
#include <QDialogButtonBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressDialog>
#include <QPushButton>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QtEndian>
#include <algorithm>
#include <bit>
#include <cmath>

namespace gsw {
namespace {
bool required(bool value,const char *meaning) {
  if(value)qInfo().noquote()<<"E57 PASS:"<<meaning;else qCritical().noquote()<<"E57 FAIL:"<<meaning;
  return value;
}
template<class F>bool waitFor(F ready,int milliseconds=12000) {
  QElapsedTimer t;t.start();while(!ready()&&t.elapsed()<milliseconds){
    QApplication::processEvents(QEventLoop::AllEvents,30);QThread::msleep(8);
  }return ready();
}
QByteArray digest(const QString &path) {
  QFile file(path);if(!file.open(QIODevice::ReadOnly))return {};
  QCryptographicHash hash(QCryptographicHash::Sha256);return hash.addData(&file)?hash.result():QByteArray{};
}
QTreeWidgetItem *itemFor(QTreeWidget *tree,const QString &id) {
  for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole+2).toString()==id)return *it;
  return nullptr;
}
bool knownModel(const SceneObject &o,int station) {
  // Independent field-offset decoder, not the product E57 or PLY reader.
  QFile f(o.path);if(!f.open(QIODevice::ReadOnly))return false;
  QHash<QByteArray,int> offsets;int stride=0;bool header=false;
  for(int i=0;i<150&&!f.atEnd();++i){const auto line=f.readLine().trimmed();
    if(line=="end_header"){header=true;break;}
    const auto p=line.split(' ');if(p.size()!=3||p[0]!="property")continue;
    if(p[1]!="double"&&p[1]!="uchar")return false;
    offsets.insert(p[2],stride);stride+=p[1]=="double"?8:1;
  }
  if(!header||stride<=0||f.size()-f.pos()!=1617LL*stride)return false;
  for(auto k:{"x","y","z","red","green","blue","intensity","e57_intensity_valid"})if(!offsets.contains(k))return false;
  const qint64 start=f.pos();
  for(int index:{0,48}) {
    if(!f.seek(start+qint64(index)*stride))return false;const auto row=f.read(stride);
    if(row.size()!=stride)return false;
    const auto dbl=[&](const char *k){return std::bit_cast<double>(qFromLittleEndian<quint64>(row.constData()+offsets.value(k)));};
    const auto byte=[&](const char *k){return static_cast<unsigned char>(row.at(offsets.value(k)));};
    const double x=station?650006.125:650001.125+(index?3.:0.);
    const double y=4500002.25+(station&&index?3.:0.);
    if(std::abs(dbl("x")-x)>1.e-8||std::abs(dbl("y")-y)>1.e-8||std::abs(dbl("z")-102.)>1.e-8||
       dbl("intensity")!=(index?36.125:12.125)||byte("e57_intensity_valid")!=1||
       byte("red")!=(station?32:229)||byte("green")!=(station?78:43)||byte("blue")!=(station?229:27))return false;
  }
  const auto &m=o.e57Station;const auto q=m["rotationWxyz"].toArray(),t=m["translationMetres"].toArray();
  return m["index"].toInt()==station+1&&m["pointCount"].toInteger()==1617&&m["poseProvided"].toBool()&&
    m["name"].toString()==(station?QString::fromUtf8(u8"東站"):QStringLiteral("West"))&&
    q.size()==4&&t.size()==3&&t[0].toDouble()==(station?650008.125:650000.125)&&
    t[1].toDouble()==(station?4500001.25:4500000.25)&&t[2].toDouble()==101.5&&
    std::abs(q[0].toDouble()-(station?std::sqrt(.5):1.))<1.e-8&&
    std::abs(q[3].toDouble()-(station?std::sqrt(.5):0.))<1.e-8;
}
QRect body(const QImage &im){return QRect(im.width()/6,im.height()/5,im.width()*2/3,im.height()*3/5);}
bool red(QRgb c){return qRed(c)>105&&qRed(c)>qGreen(c)*2&&qRed(c)>qBlue(c)*2;}
int redArea(const QImage &im) {
  int count=0;const QRect b=body(im);for(int y=b.top();y<=b.bottom();++y)
    for(int x=b.left();x<=b.right();++x)count+=red(im.pixel(x,y));
  return count;
}
bool grayAtStation(const QImage &rgb,const QImage &gray) {
  if(rgb.size()!=gray.size()||gray.isNull())return false;
  int count=0,used=0,dark=0,bright=0;const QRect b=body(rgb);
  for(int y=b.top();y<=b.bottom();++y)for(int x=b.left();x<=b.right();++x){
    if(!red(rgb.pixel(x,y)))continue;++count;const QRgb a=gray.pixel(x,y);
    const int r=qRed(a),g=qGreen(a),z=qBlue(a);
    if(std::max({r,g,z})-std::min({r,g,z})<55){++used;dark+=g<100;bright+=g>130;}
  }
  return count>70&&used>count*.60&&dark>8&&bright>8;
}
void captureEvidence(const QImage &im,QString name) {
  const QString d=qEnvironmentVariable("GSW_E57_EVIDENCE");if(!d.isEmpty()&&QDir().mkpath(d))
    im.save(QDir(d).filePath(name+QStringLiteral(".png")));
}
class CancelImport final:public QObject {
public:
  bool seen=false;
  bool eventFilter(QObject *obj,QEvent *event)override {
    if(event->type()==QEvent::Show&&obj->objectName()==QStringLiteral("e57ImportProgress"))
      if(auto *dialog=qobject_cast<QProgressDialog*>(obj)){seen=true;dialog->cancel();}
    return false;
  }
};
} // namespace

bool runE57StationSmokeTest(MainWindow &w,const QString &fixture) {
  QTemporaryDir tmp;if(!tmp.isValid())return false;QDir dir(tmp.path());dir.mkdir("work");dir.mkdir("moved");
  QString error;const auto original=dir.filePath(QString::fromUtf8(u8"二站測量.e57"));
  if(!QFile::copy(fixture,original))return false;
  const auto originalHash=digest(original);
  auto *doc=w.findChild<WorkspaceDocument*>();auto *v=qobject_cast<NativeViewport*>(w.centralWidget());
  auto *tree=w.findChild<QTreeWidget*>("projectTree");auto *open=w.findChild<QAction*>("importSceneAction");
  auto *intensity=w.findChild<QAction*>("e57IntensityAction");
  if(!required(doc&&v&&tree&&open&&intensity&&doc->createUntitled(dir.filePath("work"),"E57Fixture",&error),"workspace and public actions"))return false;
  w.resize(1440,900);
  bool selected=false,filter=false;int unexpected=0;
  QTimer drive;QObject::connect(&drive,&QTimer::timeout,&w,[&]{
    if(auto *dlg=qobject_cast<QFileDialog*>(QApplication::activeModalWidget())){
      if(selected)return;selected=true;filter=dlg->nameFilters().join(';').contains("*.e57");
      auto *edit=dlg->findChild<QLineEdit*>("fileNameEdit");auto *buttons=dlg->findChild<QDialogButtonBox*>();
      auto *ok=buttons?buttons->button(QDialogButtonBox::Open):nullptr;
      if(!edit||!ok){++unexpected;dlg->reject();return;}
      dlg->setDirectory(dir.path());edit->setFocus();edit->selectAll();edit->insert(QFileInfo(original).fileName());
      QTimer::singleShot(0,ok,&QPushButton::click);QTimer::singleShot(8000,dlg,&QDialog::reject);
    }else if(auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())){
      ++unexpected;qWarning().noquote()<<box->text();box->reject();
    }
  });
  drive.start(20);open->trigger();drive.stop();
  auto layers=doc->sceneObjects();
  if(!required(selected&&filter&&!unexpected&&layers.size()==2,"real file chooser imports two separate stations")||
     !required(knownModel(layers[0],0)&&knownModel(layers[1],1),"known surveyed coordinates, rotation, source RGB and fractional intensities"))return false;
  const QString west=layers[0].id,east=layers[1].id;
  auto *second=itemFor(tree,east);
  if(!required(second&&second->text(0)==QString::fromUtf8(u8"東站"),"station label and independent eye control"))return false;
  second->setCheckState(1,Qt::Unchecked);
  if(!required(waitFor([&]{return v->visibleSceneObjectCount()==1&&v->visibleModelAvailable()&&v->exportableModelAvailable()&&intensity->isEnabled();}),"hide one station without hiding its neighbor"))return false;
  v->resetCamera();v->setAxisView(NavigationAxis::PositiveZ);
  if(!required(waitFor([&]{return v->orthographicProjection()&&v->viewOrbitAngles().pitchDegrees>89.99F;}),
               "observer reached the fixed top view before frame comparison"))return false;
  const bool paged=qgetenv("GSW_FORCE_POINT_PAGING")=="1";
  if(!required(waitFor([&]{return paged ? (v->residentPointCount()>0&&!v->hasEditableScene()) : v->hasEditableScene();}),
        paged?"true streamed point pages are resident":"editable source points are resident"))return false;
  QImage rgb,gray,restored;
  if(!required(waitFor([&]{rgb=v->grabFramebuffer();return !rgb.isNull()&&redArea(rgb)>70;}),"source RGB drawn in the real viewport"))return false;
  captureEvidence(rgb,"01-rgb");
  const auto sourceHash=digest(layers[0].path);intensity->trigger();
  if(!required(waitFor([&]{gray=v->grabFramebuffer();return intensity->isChecked()&&grayAtStation(rgb,gray);}),"raw intensities visibly become a grayscale gradient on the same points"))return false;
  captureEvidence(gray,"02-intensity");
  intensity->trigger();
  if(!required(waitFor([&]{restored=v->grabFramebuffer();return !intensity->isChecked()&&redArea(restored)>redArea(rgb)*.75;})&&
        sourceHash==digest(layers[0].path),"RGB is restored without rewriting stored points"))return false;
  captureEvidence(restored,"03-rgb-restored");intensity->trigger();
  for(const auto &[language,expected]:std::array{
        std::pair{QStringLiteral("zh_CN"),QString::fromUtf8(u8"按强度显示扫描站")},
        std::pair{QStringLiteral("ja_JP"),QString::fromUtf8(u8"スキャンを反射強度で表示")},
        std::pair{QStringLiteral("en_US"),QString::fromLatin1("Show Scan Intensity")}}) {
    if(!required(AppLanguage::apply(language,false)&&intensity->text()==expected&&intensity->isChecked()&&
        doc->activeSceneId()==west&&doc->sceneObjects().size()==2,"language updates the same action without changing station data"))return false;
  }
  const QJsonObject before=doc->sceneCollectionJson();
  const auto dirs=[&]{return QDir(doc->rootPath()).entryList({QStringLiteral("e57-stations-*")},QDir::Dirs|QDir::NoDotAndDotDot);};
  const auto beforeDirs=dirs();
  CancelImport cancel; qApp->installEventFilter(&cancel);
  QTimer add;QObject::connect(&add,&QTimer::timeout,&w,[]{
    if(auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())){
      if(auto *yes=box->findChild<QPushButton*>("appendSceneButton"))yes->click();else box->reject();
    }
  });
  add.start(10);const bool added=w.importSceneFile(original);add.stop();qApp->removeEventFilter(&cancel);
  if(!required(cancel.seen&&!added&&doc->sceneCollectionJson()==before&&dirs()==beforeDirs,"cancelling through the actual window leaves existing stations untouched"))return false;
  const auto partial=readE57Stations(original,doc->rootPath(),[](int progress){return progress<75;});
  if(!required(partial.cancelled&&!partial.stage&&partial.layers.isEmpty()&&dirs()==beforeDirs,"late cancellation cannot publish the first station or its files"))return false;
  const QString pack=dir.filePath("scan.gsw"),moved=dir.filePath("moved/project.gsw");
  if(!required(doc->save(pack,&error)&&QFile::copy(pack,moved)&&digest(original)==originalHash&&QFile::rename(original,original+".away"),
               "save a portable project with untouched original E57")){qWarning().noquote()<<error;return false;}
  if(!required(w.openProjectFile(moved),"reopen the moved project without its E57 source"))return false;
  layers=doc->sceneObjects();
  if(!required(layers.size()==2&&layers[0].id==west&&layers[1].id==east&&
    layers[0].intensityView&&layers[0].visible&&!layers[1].visible&&intensity->isChecked()&&
    knownModel(layers[0],0)&&knownModel(layers[1],1)&&sourceHash==digest(layers[0].path),
    "station poses, raw values, intensity selection and individual visibility survive reopen"))return false;
  const QString evidence=qEnvironmentVariable("GSW_E57_EVIDENCE");
  if(!evidence.isEmpty()){
    QDir destination(evidence);QJsonArray records;
    for(int i=0;i<layers.size();++i){const auto &o=layers[i];const QString name=QStringLiteral("station-%1.ply").arg(i+1);
      if(!QFile::copy(o.path,destination.filePath(name)))return false;
      records<<QJsonObject{{"file",name},{"station",o.e57Station},{"visible",o.visible},{"intensityView",o.intensityView}};
    }
    QFile report(destination.filePath(QStringLiteral("stations.json")));
    const auto bytes=QJsonDocument(records).toJson();
    if(!report.open(QIODevice::WriteOnly|QIODevice::NewOnly)||report.write(bytes)!=bytes.size())return false;
  }
  return true;
}
} // namespace gsw
