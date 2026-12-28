#include "PortableProject.h"
#include "SnapshotPlyIdentity.h"
#include "CameraFileLookup.h"
#include "PlyPayload.h"
#include "ProjectPayloadSha256.h"
#include "MeshTexturePath.h"
#include "ScenePointEdits.h"
#include "miniz.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLockFile>
#include <QMap>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStorageInfo>
#include <QUuid>
#include <QtEndian>
#include <algorithm>
#include <limits>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace gsw::portable {
namespace {
constexpr auto format="gsw.portable_project/1";
constexpr auto cropFormat="gsw.portable_project/2";
constexpr auto localFile=".gsw-working.gsw.json";
constexpr qint64 maxJson=16*1024*1024;
constexpr int maxEntries=500000;
constexpr qint64 chunkSize=1024*1024;
const QString dataPrefix=QStringLiteral("data/");
bool containsCrop(const QJsonObject &m) {
  for (const auto &v : m.value("sceneCollection").toObject().value("objects").toArray())
    if (v.toObject().contains("pointEditKey")) return true;
  return false;
}
struct Failure { QString text; };
[[noreturn]] void invalid(const QString &detail) {throw Failure{QCoreApplication::translate("Workbench","工程包无效或损坏：%1").arg(detail)};}
[[noreturn]] void resource(const QString &detail) {throw Failure{QCoreApplication::translate("Workbench","无法收录工程资源：%1").arg(detail)};}
[[noreturn]] void io(const QString &detail) {throw Failure{QCoreApplication::translate("Workbench","无法读写工程包：%1").arg(detail)};}
[[noreturn]] void conflict() {throw Failure{QCoreApplication::translate("Workbench","工程文件已被其他会话修改。请另存为新文件，以免覆盖更改。")};}
[[noreturn]] void cancelled() {throw Failure{QCoreApplication::translate("Workbench","操作已取消；原工程文件未更改。")};}
void tick(const Progress &p,qint64 n,qint64 total) {
  if (p && !p(n,total)) cancelled();
}
QString absolute(const QString &s) {return QDir::cleanPath(QFileInfo(s).absoluteFilePath());}
QString key(const QString &s) {return s.normalized(QString::NormalizationForm_C).toCaseFolded();}
bool inside(const QString &root,const QString &path,QString *rel=nullptr) {
  const QString r=QDir(root).relativeFilePath(path);
  if(QDir::isAbsolutePath(r)||r==".."||r.startsWith("../"))return false;
  if(rel)*rel=r;
  return true;
}
bool safeRelative(const QString &s) {
  if(s.isEmpty()||s.size()>4096||s.contains('\\')||QDir::isAbsolutePath(s)||QDir::cleanPath(s)!=s)return false;
  static const QRegularExpression special(QStringLiteral("[<>:\"|?*\\x00-\\x1f]"));
  static const QRegularExpression device(QStringLiteral("^(CON|PRN|AUX|NUL|CLOCK\\$|CONIN\\$|CONOUT\\$|COM[1-9¹²³]|LPT[1-9¹²³])(?:\\.|$)"),QRegularExpression::CaseInsensitiveOption);
  const auto parts=s.split('/');
  if(parts.size()>128)return false;
  for(const auto &part:parts)if(part.isEmpty()||part=="."||part==".."||part.endsWith('.')||part.endsWith(' ')||
      special.match(part).hasMatch()||device.match(part).hasMatch())return false;
  return true;
}
bool importTransaction(const QString &s){
  static const QRegularExpression marker(QStringLiteral("^\\..+\\.(?:import-transaction\\.json|import-.+|backup-.+)$"),
                                          QRegularExpression::CaseInsensitiveOption);
  return marker.match(s.section('/',-1)).hasMatch();
}
bool localOnly(const QString &s) {
  const auto k=key(s);
  for(const QString &p:{QString(localFile),QStringLiteral(".gsw-data-migration.json"),
      QStringLiteral(".gsw/recovery-state.json"),QStringLiteral(".gsw/history"),
      QStringLiteral(".gsw/jobs/training"),QStringLiteral(".gsw/training-batches")})
    if(k==p||k.startsWith(p+'/'))return true;
  // Do not reintroduce an unfinished worker transaction on another machine.
  return importTransaction(k);
}
bool linkAt(const QFileInfo &fi) {
  if(fi.isSymLink()||fi.isJunction())return true;
#ifdef Q_OS_WIN
  const auto a=GetFileAttributesW(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(fi.absoluteFilePath()).utf16()));
  return a!=INVALID_FILE_ATTRIBUTES&&(a&FILE_ATTRIBUTE_REPARSE_POINT);
#else
  return false;
#endif
}
bool cleanAncestors(QString path) {
  for(;;){QFileInfo f(path);if(linkAt(f))return false;const QString parent=f.absolutePath();
    if(parent==f.absoluteFilePath())return true;
    path=parent;}
}
bool fresh(const QString &root) {
  if(root.isEmpty()||!QFileInfo(root).isDir()||!cleanAncestors(root))return false;
  auto names=[](const QString &dir){return QDir(dir).entryList(QDir::AllEntries|QDir::Hidden|QDir::System|QDir::NoDotAndDotDot);};
  const auto top=names(root);
  if(top.isEmpty())return true;
  const QString s=QDir(root).filePath(".gsw");
  return top==QStringList{".gsw"}&&cleanAncestors(s)&&QFileInfo(s).isDir()&&
      names(s)==QStringList{"recovery-state.json"}&&cleanAncestors(QDir(s).filePath("recovery-state.json"));
}
QByteArray smallFile(const QString &path,qint64 limit) {
  QFile f(path);
  if(!f.open(QIODevice::ReadOnly)||f.size()>limit)resource(path);
  const auto b=f.read(limit+1);if(b.size()!=f.size()||b.size()>limit)resource(path);return b;
}
QJsonObject jsonObject(const QByteArray &b,const QString &where) {
  QJsonParseError err;auto d=QJsonDocument::fromJson(b,&err);
  if(err.error!=QJsonParseError::NoError||!d.isObject())invalid(where);return d.object();
}
QString group(const QString &source) {
  return QString::fromLatin1(QCryptographicHash::hash(absolute(source).toUtf8(),QCryptographicHash::Sha256).toHex().left(24));
}
struct Entry {QString source; bool dir=false; qint64 size=0; QDateTime modified; QByteArray replacement; QByteArray sha256; bool checkedModel=false; bool e57Ply=false;};
struct Plan {
  QMap<QString,Entry> entries;
  QHash<QString,QString> names;
  QString root, target, oldManifest, freshDir, dsSource, dsDest;
  qint64 total=0; const Progress &progress;
  void add(const QString &name,const QString &src,bool dir) {
    if(!safeRelative(name)||localOnly(name))resource(name);
    const QFileInfo f(src);
    if(!f.exists()||!f.isReadable()||linkAt(f)||(dir?!f.isDir():!f.isFile()))resource(src);
    const QString folded=key(name);
    if(names.contains(folded)){
      const QString prior=names.value(folded);
      if(prior!=name||entries[prior].dir!=dir||entries[prior].source!=absolute(src))resource(name);
      return;
    }
    if(entries.size()>=maxEntries-2||(!dir&&(f.size()<0||f.size()>std::numeric_limits<qint64>::max()-total)))resource(name);
    entries.insert(name,{absolute(src),dir,dir?0:f.size(),f.lastModified(),{},{}});
    names.insert(folded,name);
    if(!dir)total+=f.size();
    if((entries.size()&255)==0)tick(progress,0,0);
  }
  void tree(const QString &src,const QString &dest) {
    if(!cleanAncestors(src))resource(src);
    if(!dest.isEmpty())add(dest,src,true);
    QDir d(src); if(!d.exists()||!d.isReadable())resource(src);
    for(const auto &f:d.entryInfoList(QDir::AllEntries|QDir::Hidden|QDir::System|QDir::NoDotAndDotDot,QDir::Name)){
      const QString n=dest.isEmpty()?f.fileName():dest+'/'+f.fileName(), p=f.absoluteFilePath();
      if(importTransaction(n))resource(p);
      if(localOnly(n)||(!oldManifest.isEmpty()&&p==oldManifest))continue;
      if(p==target||(!freshDir.isEmpty()&&p==freshDir)||linkAt(f))resource(p);
      if(f.isDir())tree(p,n);else add(n,p,false);
    }
  }
  QString resolve(const QString &rel) const {
    if(QDir::isAbsolutePath(rel))return absolute(rel);
    if(rel==".")return root;
    if(!safeRelative(rel))resource(rel);
    return QDir(root).absoluteFilePath(rel);
  }
  QString mapped(const QString &p, const QString &fallback) const {
    QString r;
    if(!dsSource.isEmpty()&&inside(dsSource,p,&r))return r=="."?dsDest:dsDest+'/'+r;
    return inside(root,p,&r)&&r!="."?r:fallback;
  }
  void file(const QString &src,const QString &dest) {
    if(!cleanAncestors(src))resource(src);
    add(dest,src,false);
  }
  void modelAssets(const QString &path,const QString &dest) {
    const QFileInfo f(path);const QDir parent=f.dir();
    const QString prefix=dest.left(dest.lastIndexOf('/')+1);
    auto take=[&](QString name){
      name.replace('\\','/');
      if(QDir::isAbsolutePath(name)||name.split('/').contains(".."))resource(name);
      name=QDir::cleanPath(name);if(!safeRelative(name))resource(name);
      file(parent.filePath(name),prefix+name);
      return prefix+name;
    };
    auto takeRecorded=[&](const QJsonObject &record){
      const auto name=take(record.value("path").toString());
      auto &entry=entries[name];
      if(record.contains("bytes")&&record.value("bytes").toInteger(-1)!=entry.size)resource(name);
      if(record.contains("sha256"))expectHash(entry,record.value("sha256").toString().toLatin1());
    };
    const QString stem=f.completeBaseName(), scale=stem+".camera-scale.json", cameras=stem+".cameras.json";
    for(const auto &n:{scale,cameras,stem+".prj"}) if(QFileInfo::exists(parent.filePath(n)))take(n);
    if(QFileInfo::exists(parent.filePath(cameras))&&!QFileInfo::exists(parent.filePath(scale)))resource(parent.filePath(scale));
    const bool isPly=f.suffix().compare("ply",Qt::CaseInsensitive)==0;
    QJsonValue qualityRef;
    if(QFileInfo::exists(parent.filePath(scale))){
      const auto m=checkedJson(prefix+scale,64*1024*1024);
      if(isPly&&m.contains("ply_sha256"))
        expectHash(entries[dest],m.value("ply_sha256").toString().toLower().toLatin1());
      const auto cam=m.value("camera_reference").toObject();
      if(!cam.isEmpty())takeRecorded(cam);
      for(const auto &a:m.value("assets").toArray())takeRecorded(a.toObject());
      qualityRef=m.value("quality_reference");
    } else if(!QFileInfo::exists(parent.filePath(cameras))) {
      const auto c = legacyCameraFileForScene(path);
      if (!c.isEmpty()) {
        // An already-managed model can keep its existing shared ancestor.
        QString r;
        if (!inside(root,c,&r) || !entries.contains(r)) file(c,prefix+"cameras.json");
      }
    }
    if(!isPly)return;
    // Older Full Mip models may have only a sidecar. Keep its exact bytes
    // and declared widths, never chase training paths or copy a sibling tree.
    const auto quality=stem+".quality.json";
    const QFileInfo sidecar(parent.filePath(quality));
    const bool hasQuality=sidecar.exists();
    if(linkAt(sidecar))resource(quality);
    if(hasQuality||(!qualityRef.isUndefined()&&!qualityRef.isNull())){
      const auto name=take(quality);
      if(!qualityRef.isUndefined()&&!qualityRef.isNull()){
        const auto ref=qualityRef.toObject();
        if(ref.value("path")!=quality||ref.value("schema")!="gsw.quality_model/1")resource(quality);
        expectHash(entries[name],ref.value("sha256").toString().toLatin1());
      }
      const auto meta=checkedJson(name,1024*1024);
      const auto representation=meta.value("representation");
      if(meta.value("schema")!="gsw.quality_model/1"||meta.value("filter")!="full_mip"||
         (representation!="fused"&&representation!="raw"))resource(quality);
      const bool fused=representation=="fused";
      if(fused&&meta.contains("fused_file")&&meta.value("fused_file")!=f.fileName())resource(quality);
      expectHash(entries[dest],meta.value(fused?"fused_sha256":"raw_source_sha256").toString().toLatin1());
      if(meta.contains("filter_widths")){
        const auto widths=meta.value("filter_widths").toObject();
        const auto rel=widths.value("path").toString();
        if(!widths.contains("sha256")||rel.contains('\\')||
           (widths.contains("frame")&&widths.value("frame")!="training"))resource(quality);
        takeRecorded(widths);
      }
    }
    QFile model(path);if(!model.open(QIODevice::ReadOnly))resource(path);
    if(model.readLine(64).trimmed()!="ply")resource(path);
    ply::Payload payload;
    bool face=false, indices=false, uv=false, texturedMesh=false, declared=false;
    qint64 n=0;
    while(!model.atEnd()&&n<16*1024*1024){
      const auto b=model.readLine(65537);n+=b.size();if(b.isEmpty()||b.size()>65536)resource(path);
      const QString l=QString::fromUtf8(b).trimmed();
      payload.observe(l);
      if(l=="end_header"){
        if (!payload.complete(model, [&] { tick(progress, 0, 0); }))
          throw Failure{QDir::toNativeSeparators(path) + QLatin1Char('\n') + ply::incompleteMessage()};
        if(texturedMesh && !declared){
          const auto image=meshTexture::implicitPath(f);
          if(!image.isEmpty())take(QFileInfo(image).fileName());
        }
        return;
      }
      // Limit implicit assets to indexed, non-empty faces with a UV list.
      // A same-stem image alongside points or bare geometry is unrelated.
      if(l.startsWith("element ") || (face && l.startsWith("property "))){
        const auto fields=l.split(' ',Qt::SkipEmptyParts);
        if(fields.first()=="element"){
          face=fields.size()>=3 && fields[1]=="face" && fields[2].toLongLong()>0;
          indices=uv=false;
        } else if(fields.size()>=5 && fields[1]=="list"){
          const auto &name=fields[4];
          indices|=name.compare("vertex_indices",Qt::CaseInsensitive)==0 || name.compare("vertex_index",Qt::CaseInsensitive)==0;
          uv|=meshTexture::faceUvNames().contains(name,Qt::CaseInsensitive);
          texturedMesh|=indices && uv;
        }
      }
      if(!hasQuality&&l.startsWith("comment GSW_QUALITY_REQUIRES_SIDECAR "))resource(quality);
      if((l=="comment gsw_coordinate_frame source"||l=="comment gsw_coordinate_frame canonical")&&
         !QFileInfo::exists(parent.filePath(scale)))resource(parent.filePath(scale));
      static const QRegularExpression tex(QStringLiteral("^comment\\s+TextureFile\\s+(.+)$"),QRegularExpression::CaseInsensitiveOption);
      const auto match=tex.match(l);
      if(match.hasMatch()){declared=true;auto s=match.captured(1).trimmed();if(s.size()>1&&((s.front()=='"'&&s.back()=='"')||(s.front()==QChar(39)&&s.back()==QChar(39))))s=s.mid(1,s.size()-2);take(s);}
    }
    resource(path);
  }
  QString model(const QString &stored) {
    if(stored.isEmpty())return {};
    const auto src=resolve(stored);
    const auto name=mapped(src,"linked-models/"+group(src)+'/'+QFileInfo(src).fileName());
    file(src,name);
    // The active path also occurs in the layer list. Check each required
    // model once, without opening unrelated historical resources.
    if (!entries[name].checkedModel) {
      modelAssets(src,name);
      entries[name].checkedModel = true;
    }
    return name;
  }
  void expectHash(Entry &entry,const QByteArray &hash) {
    if(hash.size()!=64||(!entry.sha256.isEmpty()&&entry.sha256!=hash))resource(entry.source);
    entry.sha256=hash;
  }
  QJsonObject checkedJson(const QString &name,qint64 limit=128*1024*1024) {
    auto entry=entries.find(name);
    if(entry==entries.end()||entry->dir||!cleanAncestors(entry->source))resource(name);
    const auto bytes=smallFile(entry->source,limit);
    // Pin the exact list checked here until that same list is archived.
    expectHash(*entry,QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex());
    return jsonObject(bytes,entry->source);
  }
  // Dataset references can only constrain already enumerated files.
  // Never reopen an original PC's sourcePath.
  void requireDatasetFile(const QString &relative,const QJsonObject &record) {
    if(!safeRelative(relative))resource(relative);
    const auto name=dsDest+'/'+relative;
    auto entry=entries.find(name);
    if(entry==entries.end()||entry->dir||entry->size<=0||
       !entry->replacement.isNull()||
       (record.contains("byteSize")&&record.value("byteSize").toInteger(-1)!=entry->size))
      resource(QDir(dsSource).filePath(relative));
    if(record.contains("sha256"))expectHash(*entry,record.value("sha256").toString().toLatin1());
  }
  void checkCameraFiles(const QString &source,const QString &identity) {
    const auto manifest=checkedJson(source);
    if(manifest.value("schema")!="gsw.camera_dataset/1"){
      if(!identity.isEmpty())resource(source);
      return;
    }
    if(!identity.isEmpty()&&manifest.contains("data_identity")&&manifest.value("data_identity")!=identity)
      resource(source);
    const auto views=manifest.value("views").toArray();
    if(manifest.contains("views")&&views.isEmpty())resource(source);
    for(const auto &row:views){
      const auto view=row.toObject();
      requireDatasetFile(view.value("image_path").toString(),view);
    }
    checkVersionFiles(manifest);
  }
  void checkVersionFiles(QJsonObject state) {
    // Follow the backend's single replay chain. The flat archives list is
    // redundant. Do not branch on it or reopen arbitrary filesystem paths.
    // Bound archived input and report bytes. Full replay and its separate
    // accounting for embedded requests remain with the backend.
    constexpr int maxDepth=8;
    qint64 remaining=16*1024*1024;
    for(int depth=0;;++depth){
      const auto init=state.value("initialization").toObject();
      if(init.value("kind").toString("random")!="random")
        requireDatasetFile(init.value("path").toString(),init);
      if(init.contains("materialization")&&!init.value("materialization").isNull()){
        const auto material=init.value("materialization").toObject();
        requireDatasetFile(material.value("path").toString(),material);
      }
      const auto edited=state.value("initialization_derivation");
      const bool initialized=!edited.isUndefined()&&!edited.isNull();
      const auto step=initialized?edited:state.value("scale").toObject().value("derivation");
      if(step.isUndefined()||step.isNull())return;
      const auto derivation=step.toObject();
      const auto schema=initialized?"gsw.initialization_derivation/1":"gsw.scale_derivation/1";
      if(depth>=maxDepth||derivation.value("schema")!=schema)resource(dsSource);
      const QString base=initialized?"source/initialization/":"source/scale_constraints/";
      auto bind=[&](const QString &key,const QString &folder){
        const auto record=derivation.value(key).toObject();
        const auto rel=record.value("path").toString();
        if(!rel.startsWith(base+folder)||!rel.endsWith(".json")||!record.contains("sha256"))resource(rel);
        requireDatasetFile(rel,record);
        const auto name=dsDest+'/'+rel;
        const auto size=entries[name].size;
        if(size>remaining)resource(name);
        remaining-=size;
        return name;
      };
      if(initialized)bind("report_manifest","reports/");
      const auto name=bind("input_manifest","inputs/");
      state=checkedJson(name,entries[name].size);
      if(state.value("schema")!="gsw.camera_dataset/1")resource(name);
    }
  }
  void checkImportedOriginals() {
    const auto name=dsDest+"/source/metadata_manifest.json";
    if(!entries.contains(name))return;
    const auto doc=checkedJson(name);
    const bool fixed=doc.value("version")==2&&doc.value("kind")=="fixed_camera_dataset";
    if(!fixed&&doc.value("version")!=1)return;
    // COLMAP may replace images/ with a registered subset. Only archivePath
    // identifies the retained original, not trainingPath or relativePath.
    const auto records=doc.value(fixed?"cameraSources":"files").toArray();
    for(const auto &row:records){
      const auto record=row.toObject();
      if(!fixed&&record.value("kind")!="image"&&record.value("kind")!="video")continue;
      if(fixed||record.contains("archivePath"))
        requireDatasetFile(record.value("archivePath").toString(),record);
    }
  }

