#include "SourceCropPartition.h"
#include "LasPointIO.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStorageInfo>
#include <QTemporaryDir>
#include <algorithm>
#include <memory>

namespace gsw::crop {
namespace {
bool put(const QString &p,const QByteArray &data){
  QSaveFile f(p);f.setDirectWriteFallback(false);return f.open(QIODevice::WriteOnly)&&f.write(data)==data.size()&&f.commit();
}
QJsonArray xyz(const Point &p){return {p[0],p[1],p[2]};}
}
std::unique_ptr<QTemporaryDir> scratchFor(const QDir &work){
#ifdef Q_OS_WIN
  const auto system=QStorageInfo::root().rootPath();
  if(QStorageInfo(work.absolutePath()).rootPath().compare(system,Qt::CaseInsensitive)==0){
    auto volumes=QStorageInfo::mountedVolumes();
    std::stable_sort(volumes.begin(),volumes.end(),[](const auto &a,const auto &b){return a.rootPath().startsWith("D:",Qt::CaseInsensitive)&&!b.rootPath().startsWith("D:",Qt::CaseInsensitive);});
    for(const auto &v:volumes){
      if(!v.isReady()||v.isReadOnly()||v.rootPath().compare(system,Qt::CaseInsensitive)==0)continue;
      const auto folder=QDir(v.rootPath()).filePath(".Gaussian-Scene-Workbench/temporary");
      if(QDir().mkpath(folder)){auto t=std::make_unique<QTemporaryDir>(QDir(folder).filePath("cloud-crop-spool-XXXXXX"));if(t->isValid())return t;}
    }
  }
#endif
  return std::make_unique<QTemporaryDir>(work.filePath("cloud-crop-spool-XXXXXX"));
}
Result runWorker(const Request &r,const QDir &dir,const Progress &progress){
  Result result;
  try {
    poll(progress,0);const QFileInfo source(r.source);
    require(source.isAbsolute()&&source.isFile()&&!source.isSymLink()&&!source.isJunction(),changed());
    require((r.loadedBytes<0||source.size()==r.loadedBytes)&&(r.loadedModifiedMs<0||source.lastModified().toMSecsSinceEpoch()==r.loadedModifiedMs),changed());
    const bool snapshot=!r.survey.isEmpty(),survey=snapshot||source.suffix().compare("las",Qt::CaseInsensitive)==0||source.suffix().compare("laz",Qt::CaseInsensitive)==0;
    require(survey||source.suffix().compare("ply",Qt::CaseInsensitive)==0,unsuitable());
    require(dir.mkdir("tiles"),io());QDir out(dir.filePath("tiles"));
    // Only this private work directory contains spools. Do not put spools in portable projects or result folders.
    const QDir spool(r.ownedSpool);const QFileInfo si(r.ownedSpool);
    require(si.isAbsolute()&&si.isDir()&&!si.isSymLink()&&!si.isJunction()&&spool.dirName().startsWith("cloud-crop-spool-")&&
        spool.entryList(QDir::AllEntries|QDir::Hidden|QDir::System|QDir::NoDotAndDotDot).isEmpty(),io());
    Partition b(r,spool,dir.filePath("mask.bits"));QString ext="ply";
    auto phase=[&](int v){return progress&&progress(r.prepareLayers&&survey?v*78/100:v*96/100);};
    if(survey)cropLas(r,out,b,phase,ext);else cropPly(r,out,b,phase);
    QJsonArray tiles;int tileNumber=0;
    for(auto it=b.buckets().cbegin();it!=b.buckets().cend();++it,++tileNumber){
      const auto name=b.stem(it.key())+'.'+ext;const auto absolute=out.filePath(name);
      require(QFileInfo(absolute).isFile(),io());
      QJsonObject t{{"file",name},{"count",it->count},{"cell",it.key()},{"validIntensityCount",it->validIntensity},{"validColorCount",it->validColor}};
      if(r.prepareLayers)t["placementBounds"]=QJsonArray{xyz(it->first),xyz(it->low),xyz(it->high)};
      if(it->validIntensity)t["intensityRange"]=QJsonArray{it->minIntensity,it->maxIntensity};
      if(r.prepareLayers&&survey){
        poll(progress,78+20*tileNumber/int(b.buckets().size()));
        auto ls=lidar::importCloud(absolute,dir.absolutePath(),[&](int n){return progress&&progress(78+int(20.*(tileNumber+n*.01)/b.buckets().size()));});
        if(ls.cancelled)throw Cancel{};require(ls.ok&&bool(ls.stage),ls.error.isEmpty()?io():ls.error);
        require(ls.metadata["pointCount"].toInteger()==it->count,changed());
        t["working"]=dir.relativeFilePath(ls.path);t["lasCloud"]=ls.metadata;ls.stage->setAutoRemove(false);
      }
      tiles.append(t);
    }
    QJsonArray grid{r.region.grid[0],r.region.grid[1],r.region.grid[2]};
    QJsonObject published{{"schema","gsw.source_cloud_crop/1"},{"sourcePoints",b.readCount()},{"keptPoints",b.writtenCount()},
      {"boundsMin",xyz(r.region.low)},{"boundsMax",xyz(r.region.high)},{"grid",grid},{"outside",r.region.outside},
      {"sourceName",snapshot?r.survey["name"].toString():source.fileName()},{"sourceSha256",QString::fromLatin1(b.sourceDigest)},
      {"blockPayloadLimit",Partition::BufferBudget},{"peakBufferedPayload",b.peakDataBytes()},{"tiles",tiles}};
    auto portable=published;QJsonArray plain;
    for(const auto &v:tiles){auto t=v.toObject();t.remove("working");t.remove("lasCloud");t.remove("placementBounds");plain.append(t);}portable["tiles"]=plain;
    require(put(out.filePath("crop.json"),QJsonDocument(portable).toJson()),io());
    poll(progress,100);result.manifest=published;result.ok=true;
  }catch(const Error &e){result.error=e.text;}catch(const Cancel &){result.cancelled=true;}
  catch(const std::exception &){result.error=io();}
  return result;
}
bool publishDirectory(const QDir &privateDir,const QString &target){
  QFileInfo f(target);const auto clean=QDir::cleanPath(f.absoluteFilePath());
  if(target.isEmpty()||f.exists()||f.isSymLink()||f.isJunction()||!f.dir().exists()||f.fileName().isEmpty()||
     f.dir().canonicalPath()!=QFileInfo(privateDir.absolutePath()).dir().canonicalPath())return false;
  // Both are siblings on the same volume. Rename-only; never merge or overwrite a directory.
  return QDir().rename(privateDir.filePath("tiles"),clean);
}
} // namespace gsw::crop
