#include "TextPointSmokeTest.h"
#include "MainWindow.h"
#include "AppLanguage.h"
#include "ModelExport.h"
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFileInfo>
#include <QImage>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <QtEndian>
#include <bit>
#include <cmath>

namespace gsw {
namespace {
bool verify(bool v,const char *why){if(!v)qCritical().noquote()<<"TEXT CLOUD FAIL:"<<why;return v;}
bool put(const QString &p,const QByteArray &b){QFile f(p);return f.open(QIODevice::WriteOnly|QIODevice::NewOnly)&&f.write(b)==b.size()&&f.flush();}
QByteArray read(const QString &p){QFile f(p);return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray{};}
template<class F>bool until(F ready){QElapsedTimer t;t.start();
  while(!ready()&&t.elapsed()<12000){QApplication::processEvents(QEventLoop::AllEvents,30);QThread::msleep(8);}return ready();}
struct Ply {
  QByteArray data;QHash<QByteArray,int> offsets;int stride=0;int count=0;
  bool load(const QString &path){QFile f(path);if(!f.open(QIODevice::ReadOnly))return false;
    while(!f.atEnd()){const auto line=f.readLine().trimmed();if(line=="end_header"){data=f.readAll();return count>0&&data.size()==qsizetype(count)*stride;}
      const auto v=line.split(' ');if(v.size()!=3)continue;
      if(v[0]=="element"&&v[1]=="vertex")count=v[2].toInt();
      if(v[0]=="property"){if(v[1]!="double"&&v[1]!="uchar")return false;offsets[v[2]]=stride;stride+=v[1]=="double"?8:1;}}
    return false;}
  double d(int i,const char *k)const{if(!offsets.contains(k))return NAN;
    return std::bit_cast<double>(qFromLittleEndian<quint64>(data.constData()+i*stride+offsets.value(k)));}
  int c(int i,const char *k)const{return offsets.contains(k)?static_cast<unsigned char>(data.at(i*stride+offsets.value(k))):-1;}
};
bool exportAt(QAction *action,ModelExportFormat format,const QString &dest){
  bool handled=false,ok=false;QTimer timer;
  QObject::connect(&timer,&QTimer::timeout,[&]{
    if(auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())){qWarning().noquote()<<box->text();box->reject();return;}
    auto *dlg=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(!dlg||dlg->objectName()!="modelExportDialog"||handled)return;
    handled=true;auto *f=dlg->findChild<QComboBox*>("modelExportFormat");auto *path=dlg->findChild<QLineEdit*>("modelExportPath");
    auto *button=dlg->findChild<QPushButton*>("confirmModelExport");
    if(!f||!path||!button||f->findData(int(format))<0){dlg->reject();return;}
    f->setCurrentIndex(f->findData(int(format)));path->setText(dest);ok=button->isEnabled();
    if(ok)button->click();else dlg->reject();
  });timer.start(15);action->trigger();return handled&&ok&&QFileInfo(dest).size()>0;
}
struct ImportObservation {bool chooser=false,mapping=false,cancel=false,acceptedMapping=false;QString error;};
ImportObservation importAt(QAction *action,const QString &filename,const std::function<bool(QDialog*)> &configure={},bool cancel=false){
  ImportObservation o;QTimer timer;bool handling=false;
  QObject::connect(&timer,&QTimer::timeout,[&]{
    if(handling)return;QScopedValueRollback guard(handling,true);auto *w=QApplication::activeModalWidget();
    if(auto *f=qobject_cast<QFileDialog*>(w)){if(o.chooser)return;o.chooser=true;
      auto *edit=f->findChild<QLineEdit*>("fileNameEdit");auto *buttons=f->findChild<QDialogButtonBox*>();
      auto *go=buttons?buttons->button(QDialogButtonBox::Open):nullptr;
      if(!edit||!go||!f->nameFilters().join(';').contains("*.csv")||!f->nameFilters().join(';').contains("*.xyz")){f->reject();return;}
      const QFileInfo fi(filename);f->setDirectory(fi.absolutePath());edit->setFocus();edit->selectAll();edit->insert(fi.fileName());
      QTimer::singleShot(0,go,&QPushButton::click);QTimer::singleShot(7000,f,&QDialog::reject);
    }else if(auto *box=qobject_cast<QMessageBox*>(w)){
      if(auto *yes=box->findChild<QPushButton*>("appendSceneButton"))yes->click();
      else{o.error=box->text();box->accept();}
    }else if(auto *dlg=qobject_cast<QDialog*>(w);dlg&&dlg->objectName()=="textPointColumnDialog"&&!o.mapping){
      o.mapping=true;if(cancel){o.cancel=true;dlg->reject();return;}
      if(!configure||!configure(dlg)){dlg->reject();return;}
      auto *buttons=dlg->findChild<QDialogButtonBox*>();auto *go=buttons?buttons->button(QDialogButtonBox::Ok):nullptr;
      if(go&&go->isEnabled()){o.acceptedMapping=true;go->click();}else dlg->reject();
    }
  });
  timer.start(15);action->trigger();return o;
}
bool mapColumns(QDialog *dlg,const std::array<int,7> &cols,int enc) {
  const std::array<const char*,7> names{"textMapX","textMapY","textMapZ","textMapR","textMapG","textMapB","textMapIntensity"};
  for(int k=0;k<7;++k){auto *c=dlg->findChild<QComboBox*>(names[k]);if(!c||c->findData(cols[k])<0)return false;c->setCurrentIndex(c->findData(cols[k]));}
  auto *e=dlg->findChild<QComboBox*>("textPointColorScale");if(!e)return false;e->setCurrentIndex(e->findData(enc));return true;
}
int redPixels(const QImage &im){int n=0;
  for(int y=im.height()/5;y<im.height()*4/5;++y)for(int x=im.width()/6;x<im.width()*5/6;++x){
    auto c=im.pixel(x,y);n+=qRed(c)>105&&qRed(c)>qGreen(c)*2&&qRed(c)>qBlue(c)*2;}return n;}
bool graySamples(const QImage &rgb,const QImage &gray){
  if(rgb.isNull()||gray.size()!=rgb.size())return false;int selected=0,achromatic=0,low=0,high=0;
  for(int y=rgb.height()/5;y<rgb.height()*4/5;++y)for(int x=rgb.width()/6;x<rgb.width()*5/6;++x){
    auto a=rgb.pixel(x,y),b=gray.pixel(x,y);if(!(qRed(a)>105&&qRed(a)>qGreen(a)*2&&qRed(a)>qBlue(a)*2))continue;++selected;
    if(std::max({qRed(b),qGreen(b),qBlue(b)})-std::min({qRed(b),qGreen(b),qBlue(b)})<55){++achromatic;low+=qGreen(b)<100;high+=qGreen(b)>130;}}
  return selected>65&&achromatic>selected*.50&&low>5&&high>5;
}
}