  QJsonObject collect(QJsonObject m,const QString &rev) {
    const QDir d(root);
    if(!d.exists()||!cleanAncestors(root)||!cleanAncestors(target)||QFileInfo(target).isDir())resource(root);
    if(!freshDir.isEmpty()&&!fresh(freshDir))resource(freshDir);
    const bool owned=d.dirName().endsWith(".files",Qt::CaseInsensitive)||QFileInfo::exists(d.filePath(".gsw/recovery-state.json"));
    if(owned && (inside(root,target)||(!freshDir.isEmpty()&&inside(root,freshDir))))resource(target);
    if(owned)tree(root,{});
    else for(const QString &n:{QStringLiteral(".gsw"),QStringLiteral("datasets"),QStringLiteral("output")})
      if(QFileInfo::exists(d.filePath(n))){if(inside(d.filePath(n),target))resource(target);tree(d.filePath(n),n);}
    const QString dataset=m.value("datasetPath").toString();
    if(!dataset.isEmpty()){
      dsSource=resolve(dataset);
      if(QDir(dsSource).isRoot()||inside(dsSource,target)||(!freshDir.isEmpty()&&inside(dsSource,freshDir)))resource(dsSource);
      QString rel;
      dsDest=inside(root,dsSource,&rel)&&rel!="."?rel:"datasets/linked-"+group(dsSource);
      if(!entries.contains(dsDest))tree(dsSource,dsDest);
      else if(entries[dsDest].source!=dsSource||!entries[dsDest].dir)resource(dsSource);
      m["datasetPath"]=dsDest;
      checkImportedOriginals();
      auto camera=m.value("cameraDataset").toObject();
      if(!camera.isEmpty()){
        const QString source=resolve(camera.value("metadataPath").toString());
        if(!inside(dsSource,source,&rel)||!safeRelative(rel))resource(source);
        file(source,dsDest+'/'+rel);camera["metadataPath"]=dsDest+'/'+rel;m["cameraDataset"]=camera;
        const auto identity=camera.value("dataIdentity").toString();
        checkCameraFiles(dsDest+'/'+rel,identity);
        const QString cache=dsDest+"/camera_dataset_info.json";
        if(!identity.isEmpty()&&!entries.contains(cache))resource(cache);
        if(entries.contains(cache)){
          auto &entry=entries[cache]; auto info=checkedJson(cache,maxJson);
          if(!identity.isEmpty()&&info.value("dataIdentity")!=identity)resource(entry.source);
          const auto cachedPath=QDir::fromNativeSeparators(info.value("metadataPath").toString());
          if(QDir::isAbsolutePath(cachedPath)){
            if(absolute(cachedPath)!=source)resource(entry.source);
            info["metadataPath"]=rel;entry.replacement=QJsonDocument(info).toJson(QJsonDocument::Compact);
            total+=entry.replacement.size()-entry.size;
          }else if(!identity.isEmpty()&&(cachedPath.split('/').contains("..")||QDir::cleanPath(cachedPath)!=rel))
            resource(entry.source);
        }
      }
    }
    m["scenePath"]=model(m.value("scenePath").toString());
    auto collection=m.value("sceneCollection").toObject();QJsonArray objects;
    for(const auto &v:collection.value("objects").toArray()){
      auto obj=v.toObject();const auto stored=obj.value("path").toString();const auto dest=model(stored);obj["path"]=dest;
      if (obj.contains("e57PlySha256")) {
        if (dest.isEmpty() || obj["e57Station"].toObject()["schema"] != "gsw.e57_station/1")
          invalid("e57PlySha256");
        expectHash(entries[dest], obj.value("e57PlySha256").toString().toLatin1());
        entries[dest].e57Ply = true;
      }
      if (obj.contains("pointEditKey")) {
        const auto editKey = obj.value("pointEditKey").toString();
        const auto relative = pointEdits::relativeFile(editKey);
        if (relative.isEmpty() || stored.isEmpty()) invalid(QStringLiteral("pointEditKey"));
        QBitArray mask; QString error;
        if (!pointEdits::read(root, editKey, resolve(stored), obj.value("vertexCount").toInteger(), &mask, &error))
          throw Failure{error};
        file(QDir(root).filePath(relative), relative);
      }
      if(obj.value("lasCloud").toObject().value("schema").toString()=="gsw.las_points/1"){
        const auto src=resolve(stored);const QFileInfo ply(src);
        if(ply.fileName()!="points.ply"||!ply.dir().dirName().startsWith("las-points-")||!inside(root,src))resource(src);
        file(ply.dir().filePath("source.lasblob"),dest.left(dest.lastIndexOf('/')+1)+"source.lasblob");
      }
      objects.append(obj);
    }
    collection["objects"]=objects;m["sceneCollection"]=collection;
    for(const auto &v:m.value("workflowArtifacts").toArray()){
      const auto p=v.toObject().value("path").toString();
      if(!safeRelative(p))resource(p);
      if(!entries.contains(p)&&QFileInfo(d.filePath(p)).isDir())tree(d.filePath(p),p);
    }
    // Rebase the application's experiment records, not scientific metadata,
    // input images, model files, optimizer states, or arbitrary JSON strings.
    const auto mapHistoryPath=[&](const QString &p) -> QString {
      if(p.isEmpty()||!QDir::isAbsolutePath(p))return p;
      const auto src=absolute(p);QString r;
      if(!dsSource.isEmpty()&&inside(dsSource,src,&r))return r=="."?dsDest:dsDest+'/'+r;
      if(inside(root,src,&r))return r;
      const auto ref="linked-models/"+group(src)+'/'+QFileInfo(src).fileName();
      if(entries.contains(ref))return ref;
      return QStringLiteral("unavailable-history/")+group(src);
    };
    for(auto it=entries.begin();it!=entries.end();++it){
      auto &entry=it.value();
      if(entry.dir||!it.key().startsWith(".gsw/experiments/")||!it.key().endsWith(".json")||
          it.key().count('/')!=2)continue;
      const auto old=jsonObject(smallFile(entry.source,maxJson),it.key());
      if(old["version"]!=1||!old["pipeline"].isString()||!old["id"].isString())continue;
      auto record=old;
      for(const auto k:{"datasetPath","configurationPath","outputRoot","resultPath"})
        if(record.value(k).isString())record[k]=mapHistoryPath(record.value(k).toString());
      auto params=record.value("parameters").toObject();
      for(const auto k:{"projectRoot","datasetPath","datasetRoot","outputRoot","jobStore","modelDirectory","cameraDatasetPath"})
        if(params.value(k).isString())params[k]=mapHistoryPath(params.value(k).toString());
      if(record.contains("parameters"))record["parameters"]=params;
      if(record!=old){entry.replacement=QJsonDocument(record).toJson(QJsonDocument::Indented);
        total+=entry.replacement.size()-entry.size;}
    }
    m["rootPath"]=".";m.remove("pendingDataRoot");m["packageRevision"]=rev;
    return m;
  }
};

