#include "LasPointIO.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>
using namespace gsw::lidar;
namespace {
bool ok(bool good,const QString &message){if(!good)std::fprintf(stderr,"LAS CHECK: %s\n",qPrintable(message));return good;}
QByteArray bytes(const QString &p){QFile f(p);if(!f.open(QIODevice::ReadOnly))return {};return f.readAll();}
bool put(const QString &p,const QByteArray &b){QFile f(p);return f.open(QIODevice::WriteOnly|QIODevice::Truncate)&&f.write(b)==b.size();}
}
int main(int argc,char **argv){
  QCoreApplication app(argc,argv);if(app.arguments().size()!=3)return 2;
  const QDir in(app.arguments()[1]),out(app.arguments()[2]);if(!QDir().mkpath(out.path()))return 2;
  QTemporaryDir tmp;if(!tmp.isValid())return 2;
  for(const auto &base:QStringList{"points-0","points-1","points-2","points-3","points-6","points-7","points-8","evlr"}){
    for(bool compressed:{false,true}){
      const auto src=in.filePath(base+(compressed?".laz":".las"));auto a=importCloud(src,tmp.path());
      if(!ok(a.ok&&a.stage&&a.metadata["pointCount"].toInteger()==5,"import "+src+": "+a.error))return 2;
      const auto target=out.filePath(base+(compressed?"-from-laz.las":"-from-las.laz"));
      auto result=exportSnapshot(a.path,a.metadata,target,!compressed,{});
      if(!ok(result.ok,"exchange "+base+": "+result.error))return 2;
      if(!compressed){
        auto b=importCloud(target,tmp.path());if(!ok(b.ok,"reopen compressed result "+base+": "+b.error))return 2;
        auto back=exportSnapshot(b.path,b.metadata,out.filePath(base+"-again.las"),false,{});
        if(!ok(back.ok,"back to LAS "+base+": "+back.error))return 2;
      }
    }
  }
  auto scan=importCloud(in.filePath("points-8.laz"),tmp.path());if(!scan.ok)return 2;
  QBitArray mask(5);mask.setBit(1);mask.setBit(3);
  const auto cropped=exportSnapshot(scan.path,scan.metadata,out.filePath("retained.laz"),true,mask);
  if(!ok(cropped.ok,"retained full-source points: "+cropped.error))return 2;
  auto stages=[&]{return QDir(tmp.path()).entryList({"las-points-*"},QDir::Dirs|QDir::NoDotAndDotDot);};
  const auto before=stages();auto cancelled=importCloud(in.filePath("points-3.laz"),tmp.path(),[](int p){return p>=40;});
  if(!ok(cancelled.cancelled&&!cancelled.stage&&stages()==before,"cancel creates no layer or directory"))return 2;
  for(const auto &bad:QStringList{"truncated.las","truncated.laz","broken-table.laz","extra.las","wave.las","unknown-vlr.las","copc.laz","bad-scale.las"}){
    std::printf("Checking clean refusal: %s\n",qPrintable(bad));std::fflush(stdout);
    auto rejected=importCloud(in.filePath(bad),tmp.path());
    if(!ok(!rejected.ok&&!rejected.error.isEmpty()&&!rejected.stage&&stages()==before,"reject "+bad+" without publishing"))return 2;
  }
  const auto dest=out.filePath("unchanged.las");if(!put(dest,"KEEP"))return 2;
  auto interrupted=exportSnapshot(scan.path,scan.metadata,dest,false,{},[](int p){return p>=85;});
  if(!ok(interrupted.cancelled&&!interrupted.ok&&bytes(dest)=="KEEP","cancel late output preserves existing destination"))return 2;
  auto snap=companion(scan.path);auto data=bytes(snap);data[data.size()-1]=char(data.back()^1);if(!put(snap,data))return 2;
  auto invalid=exportSnapshot(scan.path,scan.metadata,dest,false,{});
  if(!ok(!invalid.ok&&!invalid.error.isEmpty()&&bytes(dest)=="KEEP","changed measurements fail closed"))return 2;
  std::puts("LAS_CODEC_FIELDS_PASS");return 0;
}