bool runTextPointSmokeTest(MainWindow &window){
  QTemporaryDir tmp;if(!tmp.isValid())return false;QDir dir(tmp.path());for(const auto *s:{"work","inputs","moved","sessions"})if(!dir.mkdir(s))return false;
  qputenv("GSW_UNTITLED_ROOT",dir.filePath("sessions").toUtf8());
  QDir input(dir.filePath("inputs"));QDir evidence(qEnvironmentVariable("GSW_TEXT_POINT_EVIDENCE"));
  const bool retain=!qEnvironmentVariableIsEmpty("GSW_TEXT_POINT_EVIDENCE");
  const bool paged=qgetenv("GSW_FORCE_POINT_PAGING")=="1";
  if(retain){if(!evidence.mkpath(paged?"paged":"resident")||!evidence.cd(paged?"paged":"resident"))return false;}
  auto *doc=window.findChild<WorkspaceDocument*>();auto *v=qobject_cast<NativeViewport*>(window.centralWidget());
  auto *open=window.findChild<QAction*>("importSceneAction"),*manual=window.findChild<QAction*>("importTextPointColumnsAction");
  auto *exporter=window.findChild<QAction*>("exportModelAction"),*intensity=window.findChild<QAction*>("textPointIntensityAction");
  QString error;if(!verify(doc&&v&&open&&manual&&exporter&&intensity&&doc->createUntitled(dir.filePath("work"),"TextPointFixture",&error),"public file actions and workspace"))return false;
  window.resize(1440,900);
  const auto seed=input.filePath("seed.ply");QByteArray b="ply\nformat ascii 1.0\nelement vertex 3\nproperty double x\nproperty double y\nproperty double z\nproperty uchar red\nproperty uchar green\nproperty uchar blue\nend_header\n";
  const std::array<std::array<double,3>,3> poses{{{650000.000000001,4500000.00000001,-.125},{650000.25,4500000.5,2.75},{650001.5,4500001.,-.75}}};
  const std::array<std::array<int,3>,3> colors{{{0,1,255},{252,64,32},{127,128,129}}};
  for(int i=0;i<3;++i){for(auto x:poses[i])b+=QByteArray::number(x,'g',17)+' ';for(int k=0;k<3;++k)b+=QByteArray::number(colors[i][k])+(k==2?'\n':' ');}
  if(!put(seed,b)||!window.importSceneFile(seed)||!until([&]{return v->exportableModelAvailable()&&exporter->isEnabled();}))return false;
  const QString original=doc->activeSceneId();
  const auto active=[&]{for(const auto &o:doc->sceneObjects())if(o.id==doc->activeSceneId())return o;return SceneObject{};};
  QJsonArray routes;
  for(auto fmt:{ModelExportFormat::Xyz,ModelExportFormat::Csv}){
    if(!doc->activateSceneObject(original)||!until([&]{return v->scenePath()==seed&&v->exportableModelAvailable();}))return false;
    const QString ext=fmt==ModelExportFormat::Xyz?"xyz":"csv";const QString dest=input.filePath("roundtrip."+ext);
    if(!verify(exportAt(exporter,fmt,dest),"actual Export Model dialog writes the named format"))return false;
    const auto bytes=read(dest);const auto o=importAt(open,dest);const auto obj=active();Ply p;
    if(!verify(o.chooser&&!o.mapping&&o.error.isEmpty()&&p.load(obj.path)&&p.count==3&&!obj.textCloud.isEmpty(),"regular Open directly reads back Workbench output without mapping"))return false;
    for(int i=0;i<3;++i)if(!verify(p.d(i,"x")==poses[i][0]&&p.d(i,"y")==poses[i][1]&&p.d(i,"z")==poses[i][2]&&
        p.c(i,"red")==colors[i][0]&&p.c(i,"green")==colors[i][1]&&p.c(i,"blue")==colors[i][2],"round-trip positions and color bytes"))return false;
    if(bytes!=read(dest))return false;
    routes<<QJsonObject{{"format",ext},{"mappingShown",o.mapping},{"points",p.count}};
    if(retain&&(!QFile::copy(dest,evidence.filePath("export."+ext))||!QFile::copy(obj.path,evidence.filePath("reimport-"+ext+".ply"))))return false;
  }
  const auto custom=input.filePath(QString::fromUtf8(u8"測量_外部.csv"));
  QByteArray table="\xEF\xBB\xBF# survey\r\nLabel;ChB;A;Amplitude;B;C;ChR;ChG\r\n";constexpr int cols=41,rows=31;
  for(int y=0;y<rows;++y)for(int x=0;x<cols;++x){
    table+="\"survey; \"\"A\"\"\";8000;"+QByteArray::number(650000.125+x/16.,'g',17)+';';
    if(x!=1)table+=QByteArray::number(x*.5,'g',17);
    table+=';'+QByteArray::number(4500000.25+y/16.,'g',17)+";101.5;60000;6000\r\n";
  }
  if(!put(custom,table))return false;
  const std::array<int,7> customMap{2,4,5,6,7,1,3};
  bool liveLanguage=false,dupBlocked=false;
  auto customObs=importAt(open,custom,[&](QDialog *dlg){
    auto *view=dlg->findChild<QTableWidget*>("textPointPreview");auto *buttons=dlg->findChild<QDialogButtonBox*>();
    if(!view||!buttons||view->rowCount()!=20||view->columnCount()!=8||view->item(0,0)->text()!="survey; \"A\"")return false;
    auto duplicate=customMap;duplicate[1]=duplicate[0];if(!mapColumns(dlg,duplicate,2))return false;
    dupBlocked=!buttons->button(QDialogButtonBox::Ok)->isEnabled();if(!mapColumns(dlg,customMap,2))return false;
    const auto title=[&](const char *lang,const QString &expected){return AppLanguage::apply(lang,false)&&dlg->windowTitle()==expected&&
        dlg->findChild<QComboBox*>("textMapX")->currentData().toInt()==2&&dlg->findChild<QComboBox*>("textPointColorScale")->currentData().toInt()==2;};
    liveLanguage=title("ja_JP",QString::fromUtf8(u8"テキスト点群の列割り当て"))&&title("zh_CN",QString::fromUtf8(u8"文本点云列映射"));
    if(retain&&!dlg->grab().save(evidence.filePath("column-mapping.png")))return false;
    return liveLanguage&&title("en_US",QString::fromLatin1("Text Point Cloud Column Mapping"));
  });
  auto mapped=active();const QString mappedId=mapped.id;Ply mp;
  if(!verify(customObs.acceptedMapping&&customObs.error.isEmpty()&&dupBlocked&&liveLanguage&&mp.load(mapped.path)&&mp.count==cols*rows,"custom real-window mapping and live languages"))return false;
  for(int y=0;y<rows;++y)for(int x=0;x<cols;++x){const int i=y*cols+x;const bool missing=x==1;
    if(!verify(mp.d(i,"x")==650000.125+x/16.&&mp.d(i,"y")==4500000.25+y/16.&&mp.d(i,"z")==101.5&&
        mp.d(i,"text_red")==60000.&&mp.d(i,"text_green")==6000.&&mp.d(i,"text_blue")==8000.&&
        mp.c(i,"red")==233&&mp.c(i,"green")==23&&mp.c(i,"blue")==31&&mp.c(i,"intensity_valid")==!missing&&
        (missing?std::isnan(mp.d(i,"intensity")):mp.d(i,"intensity")==x*.5),"all externally mapped values, missing intensity and real zero"))return false;}
  if(!doc->isolateSceneObjects({mappedId})||!until([&]{return v->visibleSceneObjectCount()==1&&v->exportableModelAvailable()&&intensity->isEnabled();}))return false;
  v->resetCamera();v->setAxisView(NavigationAxis::PositiveZ);
  if(!until([&]{return v->viewOrbitAngles().pitchDegrees>89.99F && (paged?(v->residentPointCount()>0&&!v->hasEditableScene()):v->hasEditableScene());}))return false;
  QImage rgb,gray;const QByteArray mappedBytes=read(mapped.path);
  if(!until([&]{rgb=v->grabFramebuffer();return redPixels(rgb)>65;}))return false;
  intensity->trigger();if(!verify(until([&]{gray=v->grabFramebuffer();return intensity->isChecked()&&graySamples(rgb,gray);}),"intensity shown on the same resident or paged points"))return false;
  if(retain&&(!rgb.save(evidence.filePath("rgb.png"))||!gray.save(evidence.filePath("intensity.png"))))return false;
  const auto headerless=input.filePath("manual.xyz");if(!put(headerless,"-8 650000.375 4500000.25 150 0 25\n-9 650000.625 4500001.25 151 43 26\n"))return false;
  auto manualObs=importAt(manual,headerless,[&](QDialog *dlg){return mapColumns(dlg,{1,2,0,-1,-1,-1,4},0);});
  Ply hp;const auto ho=active();if(!verify(manualObs.acceptedMapping&&hp.load(ho.path)&&hp.count==2&&hp.d(0,"x")==650000.375&&hp.d(0,"z")==-8&&
      hp.d(1,"intensity")==43&&ho.intensityView&&!hp.offsets.contains("red"),"manual override of ambiguous headerless six columns"))return false;
  const auto state=doc->sceneCollectionJson();const auto staged=[&]{return QDir(doc->rootPath()).entryList({QStringLiteral("text-points-*")},QDir::Dirs|QDir::NoDotAndDotDot);};
  const auto dirs=staged();const auto cancelled=importAt(manual,custom,{},true);
  if(!verify(cancelled.cancel&&doc->sceneCollectionJson()==state&&staged()==dirs,"cancelled column dialog does not publish any layer"))return false;
  const auto bad=input.filePath("bad.csv");QByteArray malformed="x,y,z,red,green,blue\n";
  for(int i=0;i<30;++i)malformed+="1,2,3,0,127,255\n";malformed+="missing,2,3,0,128,255\n";
  if(!put(bad,malformed))return false;auto refused=importAt(open,bad);
  if(!verify(!refused.mapping&&refused.error.contains("32")&&doc->sceneCollectionJson()==state&&staged()==dirs,"late bad input reports row 32 and preserves scene"))return false;
  const auto pack=dir.filePath("points.gsw"),copy=dir.filePath("moved/renamed.gsw");
  if(!verify(doc->save(pack,&error)&&QFile::copy(pack,copy)&&dir.rename("inputs","originals-away")&&window.openProjectFile(copy),"relocated portable project without its original input files")){qWarning().noquote()<<error;return false;}
  mapped={};for(const auto &layer:doc->sceneObjects())if(layer.id==mappedId)mapped=layer;
  if(!verify(!mapped.id.isEmpty()&&mapped.intensityView&&mapped.textCloud["name"].toString()==QFileInfo(custom).fileName()&&
       mapped.textCloud["validIntensityCount"].toInteger()==(cols-1)*rows&&mappedBytes==read(mapped.path),"raw attributes, source identity and display mode survive reopen"))return false;
  if(retain){
    if(!QFile::copy(mapped.path,evidence.filePath("mapped.ply")))return false;
    QJsonObject report{{"passed",true},{"renderPath",paged?"paged":"resident"},{"workbenchExports",routes},
      {"mapped",mapped.textCloud},{"headerlessOverride",true},{"duplicateBlocked",dupBlocked},{"languages",liveLanguage},
      {"cancelPreservesScene",true},{"badRow",32},{"projectReopened",true}};
    if(!put(evidence.filePath("result.json"),QJsonDocument(report).toJson()))return false;
  }
  return true;
}
} // namespace gsw