struct Archive {
  mz_zip_archive z{}; bool initialized=false,writing=false;
  ~Archive(){if(initialized){if(writing)mz_zip_writer_end(&z);else mz_zip_reader_end(&z);}}
};
size_t readBytes(void *context,mz_uint64 offset,void *dst,size_t count){
  auto &f=*static_cast<QFileDevice*>(context);
  if(offset>mz_uint64(std::numeric_limits<qint64>::max())||(f.pos()!=qint64(offset)&&!f.seek(qint64(offset))))return 0;
  const auto n=f.read(static_cast<char*>(dst),qint64(count));return n<0?0:size_t(n);
}
size_t writeBytes(void *context,mz_uint64 offset,const void *src,size_t count){
  auto &f=*static_cast<QFileDevice*>(context);
  if(offset>mz_uint64(std::numeric_limits<qint64>::max())||(f.pos()!=qint64(offset)&&!f.seek(qint64(offset))))return 0;
  const auto n=f.write(static_cast<const char*>(src),qint64(count));return n<0?0:size_t(n);
}
struct Streaming {QFileDevice *file;const Progress &progress;qint64 base,total;bool cancelled=false;qint64 transferred=0;ProjectPayloadSha256 *digest=nullptr;};
// No exception may escape through miniz's C callbacks.
size_t readStream(void *c,mz_uint64 ofs,void *buf,size_t len){
  auto &s=*static_cast<Streaming*>(c);if(s.progress&&!s.progress(s.base+qint64(ofs),s.total)){s.cancelled=true;return 0;}
  if(ofs!=mz_uint64(s.transferred))return 0;
  const auto n=readBytes(s.file,ofs,buf,len);
  if(s.digest&&n&&!s.digest->addData(QByteArrayView(static_cast<const char*>(buf),qsizetype(n))))return 0;
  s.transferred+=qint64(n);return n;
}
size_t writeStream(void *c,mz_uint64 ofs,const void *buf,size_t len){
  auto &s=*static_cast<Streaming*>(c);if(s.progress&&!s.progress(s.base+qint64(ofs),s.total)){s.cancelled=true;return 0;}
  if(ofs!=mz_uint64(s.transferred))return 0;
  const auto n=writeBytes(s.file,ofs,buf,len);
  if(s.digest&&n&&!s.digest->addData(QByteArrayView(static_cast<const char*>(buf),qsizetype(n))))return 0;
  s.transferred+=qint64(n);return n;
}
void readZip(Archive &a,QFile &f) {
  // Bound the central directory *before* miniz allocates it. Our own ZIP64
  // envelope has one disk, no ZIP comment and a standard 56-byte end record.
  const auto size=f.size();
  if(size<98||!f.seek(size-42))invalid(f.fileName());
  const auto tail=f.read(42);
  if(tail.size()!=42||!tail.startsWith("PK\x06\x07")||tail.mid(20,4)!="PK\x05\x06"||
     qFromLittleEndian<quint64>(tail.constData()+8)!=quint64(size-98)||
     qFromLittleEndian<quint32>(tail.constData()+4)!=0||qFromLittleEndian<quint32>(tail.constData()+16)!=1||
     qFromLittleEndian<quint32>(tail.constData()+24)!=0||qFromLittleEndian<quint16>(tail.constData()+40)!=0||
     !f.seek(size-98))invalid(f.fileName());
  const auto end=f.read(56);
  if(end.size()!=56||!end.startsWith("PK\x06\x06")||qFromLittleEndian<quint64>(end.constData()+4)!=44||
     qFromLittleEndian<quint64>(end.constData()+16)!=0)invalid(f.fileName());
  const auto count=qFromLittleEndian<quint64>(end.constData()+32), length=qFromLittleEndian<quint64>(end.constData()+40),
             start=qFromLittleEndian<quint64>(end.constData()+48);
  const auto length32=qFromLittleEndian<quint32>(tail.constData()+32), start32=qFromLittleEndian<quint32>(tail.constData()+36);
  if(count<2||count>maxEntries||qFromLittleEndian<quint64>(end.constData()+24)!=count||
     length>128ULL*1024*1024||start>quint64(size-98)||length!=quint64(size-98)-start||
     (length32!=0xffffffffU&&length32!=length)||(start32!=0xffffffffU&&start32!=start))invalid(f.fileName());
  a.z.m_pRead=readBytes;a.z.m_pIO_opaque=&f;
  if(f.size()<22||!mz_zip_reader_init(&a.z,mz_uint64(f.size()),0))invalid(f.fileName());
  a.initialized=true;
}
QJsonObject readManifest(Archive &a){
  const int id=mz_zip_reader_locate_file(&a.z,"project.json",nullptr,MZ_ZIP_FLAG_CASE_SENSITIVE);
  mz_zip_archive_file_stat st{};
  if(id<0||!mz_zip_reader_file_stat(&a.z,mz_uint(id),&st)||st.m_is_encrypted||st.m_method!=0||
     st.m_uncomp_size==0||st.m_uncomp_size>maxJson||st.m_comp_size!=st.m_uncomp_size)invalid("project.json");
  QByteArray b(qsizetype(st.m_uncomp_size),Qt::Uninitialized);
  if(!mz_zip_reader_extract_to_mem(&a.z,mz_uint(id),b.data(),size_t(b.size()),0))invalid("project.json");
  const auto m=jsonObject(b,"project.json");
  if(!supportsFormat(m.value("packageFormat").toString())||
     (manifestFormat(m)==cropFormat&&m.value("packageFormat")!=cropFormat)||
     m.value("schemaVersion")!=1||m.value("rootPath")!="."||
     m.contains("pendingDataRoot")||QUuid(m.value("packageRevision").toString()).isNull())invalid("project.json");
  return m;
}
void writeJson(const QString &path,const QJsonObject &m){
  const auto b=QJsonDocument(m).toJson(QJsonDocument::Compact);if(b.size()>maxJson)invalid("project.json");
  QSaveFile f(path);f.setDirectWriteFallback(false);
  if(!f.open(QIODevice::WriteOnly)||f.write(b)!=b.size()||!f.commit())io(path);
}
void checkCurrent(const QString &target,const QString &expected){
  if(expected.isEmpty())return;
  QFile input(target);if(!input.open(QIODevice::ReadOnly))conflict();Archive a;readZip(a,input);
  if(readManifest(a).value("packageRevision")!=expected)conflict();
}
QStringList safeParents(const QString &s){
  QStringList p;int i=s.indexOf('/');while(i>=0){p<<s.left(i);i=s.indexOf('/',i+1);}return p;
}
struct PathTypes {
  QHash<QString,QString> spelling;QSet<QString> files,dirs;
  void add(const QString &path,bool directory){
    const QString k=key(path);if(spelling.contains(k)&&spelling[k]!=path)invalid(path);
    spelling.insert(k,path);
    if(directory){if(files.contains(k))invalid(path);dirs.insert(k);}
    else{if(dirs.contains(k))invalid(path);files.insert(k);}
  }
  void insert(const QString &s,bool dir){for(const auto &p:safeParents(s))add(p,true);add(s,dir);}
};
// Historical snapshots are project states, not permission to collect more
// files. Rebase only known included sources; never dereference a stale link.
QJsonArray portableHistory(const Plan &plan){
  QJsonArray result;const QDir history(QDir(plan.root).filePath(".gsw/history"));
  if(!history.exists())return result;
  if(!cleanAncestors(history.absolutePath()))resource(history.absolutePath());
  QHash<QString,QString> bySource;
  for(auto it=plan.entries.cbegin();it!=plan.entries.cend();++it)bySource.insert(it.value().source,it.key());
  const auto files=history.entryInfoList({"*.snapshot.json"},QDir::Files|QDir::Hidden,QDir::Name);
  if(files.size()>100)resource(history.absolutePath());
  for(const auto &f:files){
    if(!cleanAncestors(f.absoluteFilePath()))resource(f.fileName());
    auto record=jsonObject(smallFile(f.absoluteFilePath(),maxJson),f.fileName());
    auto s=record.value("project").toObject();const QString oldRoot=s.value("rootPath").toString();
    if(s.value("schemaVersion")!=1)invalid(f.fileName());
    const auto rebase=[&](const QString &p){
      if(p.isEmpty())return QString();
      if(!QDir::isAbsolutePath(p)){if(safeRelative(p))return p;resource(p);}
      const auto direct=bySource.value(absolute(p));if(!direct.isEmpty())return direct;
      QString rel;
      if(QDir::isAbsolutePath(oldRoot)&&inside(oldRoot,p,&rel)&&safeRelative(rel))return rel;
      if(!plan.dsSource.isEmpty()&&inside(plan.dsSource,p,&rel)&&safeRelative(rel))return plan.dsDest+'/'+rel;
      // Historic-only missing assets remain missing. No absolute path or new
      // unselected external data is imported when moving between computers.
      return QStringLiteral("unavailable-history/")+group(p);
    };
    s["datasetPath"]=rebase(s["datasetPath"].toString());s["scenePath"]=rebase(s["scenePath"].toString());
    auto c=s["sceneCollection"].toObject();QJsonArray objs;
    for(const auto &v:c["objects"].toArray()){auto item=v.toObject();item["path"]=rebase(item["path"].toString());objs<<item;}
    if(!c.isEmpty()){c["objects"]=objs;s["sceneCollection"]=c;}
    auto cam=s["cameraDataset"].toObject();if(!cam.isEmpty()){cam["metadataPath"]=rebase(cam["metadataPath"].toString());s["cameraDataset"]=cam;}
    s["rootPath"]=".";s.remove("pendingDataRoot");s.remove("packageRevision");s.remove("packageFormat");s.remove("savedSnapshots");
    result.append(QJsonObject{{"snapshotId",record.value("snapshotId")},{"createdUtc",record.value("createdUtc")},{"project",s}});
  }
  return result;
}
void unpackHistory(const QJsonObject &m,const QString &root,const QString &publicFile){
  if(!m.value("savedSnapshots").isArray())invalid("savedSnapshots");
  const auto list=m["savedSnapshots"].toArray();if(list.size()>100)invalid("savedSnapshots");
  QSet<QString> ids;
  for(const auto &v:list){
    const auto rec=v.toObject();auto snap=rec["project"].toObject();
    const auto time=QDateTime::fromString(rec["createdUtc"].toString(),Qt::ISODateWithMs).toUTC();
    const auto raw=rec["snapshotId"].toString();const QUuid id(raw);
    if(!time.isValid()||id.isNull()||raw!=id.toString(QUuid::WithoutBraces)||ids.contains(raw)||
       snap["schemaVersion"]!=1||snap["rootPath"]!="."||snap.contains("pendingDataRoot")||snap.contains("savedSnapshots"))invalid("savedSnapshots");
    ids.insert(raw);
    auto ref=[](const QJsonValue &value){const auto p=value.toString();if(!p.isEmpty()&&!safeRelative(p))invalid(p);};
    ref(snap["datasetPath"]);ref(snap["scenePath"]);ref(snap["cameraDataset"].toObject()["metadataPath"]);
    for(const auto &o:snap["sceneCollection"].toObject()["objects"].toArray())ref(o.toObject()["path"]);
    for(const auto &o:snap["workflowArtifacts"].toArray())ref(o.toObject()["path"]);
    if(root.isEmpty())continue; // validate every envelope before publishing
    snap["rootPath"]=root;snap["packageRevision"]=m["packageRevision"];snap["packageFormat"]=m["packageFormat"];
    const auto dir=QDir(root).filePath(".gsw/history");if(!QDir().mkpath(dir))io(dir);
    writeJson(QDir(dir).filePath(time.toString("yyyyMMdd-HHmmsszzz")+'-'+raw+".snapshot.json"),
        {{"schemaVersion",1},{"snapshotId",raw},{"createdUtc",rec["createdUtc"]},{"project",snap},{"sourceProjectFilePath",publicFile}});
  }
}
} // namespace

