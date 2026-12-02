#include "LasPointProcess.h"
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QProcess>
#include <QSaveFile>
#include <QTranslator>
#include <algorithm>
#include <limits>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif
namespace gsw::lidar {
namespace {
QString failed(){return QCoreApplication::translate("Workbench","LAS/LAZ 后台解码未能完成；工程和目标文件保持不变。");}
bool safeFile(const QString &p){QFileInfo f(p);return f.isFile()&&!f.isSymLink()&&!f.isJunction();}
bool write(const QString &p,const QByteArray &b){QSaveFile f(p);f.setDirectWriteFallback(false);return f.open(QIODevice::WriteOnly)&&f.write(b)==b.size()&&f.commit();}
bool writeJson(const QString &p,const QJsonObject &o){return write(p,QJsonDocument(o).toJson(QJsonDocument::Compact));}
QJsonObject readJson(const QString &p){QFile f(p);if(!safeFile(p)||f.size()>512*1024||!f.open(QIODevice::ReadOnly))return {};return QJsonDocument::fromJson(f.readAll()).object();}
Result launch(const QDir &dir,QJsonObject request,const QString &lang,const Progress &progress,QJsonObject &response){
  Result r;r.error=failed();if(progress&&progress(0)){r.cancelled=true;r.error.clear();return r;}
  request["schema"]="gsw.las_worker/1";request["language"]=lang;
  if(!writeJson(dir.filePath("request.json"),request))return r;
  QProcess child;child.setProgram(QCoreApplication::applicationFilePath());
  child.setArguments({QStringLiteral("--internal-las-transaction"),dir.absolutePath()});child.setWorkingDirectory(dir.absolutePath());
  child.setStandardOutputFile(QProcess::nullDevice());child.setStandardErrorFile(QProcess::nullDevice());
#ifdef Q_OS_WIN
  child.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *a){a->flags|=CREATE_NO_WINDOW;
    a->startupInfo->dwFlags|=STARTF_USESHOWWINDOW;a->startupInfo->wShowWindow=SW_HIDE;});
#endif
  child.start();if(!child.waitForStarted(5000))return r;
  int last=0;QElapsedTimer cancelling;
  while(child.state()!=QProcess::NotRunning){
    child.waitForFinished(45);
    QFile status(dir.filePath("progress"));if(status.open(QIODevice::ReadOnly)){bool ok=false;int value=status.read(8).toInt(&ok);if(ok)last=std::max(last,std::clamp(value,0,100));}
    if(!cancelling.isValid()&&progress&&progress(last)){cancelling.start();write(dir.filePath("cancel"),"1");}
    if(cancelling.isValid()&&cancelling.elapsed()>=1200&&child.state()!=QProcess::NotRunning)child.kill(); // only the child we created
  }
  if(cancelling.isValid()||(progress&&progress(last))){r.error.clear();r.cancelled=true;return r;}
  if(child.exitStatus()!=QProcess::NormalExit)return r;
  response=readJson(dir.filePath("result.json"));
  if(response.value("schema").toString()!="gsw.las_worker_result/1"||response.value("method")!=request.value("method"))return r;
  if(child.exitCode()==0&&response.value("ok").toBool()){r.ok=true;r.error.clear();}
  else if(child.exitCode()==2&&!response.value("ok").toBool()&&!response.value("error").toString().isEmpty())r.error=response.value("error").toString();
  return r;
}
bool clearProtocol(const QDir &d){for(QString n:{"request.json","result.json","progress","mask.bin","cancel"}){
  const auto path=d.filePath(n);if(QFileInfo::exists(path)&&!QFile::remove(path))return false;}return true;}
}
ImportResult importIsolated(const QString &source,const QString &root,const QString &lang,const Progress &progress){
  ImportResult out;auto holder=std::make_shared<QTemporaryDir>(QDir(root).filePath("las-points-XXXXXX"));
  if(!holder->isValid()){out.error=failed();return out;}QDir work(holder->path());QJsonObject response;
  static_cast<Result&>(out)=launch(work,{{"method","import"},{"source",QFileInfo(source).absoluteFilePath()}},lang,progress,response);
  if(!out.ok)return out;
  const auto p=work.filePath("points.ply");auto m=response.value("metadata").toObject();
  if(m.value("schema").toString()!="gsw.las_points/1"||m.value("pointCount").toInteger()<=0||!safeFile(p)||!safeFile(companion(p))){
    out.ok=false;out.error=failed();return out;}
  if(!clearProtocol(work)){out.ok=false;out.error=failed();return out;}out.stage=holder;out.path=p;out.metadata=m;return out;
}
Result exportIsolatedSnapshot(const QString &ply,const QJsonObject &meta,const QString &dest,bool compressed,const QBitArray &deleted,const QString &lang,const Progress &progress){
  Result r;r.error=failed();QFileInfo to(dest),p(ply),scan(companion(ply));
  if(dest.isEmpty()||to.isDir()||to.isSymLink()||to.isJunction()||to==p||to==scan)return r;
  QTemporaryDir holder(to.dir().filePath(".gsw-las-job-XXXXXX"));if(!holder.isValid())return r;QDir work(holder.path());
  if(!deleted.isEmpty()){
    if(deleted.size()>std::numeric_limits<int>::max()||!write(work.filePath("mask.bin"),QByteArray::fromRawData(deleted.bits(),(deleted.size()+7)/8)))return r;
  }
  QJsonObject response;r=launch(work,{{"method","export"},{"source",p.absoluteFilePath()},{"metadata",meta},{"compressed",compressed},{"maskBits",qint64(deleted.size())}},
      lang,[&](int v){return progress&&progress(v*9/10);},response);
  if(!r.ok)return r;r.ok=false;r.error=failed();const auto encoded=work.filePath("encoded");
  QFile in(encoded);QSaveFile target(dest);target.setDirectWriteFallback(false);
  if(!safeFile(encoded)||in.size()<227||!in.open(QIODevice::ReadOnly)||!target.open(QIODevice::WriteOnly))return r;
  const auto length=in.size();QByteArray block(1024*1024,Qt::Uninitialized);
  while(!in.atEnd()){
    if(progress&&progress(90+int(9.*in.pos()/length))){r.cancelled=true;r.error.clear();return r;}
    auto n=in.read(block.data(),block.size());if(n<=0||target.write(block.constData(),n)!=n)return r;
  }
  if(progress&&progress(100)){r.cancelled=true;r.error.clear();return r;}
  if(in.pos()!=length||!target.commit())return r;r.ok=true;r.error.clear();return r;
}
int workerMain(const QString &path){
#ifdef Q_OS_WIN
  SetErrorMode(GetErrorMode()|SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);
#endif
  const QDir dir(path);const QFileInfo root(path);
  if(!root.isAbsolute()||!root.isDir()||root.isSymLink()||root.isJunction())return 4;
  const auto req=readJson(dir.filePath("request.json"));const auto method=req.value("method").toString();
  if(req.value("schema").toString()!="gsw.las_worker/1"||(method!="import"&&method!="export")||
     !dir.dirName().startsWith(method=="import"?"las-points-":".gsw-las-job-")||
     QFileInfo::exists(dir.filePath("result.json"))||QFileInfo::exists(dir.filePath("points.ply"))||
     QFileInfo::exists(dir.filePath("source.lasblob"))||QFileInfo::exists(dir.filePath("encoded")))return 4;
  const auto lang=req.value("language").toString();QTranslator translator;
  if((lang=="zh_CN"||lang=="ja_JP"||lang=="en_US")&&translator.load(QStringLiteral(":/i18n/workbench_%1.qm").arg(lang)))QCoreApplication::installTranslator(&translator);
  int last=-1;Progress progress=[&](int v){if(v!=last){write(dir.filePath("progress"),QByteArray::number(v));last=v;}
    return QFileInfo::exists(dir.filePath("cancel"));};
  const auto source=req.value("source").toString();if(!QFileInfo(source).isAbsolute())return 4;
  Result result;QJsonObject meta;
  if(method=="import"){
    auto imported=importCloud(source,path,progress);result=imported;
    if(imported.ok){if(!imported.stage||!QFile::rename(imported.path,dir.filePath("points.ply"))||
         !QFile::rename(companion(imported.path),dir.filePath("source.lasblob")))return 4;meta=imported.metadata;}
  }else {
    const auto count=req.value("maskBits").toInteger(-1);if(count<0||count>std::numeric_limits<int>::max())return 4;
    QBitArray mask;if(count){auto mf=dir.filePath("mask.bin");QFile file(mf);if(!safeFile(mf)||file.size()!=(count+7)/8||!file.open(QIODevice::ReadOnly))return 4;
      auto b=file.readAll();if(b.size()!=(count+7)/8)return 4;mask=QBitArray::fromBits(b.constData(),qsizetype(count));}
    result=exportSnapshot(source,req.value("metadata").toObject(),dir.filePath("encoded"),req.value("compressed").toBool(),mask,progress);
  }
  if(!writeJson(dir.filePath("result.json"),{{"schema","gsw.las_worker_result/1"},{"method",method},{"ok",result.ok},{"metadata",meta},{"error",result.error}}))return 4;
  return result.ok?0:2;
}
} // namespace gsw::lidar
