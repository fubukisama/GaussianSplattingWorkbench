#include "SourceCropPartition.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QProcess>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QTranslator>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif
namespace gsw::crop {
namespace {
bool fileOk(const QString &p){QFileInfo i(p);return i.isFile()&&!i.isSymLink()&&!i.isJunction();}
bool safeRoot(const QDir &d){
  QFileInfo i(d.absolutePath());return i.isDir()&&!i.isSymLink()&&!i.isJunction()&&d.dirName().startsWith("cloud-crop-");
}
bool write(const QString &p,QByteArrayView b){QSaveFile f(p);f.setDirectWriteFallback(false);return f.open(QIODevice::WriteOnly)&&f.write(b.data(),b.size())==b.size()&&f.commit();}
QJsonObject read(const QString &p,qint64 max){QFile f(p);if(!fileOk(p)||f.size()>max||!f.open(QIODevice::ReadOnly))return {};return QJsonDocument::fromJson(f.readAll()).object();}
QJsonArray arr(const Point &p){return {p[0],p[1],p[2]};}
QJsonObject request(const Request &r,const QString &lang){
  return {{"schema","gsw.crop_request/1"},{"source",r.source},{"survey",r.survey},{"low",arr(r.region.low)},{"high",arr(r.region.high)},
          {"grid",QJsonArray{r.region.grid[0],r.region.grid[1],r.region.grid[2]}},{"outside",r.region.outside},
          {"maskBits",r.maskBits},{"prepareLayers",r.prepareLayers},{"spool",r.ownedSpool},{"language",lang},
          {"editSourceSha256",r.editSourceSha256},{"loadedBytes",r.loadedBytes},{"loadedModifiedMs",r.loadedModifiedMs}};
}
bool decode(const QJsonObject &o,Request &r){
  if(o["schema"]!="gsw.crop_request/1"||!o["source"].isString())return false;
  r.source=o["source"].toString();r.survey=o["survey"].toObject();r.prepareLayers=o["prepareLayers"].toBool();r.ownedSpool=o["spool"].toString();
  r.region.outside=o["outside"].toBool();r.maskBits=o["maskBits"].toInteger(-1);
  r.editSourceSha256=o["editSourceSha256"].toString();r.loadedBytes=o["loadedBytes"].toInteger(-1);r.loadedModifiedMs=o["loadedModifiedMs"].toInteger(-1);
  const auto lo=o["low"].toArray(),hi=o["high"].toArray(),g=o["grid"].toArray();
  if(lo.size()!=3||hi.size()!=3||g.size()!=3||!QFileInfo(r.source).isAbsolute()||r.maskBits<0)return false;
  for(int i=0;i<3;++i){if(!lo[i].isDouble()||!hi[i].isDouble()||!g[i].isDouble())return false;
    r.region.low[i]=lo[i].toDouble();r.region.high[i]=hi[i].toDouble();r.region.grid[i]=g[i].toInt(0);}
  return Partition::valid(r.region);
}
QString failed(){return QCoreApplication::translate("Workbench","原始点云裁剪未完成，源文件和已有结果均未更改。");}
Result bad(QString msg){Result r;r.error=std::move(msg);return r;}
}
Result runIsolated(const Request &requestData,const QBitArray &deleted,const QDir &dir,const QString &lang,const Progress &progress){
  if(!safeRoot(dir)||!Partition::valid(requestData.region))return bad(invalid());
  if(progress&&progress(0)){Result r;r.cancelled=true;return r;}
  Request r=requestData;r.maskBits=deleted.size();
  auto scratch=scratchFor(dir);if(!scratch->isValid())return bad(io());r.ownedSpool=scratch->path();
  if(!deleted.isEmpty()&&!write(dir.filePath("mask.bits"),QByteArrayView(deleted.bits(),(deleted.size()+7)/8)))return bad(io());
  if(!write(dir.filePath("request.json"),QJsonDocument(request(r,lang)).toJson(QJsonDocument::Compact)))return bad(io());
  QProcess child;child.setProgram(QCoreApplication::applicationFilePath());child.setArguments({"--internal-cloud-crop",dir.absolutePath()});
  child.setWorkingDirectory(dir.absolutePath());child.setStandardOutputFile(QProcess::nullDevice());child.setStandardErrorFile(QProcess::nullDevice());
#ifdef Q_OS_WIN
  child.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *a){a->flags|=CREATE_NO_WINDOW;a->startupInfo->dwFlags|=STARTF_USESHOWWINDOW;a->startupInfo->wShowWindow=SW_HIDE;});