QString snapshotSelectionNotice(const QJsonObject &state, const QString &root) {
  bool unpackagedModel = false;
  const QString identity = snapshotPly::notice(state, &unpackagedModel);
  // Putting back a working PLY cannot restore a different, never-packaged layer.
  if (unpackagedModel) return identity;
  if (!QDir::isAbsolutePath(root) || state.value("rootPath").toString() != root ||
      state.contains("pendingDataRoot") || !cleanAncestors(root)) return identity;

  // Mirror the working PLY selection used on restore. Ignore external paths,
  // digest entries and provenance. Walk from the live root, stopping at links.
  const auto missing = [&root](const QString &path) {
    if (!path.endsWith(".ply", Qt::CaseInsensitive) || !safeRelative(path) || localOnly(path))
      return false;
    QString current = root;
    for (const auto &part : path.split('/')) {
      current += '/' + part;
      const QFileInfo file(current);
      if (linkAt(file)) return false;
      if (!file.exists()) return true;
    }
    return !QFileInfo(current).isFile();
  };
  const auto layers = state.value("sceneCollection").toObject().value("objects").toArray();
  const bool unavailable = layers.isEmpty() ? missing(state.value("scenePath").toString())
      : std::any_of(layers.cbegin(), layers.cend(), [&](const QJsonValue &layer) {
          return missing(layer.toObject().value("path").toString());
        });
  if (!unavailable) return identity;
  return QCoreApplication::translate("Workbench", "工作 PLY 缺失或不可用，可能无法恢复。请放回原文件后重新选择快照。") +
         QLatin1Char('\n') + identity;
}

bool isFile(const QString &path){return path.endsWith(".gsw",Qt::CaseInsensitive);}
bool supportsFormat(const QString &value){return value==format||value==cropFormat;}
QString manifestFormat(const QJsonObject &state){
  if(containsCrop(state))return QString::fromLatin1(cropFormat);
  for(const auto &snapshot:state.value("savedSnapshots").toArray())
    if(containsCrop(snapshot.toObject().value("project").toObject()))return QString::fromLatin1(cropFormat);
  return QString::fromLatin1(format);
}
QString workingManifest(const QString &root){return QDir(root).filePath(QString::fromLatin1(localFile));}
bool writeWorking(const QString &root,const QJsonObject &state,QString *error){
  try{writeJson(workingManifest(root),state);return true;}catch(const Failure &f){if(error)*error=f.text;return false;}
}

bool save(const QString &target,const QString &sourceRoot,const QString &oldManifest,QJsonObject state,
          const QString &expected,const QString &freshRoot,QJsonObject *published,QString *error,const Progress &progress){
  try{
    if(!QFileInfo(QFileInfo(target).absolutePath()).isDir()||!cleanAncestors(target))resource(target);
    QLockFile lock(target+QStringLiteral(".saving.lock"));lock.setStaleLockTime(0);
    if(!lock.tryLock(0))conflict();
    checkCurrent(target,expected);
    const QString revision=QUuid::createUuid().toString(QUuid::WithoutBraces);
    Plan plan{{},{},absolute(sourceRoot),absolute(target),oldManifest,freshRoot,{},{},0,progress};
    tick(progress,0,0);state=plan.collect(state,revision);
    state["savedSnapshots"]=portableHistory(plan);
    state["packageFormat"]=manifestFormat(state);
    unpackHistory(state,{},target);
    const auto manifest=QJsonDocument(state).toJson(QJsonDocument::Compact);if(manifest.size()>maxJson)invalid("project.json");
    // The previous archive is not freed until commit. If the new work copy
    // and the destination share a volume, both must fit at once.
    qint64 overhead=manifest.size()+8192;
    for(auto it=plan.entries.cbegin();it!=plan.entries.cend();++it)overhead+=2*it.key().toUtf8().size()+256;
    const QStorageInfo destVol(QFileInfo(target).absolutePath()),workVol(freshRoot.isEmpty()?sourceRoot:freshRoot);
    const qint64 available=destVol.bytesAvailable();
    if((available>=0&&(available<overhead||plan.total>(available-overhead)/
         (!freshRoot.isEmpty()&&destVol.rootPath()==workVol.rootPath()?2:1)))||
       (!freshRoot.isEmpty()&&workVol.bytesAvailable()>=0&&plan.total>workVol.bytesAvailable()))
      io(QCoreApplication::translate("Workbench","工作区磁盘空间不足。"));
    QSaveFile output(target);output.setDirectWriteFallback(false);if(!output.open(QIODevice::WriteOnly))io(output.errorString());
    Archive a;a.writing=true;a.z.m_pWrite=writeBytes;a.z.m_pIO_opaque=&output;
    if(!mz_zip_writer_init_v2(&a.z,0,MZ_ZIP_FLAG_WRITE_ZIP64))io(target);a.initialized=true;
    if(!mz_zip_writer_add_mem(&a.z,"project.json",manifest.constData(),size_t(manifest.size()),0))io(target);
    if(!freshRoot.isEmpty()&&plan.total>std::numeric_limits<qint64>::max()/2)resource(target);
    const qint64 workTotal=plan.total*(freshRoot.isEmpty()?1:2);
    ProjectPayloadSha256 digest;
    PathTypes types;QByteArray times;times.reserve(plan.entries.size()*8);
    qint64 done=0;
    for(auto it=plan.entries.cbegin();it!=plan.entries.cend();++it){
      const auto &n=it.key();const auto &e=it.value();tick(progress,done,workTotal);
      types.insert(n,e.dir);
      const auto ms=qToLittleEndian<qint64>(e.modified.toMSecsSinceEpoch());
      times.append(reinterpret_cast<const char*>(&ms),8);
      const auto name=(dataPrefix+n+(e.dir?"/":"")).toUtf8();
      const auto copy=freshRoot.isEmpty()?QString():QDir(freshRoot).filePath(n);
      if(!copy.isEmpty()&&!QDir().mkpath(e.dir?copy:QFileInfo(copy).absolutePath()))io(copy);
      if(e.dir){if(!mz_zip_writer_add_mem(&a.z,name.constData(),nullptr,0,0))io(n);continue;}
      if(!cleanAncestors(e.source)||!QFileInfo(e.source).isFile()||QFileInfo(e.source).size()!=e.size)resource(e.source);
      QFile input(e.source);if(!input.open(QIODevice::ReadOnly))resource(e.source);
      if(!copy.isEmpty()){
        QFile dst(copy);if(!dst.open(QIODevice::WriteOnly|QIODevice::NewOnly))io(copy);
        if(!e.replacement.isNull()){if(dst.write(e.replacement)!=e.replacement.size())io(copy);}
        else{QByteArray buf(chunkSize,Qt::Uninitialized);qint64 copied=0;
          while(copied<e.size){const auto nbytes=input.read(buf.data(),std::min(chunkSize,e.size-copied));
            if(nbytes<=0||dst.write(buf.constData(),nbytes)!=nbytes)io(copy);
            copied+=nbytes;tick(progress,done+copied,workTotal);}
        }
        if(!dst.flush()||!dst.setFileTime(e.modified,QFileDevice::FileModificationTime))io(copy);dst.close();
        input.close();input.setFileName(copy);if(!input.open(QIODevice::ReadOnly))io(copy);
        done+=e.replacement.isNull()?e.size:e.replacement.size();
      }
      if(!e.replacement.isNull()){
        if(!mz_zip_writer_add_mem(&a.z,name.constData(),e.replacement.constData(),size_t(e.replacement.size()),0))io(n);
        done+=e.replacement.size();
      }else{
        Streaming s{&input,progress,done,workTotal};
        // Hash the bytes passed to miniz, including when reading a staged copy.
        if (!e.sha256.isEmpty()) {
          digest.reset(e.e57Ply ? ProjectPayloadSha256::Input::StationPly : ProjectPayloadSha256::Input::Other);
          s.digest = &digest;
        }
        if(!mz_zip_writer_add_read_buf_callback(&a.z,name.constData(),readStream,&s,mz_uint64(e.size),
                      nullptr,nullptr,0,0,nullptr,0,nullptr,0)||s.transferred!=e.size||s.cancelled){if(s.cancelled)cancelled();io(n);}
        if(s.digest&&digest.finishHex()!=e.sha256)resource(e.source);
        done+=e.size;
      }
      const QFileInfo now(e.source);if(now.size()!=e.size||now.lastModified()!=e.modified)resource(e.source);
    }
    if(!mz_zip_writer_add_mem(&a.z,"file-times.bin",times.constData(),size_t(times.size()),0)||
       !mz_zip_writer_finalize_archive(&a.z))io(target);
    const bool ended=mz_zip_writer_end(&a.z);a.initialized=false;if(!ended)io(target);
    if(!freshRoot.isEmpty())unpackHistory(state,freshRoot,target);
    state.remove("savedSnapshots");
    // Keep both previous files intact on a cancellation or failed archive
    // commit. On a successful public save the working checkpoint is secondary.
    QSaveFile checkpoint(workingManifest(freshRoot.isEmpty()?sourceRoot:freshRoot));
    checkpoint.setDirectWriteFallback(false);
    const auto json=QJsonDocument(state).toJson(QJsonDocument::Compact);
    if(!checkpoint.open(QIODevice::WriteOnly)||checkpoint.write(json)!=json.size())io(checkpoint.errorString());
    if(!freshRoot.isEmpty()&&!checkpoint.commit())io(checkpoint.errorString());
    tick(progress,workTotal,workTotal);checkCurrent(target,expected);
    if(!output.commit())io(output.errorString());
    if(freshRoot.isEmpty()&&!checkpoint.commit()&&error)
      *error=QCoreApplication::translate("Workbench","工程文件已保存，但未能更新本机恢复记录：%1").arg(checkpoint.errorString());
    *published=state;return true;
  }catch(const Failure &f){if(error)*error=f.text;return false;}
}