#endif
  child.start();if(!child.waitForStarted(5000))return bad(failed());int pc=0;QElapsedTimer stop;
  while(child.state()!=QProcess::NotRunning){
    child.waitForFinished(40);QFile f(dir.filePath("progress"));if(f.open(QIODevice::ReadOnly)){bool ok=false;int n=f.read(8).toInt(&ok);if(ok)pc=std::max(pc,std::clamp(n,0,100));}
    if(!stop.isValid()&&progress&&progress(pc)){stop.start();write(dir.filePath("cancel"),QByteArrayView("1"));}
    if(stop.isValid()&&stop.elapsed()>=1200&&child.state()!=QProcess::NotRunning)child.kill();
  }
  if(stop.isValid()||(progress&&progress(pc))){Result res;res.cancelled=true;return res;}
  if(child.exitStatus()!=QProcess::NormalExit)return bad(failed());
  const auto resp=read(dir.filePath("result.json"),64LL*1024*1024);
  if(resp["schema"]!="gsw.crop_response/1")return bad(failed());
  if(child.exitCode()!=0||!resp["ok"].toBool())return bad(resp["error"].toString(failed()));
  Result res;res.manifest=resp["manifest"].toObject();
  const auto list=res.manifest["tiles"].toArray();if(res.manifest["schema"]!="gsw.source_cloud_crop/1"||list.isEmpty()||list.size()>Partition::MaxCells)return bad(failed());
  qint64 count=0;const QDir out(dir.filePath("tiles"));
  for(const auto &v:list){const auto t=v.toObject();const auto name=t["file"].toString();const auto n=t["count"].toInteger();
    if(name.isEmpty()||QFileInfo(name).fileName()!=name||name.contains(':')||n<=0||n>std::numeric_limits<qint64>::max()-count||!fileOk(out.filePath(name)))return bad(failed());
    count+=n;
    if(t.contains("working")){const auto f=t["working"].toString();auto parts=f.split('/');
      if(parts.size()!=2||!parts[0].startsWith("las-points-")||parts[0].contains('\\')||parts[0].contains(':')||parts[1]!="points.ply"||
         !fileOk(dir.filePath(f))||!fileOk(dir.filePath(parts[0]+"/source.lasblob")))return bad(failed());}
  }
  if(count!=res.manifest["keptPoints"].toInteger()||!fileOk(out.filePath("crop.json")))return bad(failed());
  for(const auto n:{"mask.bits","request.json","result.json","progress","cancel"}){
    const auto p=dir.filePath(n);if(QFileInfo::exists(p)&&!QFile::remove(p))return bad(io());
  }
  res.ok=true;return res;
}
int workerMain(const QString &path){
#ifdef Q_OS_WIN
  SetErrorMode(GetErrorMode()|SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);
#endif
  QDir d(path);if(!QFileInfo(path).isAbsolute()||!safeRoot(d)||QFileInfo::exists(d.filePath("tiles"))||QFileInfo::exists(d.filePath("result.json")))return 4;
  auto o=read(d.filePath("request.json"),512*1024);Request r;if(!decode(o,r))return 4;
  const auto lang=o["language"].toString();QTranslator tr;if((lang=="en_US"||lang=="zh_CN"||lang=="ja_JP")&&tr.load(":/i18n/workbench_"+lang+".qm"))QCoreApplication::installTranslator(&tr);
  int last=-1;auto outcome=runWorker(r,d,[&](int n){if(n>last){write(d.filePath("progress"),QByteArray::number(n));last=n;}return QFileInfo::exists(d.filePath("cancel"));});
  QJsonObject resp{{"schema","gsw.crop_response/1"},{"ok",outcome.ok},{"error",outcome.error},{"manifest",outcome.manifest}};
  if(!write(d.filePath("result.json"),QJsonDocument(resp).toJson(QJsonDocument::Compact)))return 4;
  return outcome.ok?0:2;
}
int commandLine(const QStringList &args){
  // Parse with QCoreApplication::arguments() so non-ASCII Windows paths survive.
  const auto system=QLocale::system().language();
  const QString language=system==QLocale::Chinese?QStringLiteral("zh_CN"):system==QLocale::Japanese?QStringLiteral("ja_JP"):QStringLiteral("en_US");
  QTranslator translator;if(translator.load(":/i18n/workbench_"+language+".qm"))QCoreApplication::installTranslator(&translator);
  auto finish=[](bool ok,const QString &error,const QJsonObject &manifest={}){
    const auto bytes=QJsonDocument(QJsonObject{{"ok",ok},{"error",error},{"result",manifest}}).toJson(QJsonDocument::Compact);
    std::fwrite(bytes.constData(),1,size_t(bytes.size()),ok?stdout:stderr);std::fputc('\n',ok?stdout:stderr);return ok?0:2;};
  if(args.size()<6)return finish(false,QCoreApplication::translate("Workbench","用法：--crop-point-cloud SOURCE NEW_DIRECTORY --bounds xmin,ymin,zmin,xmax,ymax,zmax [--grid nx,ny,nz] [--outside]"));
  Request r;r.source=QFileInfo(args[2]).absoluteFilePath();QString dst=QFileInfo(args[3]).absoluteFilePath();
  bool bounds=false,grid=false;
  for(int i=4;i<args.size();++i){const auto option=args[i];
    if(option=="--outside"&&!r.region.outside){r.region.outside=true;continue;}
    if(++i>=args.size())return finish(false,invalid());const auto values=args[i].split(',');
    if(option=="--bounds"&&!bounds&&values.size()==6){for(int k=0;k<6;++k){bool ok;double n=values[k].toDouble(&ok);if(!ok)return finish(false,invalid());(k<3?r.region.low:r.region.high)[k%3]=n;}bounds=true;}
    else if(option=="--grid"&&!grid&&values.size()==3){for(int k=0;k<3;++k){bool ok;r.region.grid[k]=values[k].toInt(&ok);if(!ok)return finish(false,invalid());}grid=true;}
    else return finish(false,invalid());
  }
  QFileInfo to(dst);if(!bounds||!Partition::valid(r.region)||to.exists()||to.isSymLink()||to.isJunction()||!to.dir().exists())return finish(false,invalid());
  QTemporaryDir arena(to.dir().filePath("cloud-crop-XXXXXX"));if(!arena.isValid())return finish(false,io());QDir dir(arena.path());
  auto result=runIsolated(r,{},dir,language,{});
  if(!result.ok||!publishDirectory(dir,dst))return finish(false,result.error.isEmpty()?io():result.error);
  return finish(true,{},result.manifest);
}
} // namespace gsw::crop