bool open(const QString &file,const QString &freshRoot,QJsonObject *state,QString *error,const Progress &progress){
  try{
    if(!fresh(freshRoot)||!cleanAncestors(file))invalid(file);
    QFile input(file);if(!input.open(QIODevice::ReadOnly))io(input.errorString());
    Archive archive;readZip(archive,input);const auto count=mz_zip_reader_get_num_files(&archive.z);
    if(count<1||count>maxEntries)invalid(file);
    auto manifest=readManifest(archive);unpackHistory(manifest,{},file);
    struct Item{QString path;bool directory;mz_uint index;qint64 size;};
    QList<Item> items;PathTypes types;QSet<QString> explicitNames;
    qint64 total=0;bool foundManifest=false;int timeIndex=-1;qint64 timeBytes=0;
    for(mz_uint i=0;i<count;++i){
      mz_zip_archive_file_stat st{};if(!mz_zip_reader_file_stat(&archive.z,i,&st))invalid(file);
      const auto len=mz_zip_reader_get_filename(&archive.z,i,nullptr,0);if(len<=1||len>16385)invalid(file);
      QByteArray b(len,'\0');if(mz_zip_reader_get_filename(&archive.z,i,b.data(),len)!=len)invalid(file);b.chop(1);
      const auto n=QString::fromUtf8(b);const auto mode=(st.m_external_attr>>16U)&0170000U;
      if(n.toUtf8()!=b||b.contains('\0')||st.m_is_encrypted||!st.m_is_supported||st.m_method!=0||
          st.m_comp_size!=st.m_uncomp_size||st.m_uncomp_size>mz_uint64(input.size()-total)||
          (st.m_external_attr&0x400U)||(mode && mode!=0100000U && mode!=0040000U))invalid(n);
      total+=qint64(st.m_uncomp_size);
      if(n=="project.json"){if(foundManifest||st.m_is_directory)invalid(n);foundManifest=true;continue;}
      if(n=="file-times.bin"){if(timeIndex>=0||st.m_is_directory||st.m_uncomp_size>maxEntries*8U)invalid(n);
        timeIndex=int(i);timeBytes=qint64(st.m_uncomp_size);continue;}
      if(!n.startsWith(dataPrefix))invalid(n);
      QString rel=n.sliced(dataPrefix.size());const bool dir=rel.endsWith('/');
      if(dir)rel.chop(1);
      if(!safeRelative(rel)||localOnly(rel)||dir!=bool(st.m_is_directory)||(dir&&st.m_uncomp_size)||
         (mode&&((mode==0040000U)!=dir)))invalid(n);
      if(explicitNames.contains(key(rel)))invalid(n);explicitNames.insert(key(rel));
      types.insert(rel,dir);
      items.append({rel,dir,i,qint64(st.m_uncomp_size)});
    }
    auto reference=[&](const QJsonValue &v,bool directory){
      if(!v.isString())invalid("project reference");const auto path=v.toString();if(path.isEmpty())return;
      if(!safeRelative(path)||types.spelling.value(key(path))!=path||!(directory?types.dirs:types.files).contains(key(path)))invalid(path);
    };
    reference(manifest.value("datasetPath"),true);reference(manifest.value("scenePath"),false);
    const auto camera=manifest.value("cameraDataset");
    if(!camera.isUndefined())reference(camera.toObject().value("metadataPath"),false);
    QHash<QString,QByteArray> stationHashes;
    for(const auto &v:manifest.value("sceneCollection").toObject().value("objects").toArray()){
      const auto obj=v.toObject();reference(obj.value("path"),false);
      if (obj.contains("e57PlySha256")) {
        const auto path = obj.value("path").toString();
        const auto hash = obj.value("e57PlySha256").toString().toLatin1();
        if (path.isEmpty() || obj["e57Station"].toObject()["schema"] != "gsw.e57_station/1" ||
            hash.size() != 64 || stationHashes.value(path, hash) != hash) invalid("e57PlySha256");
        stationHashes.insert(path, hash);
      }
      if (obj.contains("pointEditKey")) {
        const auto relative = pointEdits::relativeFile(obj.value("pointEditKey").toString());
        if (relative.isEmpty()) invalid(QStringLiteral("pointEditKey"));
        reference(relative, false);
      }
      if(obj.value("lasCloud").toObject().value("schema").toString()=="gsw.las_points/1"){
        const auto model=obj.value("path").toString();
        if(!model.endsWith("/points.ply")||!QFileInfo(model).dir().dirName().startsWith("las-points-"))invalid(model);
        reference(model.left(model.lastIndexOf('/')+1)+"source.lasblob",false);
      }
    }
    if(!foundManifest||timeIndex<0||timeBytes!=8*items.size())invalid(file);
    QByteArray times(timeBytes,Qt::Uninitialized);
    if(timeBytes&&!mz_zip_reader_extract_to_mem(&archive.z,mz_uint(timeIndex),times.data(),size_t(timeBytes),0))invalid("file-times.bin");
    const auto free=QStorageInfo(freshRoot).bytesAvailable();
    if(free>=0&&free<total)io(QCoreApplication::translate("Workbench","工作区磁盘空间不足。"));
    qint64 done=0;
    ProjectPayloadSha256 digest;
    for(qsizetype ordinal=0;ordinal<items.size();++ordinal){
      const auto &entry=items[ordinal];
      tick(progress,done,total);
      const auto path=QDir(freshRoot).filePath(entry.path);if(!cleanAncestors(path))invalid(path);
      if(!QDir().mkpath(entry.directory?path:QFileInfo(path).absolutePath()))io(path);
      if(entry.directory)continue;
      QFile out(path);if(!out.open(QIODevice::WriteOnly|QIODevice::NewOnly))io(path);
      Streaming stream{&out,progress,done,total};
      const auto expected = stationHashes.value(entry.path);
      if (!expected.isEmpty()) {
        digest.reset(ProjectPayloadSha256::Input::StationPly);
        stream.digest = &digest;
      }
      if(!mz_zip_reader_extract_to_callback(&archive.z,entry.index,writeStream,&stream,0)||out.size()!=entry.size||stream.transferred!=entry.size){
        if(stream.cancelled)cancelled();invalid(entry.path);}
      if (stream.digest && digest.finishHex() != expected) invalid(entry.path);
      const auto modified=QDateTime::fromMSecsSinceEpoch(qFromLittleEndian<qint64>(times.constData()+ordinal*8),Qt::UTC);
      if(!out.flush()||!out.setFileTime(modified,QFileDevice::FileModificationTime))io(path);done+=entry.size;
    }
    tick(progress,total,total);unpackHistory(manifest,freshRoot,absolute(file));manifest.remove("savedSnapshots");
    writeJson(workingManifest(freshRoot),manifest);*state=manifest;return true;
  }catch(const Failure &f){if(error)*error=f.text;return false;}
}
} // namespace gsw::portable
