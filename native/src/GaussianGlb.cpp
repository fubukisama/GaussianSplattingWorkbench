#include "GaussianGlb.h"
#include "GaussianPlyTransform.h"
#include "PlyPointCloudLoader.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QtEndian>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <initializer_list>
#include <limits>

namespace gsw {
namespace {
const QString K = QStringLiteral("KHR_gaussian_splatting");
const QString S = QStringLiteral("GSW_gaussian_surfels");
constexpr quint32 Glb = 0x46546c67U, Json = 0x4e4f534aU, Bin = 0x004e4942U;
constexpr qint64 MaxGlb = std::numeric_limits<quint32>::max();
QString invalidData() {
  return QCoreApplication::translate("Workbench", "Gaussian GLB contains invalid or unrepresentable splat values. No file was written.");
}
QString unsupported() {
  return QCoreApplication::translate("Workbench", "Unsupported Gaussian GLB profile. Use a single uncompressed float32 Gaussian primitive; ordinary meshes and point-only GLBs are not imported here.");
}
QString ioError(const QFileDevice &f) {
  return QCoreApplication::translate("Workbench", "Unable to write model data: %1").arg(f.errorString());
}
void u32(QByteArray &b, quint32 v) {
  const auto little=qToLittleEndian(v); b.append(reinterpret_cast<const char*>(&little),4);
}
void f32(QByteArray &b, float f) { u32(b,std::bit_cast<quint32>(f)); }
void f64(QByteArray &b, double d) {
  const auto little=qToLittleEndian(std::bit_cast<quint64>(d)); b.append(reinterpret_cast<const char*>(&little),8);
}
quint32 get32(const char *p) { return qFromLittleEndian<quint32>(p); }
QString shKey(int l, int m) { return K+QStringLiteral(":SH_DEGREE_%1_COEF_%2").arg(l).arg(m); }
ModelExportOptions basisChange(bool toGlb, double factor=1.0) {
  ModelExportOptions o;
  const float h=static_cast<float>(std::sqrt(.5));
  o.transform.rotation=QQuaternion(h,toGlb?-h:h,0,0); o.sceneUnitScale=factor;
  return o;
}
struct Field { QString name; int dim; };
QVector<Field> layout(int dims,int degree) {
  QVector<Field> fields{{QStringLiteral("POSITION"),3},{K+QStringLiteral(":ROTATION"),4},
      {dims==2?S+QStringLiteral(":TANGENT_SCALE"):K+QStringLiteral(":SCALE"),dims},
      {K+QStringLiteral(":OPACITY"),1}};
  for(int l=0;l<=degree;++l) for(int m=0;m<=2*l;++m) fields.append({shKey(l,m),3});
  return fields;
}
QString typeFor(int components) {
  return components==1?QStringLiteral("SCALAR"):QStringLiteral("VEC%1").arg(components);
}
QJsonArray array3(const std::array<double,3> &a) { return {a[0],a[1],a[2]}; }
bool sameFile(const QFileInfo &a,const QFileInfo &b) {
  return a.absoluteFilePath()==b.absoluteFilePath() ||
      (a.exists() && b.exists() && a==b);
}
bool unchanged(const QString &path,qint64 size,QDateTime modified) {
  const QFileInfo f(path); return f.size()==size && f.lastModified()==modified;
}
QString sourceChanged() {
  return QCoreApplication::translate("Workbench", "The source model changed during export. Please try again after processing finishes.");
}
} // namespace

ModelExportResult exportGaussianGlb(const ModelExportOptions &o, double metres,
                                    const std::function<bool()> &beginCommit) {
  ModelExportResult r;
  const QFileInfo before(o.sourcePath);
  const auto size=before.size(); const auto time=before.lastModified();
  if(sameFile(before,QFileInfo(o.destinationPath)) || !std::isfinite(metres) || metres<=0) {
    r.error=invalidData(); return r;
  }
  QSaveFile dest(o.destinationPath); dest.setDirectWriteFallback(false);
  const detail::GaussianPlyTransform edit(o), basis(basisChange(true,metres));
  detail::GaussianBakeValues v;
  qint64 count=0,written=0,bytes=0; int stride=0,degree=0,reserve=0;
  SceneCoordinate3D origin{};
  std::array<double,3> lo{},hi{};
  QJsonObject root; QJsonArray accessors;
  QByteArray batch; batch.reserve(1024*1024+256);
  const auto fail=[&](const QString &s){r.error=s;return false;};
  const auto flush=[&](){if(dest.write(batch)!=batch.size())return fail(ioError(dest));batch.clear();return true;};
  PlyGaussianVisitor visitor;
  visitor.cancelled=[&](int percent){r.cancelled=o.progress && o.progress(std::min(98,percent));return r.cancelled;};
  visitor.beginWithDimensions=[&](qint64 n,int l,bool antialiased,int dims) {
    if(l>3 || antialiased)
      return fail(QCoreApplication::translate("Workbench", "This Gaussian GLB profile supports SH degrees 0–3 and no additional antialiasing filter. Use PLY to preserve this model without loss."));
    if(!o.deletedVertices.isEmpty() && o.deletedVertices.size()!=n)
      return fail(QCoreApplication::translate("Workbench", "The edit state no longer matches the source PLY vertex count."));
    count=n-o.deletedVertices.count(true);
    if(count<=0) return fail(QCoreApplication::translate("Workbench", "No geometry remains to export."));
    degree=l; v.dimensions=dims; v.sh.resize(3*((l+1)*(l+1)-1));
    QJsonObject attrs;
    for(const auto &field:layout(dims,l)) {
      attrs[field.name]=accessors.size();
      accessors.append(QJsonObject{{"bufferView",0},{"byteOffset",stride},{"componentType",5126},
                                   {"count",count},{"type",typeFor(field.dim)}});
      stride+=4*field.dim;
    }
    if(count>(MaxGlb-65536)/stride)
      return fail(QCoreApplication::translate("Workbench", "The model exceeds the selected format's size limit. Use PLY or OBJ instead."));
    bytes=count*stride;
    QJsonObject kernel{{"kernel",dims==2?"surfel":"ellipse"},{"projection",dims==2?"rayPlane":"perspective"},
                       {"sortingMethod","cameraDistance"},{"colorSpace","srgb_rec709_display"}};
    QJsonArray required{K};
    if(dims==2) {required.append(S); kernel["extensions"]=QJsonObject{{S,QJsonObject{{"version",1}}}};}
    QJsonObject primitive{{"mode",0},{"attributes",attrs},{"extensions",QJsonObject{{K,kernel}}}};
    root={{"asset",QJsonObject{{"version","2.0"},{"generator","Gaussian Splatting Workbench"}}},
          {"scene",0},{"scenes",QJsonArray{QJsonObject{{"nodes",QJsonArray{0}}}}},
          {"meshes",QJsonArray{QJsonObject{{"primitives",QJsonArray{primitive}}}}},
          {"extensionsUsed",required},{"extensionsRequired",required},{"buffers",QJsonArray{QJsonObject{{"byteLength",bytes}}}},
          {"bufferViews",QJsonArray{QJsonObject{{"buffer",0},{"byteLength",bytes},{"byteStride",stride},{"target",34962}}}},
          {"accessors",accessors}};
    // Reserve bounded in-file JSON padding. Stream once directly into the
    // transactional destination, then patch min/max and float64 world origin.
    reserve=(QJsonDocument(root).toJson(QJsonDocument::Compact).size()+1024+3)&~3;
    const qint64 total=28LL+reserve+bytes;
    if(total>MaxGlb) return fail(invalidData());
    if(!dest.open(QIODevice::WriteOnly)) return fail(ioError(dest));
    QByteArray h; u32(h,Glb); u32(h,2); u32(h,quint32(total)); u32(h,reserve); u32(h,Json);
    h.append(reserve,' '); u32(h,quint32(bytes)); u32(h,Bin);
    return dest.write(h)==h.size() || fail(ioError(dest));
  };
  visitor.gaussian=[&](qint64 index,const std::array<double,86> &a) {
    if(!o.deletedVertices.isEmpty() && o.deletedVertices.testBit(index))return true;
    const auto p=exportPosition({a[0],a[1],a[2]},o);
    if(!p.isFinite() || !std::isfinite(a[6]))return fail(invalidData());
    if(!written)origin=p;
    const std::array<double,3> pos{(p.x-origin.x)*metres,(p.z-origin.z)*metres,-(p.y-origin.y)*metres};
    for(int i=0;i<3;++i){
      const float f=static_cast<float>(pos[i]); if(!std::isfinite(f))return fail(invalidData());
      lo[i]=written?std::min(lo[i],double(f)):f; hi[i]=written?std::max(hi[i],double(f)):f; f32(batch,f);
    }
    std::copy_n(a.begin()+7,3,v.logScale.begin());std::copy_n(a.begin()+10,4,v.quaternion.begin());
    std::copy_n(a.begin()+14,v.sh.size(),v.sh.begin());
    if((o.applyTransform && !edit.apply(v,r.error)) || !basis.apply(v,r.error)) return false;
    for(int c:{1,2,3,0}) f32(batch,static_cast<float>(v.quaternion[c]));
    for(int i=0;i<v.dimensions;++i){
      const float s=static_cast<float>(std::exp(v.logScale[i])); if(!std::isfinite(s)||s<=0)return fail(invalidData());
      f32(batch,s);
    }
    const double e=std::exp(-std::abs(a[6])); f32(batch,static_cast<float>(a[6]>=0?1/(1+e):e/(1+e)));
    const int shRest=(degree+1)*(degree+1)-1;
    for(int i=0;i<=shRest;++i)for(int c=0;c<3;++c){
      const float f=static_cast<float>(i?v.sh[c*shRest+i-1]:a[3+c]);if(!std::isfinite(f))return fail(invalidData());f32(batch,f);
    }
    ++written;return batch.size()<1024*1024 || flush();
  };
  QString readError;
  if(!PlyPointCloudLoader::visitSourceGaussians(o.sourcePath,visitor,readError)) {
    if(!r.cancelled && r.error.isEmpty())r.error=readError.isEmpty()?invalidData():readError;
    return r;
  }
  if(written!=count || !flush() || dest.pos()!=28LL+reserve+bytes) {if(r.error.isEmpty())r.error=invalidData();return r;}
  auto position=accessors[0].toObject();position["min"]=array3(lo);position["max"]=array3(hi);
  accessors[0]=position; root["accessors"]=accessors;
  const std::array<double,3> t{origin.x*metres,origin.z*metres,-origin.y*metres};
  if(!std::all_of(t.begin(),t.end(),[](double x){return std::isfinite(x);})) {r.error=invalidData();return r;}
  root["nodes"]=QJsonArray{QJsonObject{{"mesh",0},{"translation",array3(t)}}};
  auto json=QJsonDocument(root).toJson(QJsonDocument::Compact);
  if(json.size()>reserve || !dest.seek(20) || dest.write(json)!=json.size()) {r.error=ioError(dest);return r;}
  if(o.progress && o.progress(99)){r.cancelled=true;return r;}
  if (beginCommit && !beginCommit()) { r.cancelled = true; return r; }
  if(!unchanged(o.sourcePath,size,time)){r.error=sourceChanged();return r;}
  if(!dest.commit()){r.error=ioError(dest);return r;}r.success=true;return r;
}
namespace {
struct Page { qint64 start; int stride, width; QByteArray data; };
struct ReadField { int page, offset, dims; };

// The working copy cannot represent additional storage or appearance contracts.
// Keep application metadata opaque, without interpreting it as scene data.
bool knownKeys(const QJsonObject &o, std::initializer_list<const char *> keys) {
  for (auto it=o.constBegin(); it!=o.constEnd(); ++it) {
    if (it.key()==QLatin1String("extras")) continue;
    if (std::none_of(keys.begin(),keys.end(),[&](const char *key){return it.key()==QLatin1String(key);}))
      return false;
  }
  return true;
}
bool profileExtensions(const QJsonArray &names, bool surfel) {
  return names.size()==(surfel?2:1) && names.contains(K) && (!surfel || names.contains(S));
}
bool onlyMember(const QJsonArray &a,int index) {
  return a.size()==1 && a[0].toInteger(-1)==index;
}
bool finite3(const QJsonArray &a) {
  return a.size()==3 && std::all_of(a.cbegin(),a.cend(),[](const QJsonValue &v) {
    return v.isDouble() && std::isfinite(v.toDouble());
  });
}
}

ModelExportResult importGaussianGlbToPly(const QString &source,const QString &destination,
                                         const std::function<bool(int)> &cancel) {
  ModelExportResult result;
  const auto fail=[&](const QString &s){result.error=s;return result;};
  if(sameFile(QFileInfo(source),QFileInfo(destination)))
    return fail(QCoreApplication::translate("Workbench","Choose a new file name; model export cannot overwrite its source."));
  QFile f(source);
  if(!f.open(QIODevice::ReadOnly)) return fail(QCoreApplication::translate("Workbench","Unable to open source GLB: %1").arg(f.errorString()));
  const auto size=f.size(); const auto time=QFileInfo(source).lastModified();
  const auto h=f.read(20);
  if(h.size()!=20||get32(h.data())!=Glb||get32(h.data()+4)!=2||get32(h.data()+8)!=size||get32(h.data()+16)!=Json)
    return fail(unsupported());
  const qint64 jsonBytes=get32(h.data()+12);
  if(jsonBytes<=0||jsonBytes%4||jsonBytes>4*1024*1024||jsonBytes>size-28)return fail(unsupported());
  const auto root=QJsonDocument::fromJson(f.read(jsonBytes)).object();
  const auto bh=f.read(8);const qint64 binOffset=f.pos();
  if(bh.size()!=8||get32(bh.data()+4)!=Bin)return fail(unsupported());
  const qint64 binSize=get32(bh.data());
  if(binSize!=size-binOffset||binSize%4 || root["asset"].toObject()["version"].toString()!="2.0")return fail(unsupported());
  const auto asset=root["asset"].toObject();
  if(!knownKeys(root,{"asset","scene","scenes","nodes","meshes","buffers","bufferViews","accessors",
                      "extensionsUsed","extensionsRequired","materials"}) ||
     !knownKeys(asset,{"version","minVersion","generator","copyright"}) ||
     (asset.contains("minVersion") && asset["minVersion"].toString()!="2.0")) return fail(unsupported());
  const auto buffers=root["buffers"].toArray(),nodes=root["nodes"].toArray(),meshes=root["meshes"].toArray(),
      scenes=root["scenes"].toArray(),views=root["bufferViews"].toArray(),access=root["accessors"].toArray();
  if(buffers.size()!=1||nodes.size()!=1||meshes.size()!=1||scenes.size()!=1||!onlyMember(scenes[0].toObject()["nodes"].toArray(),0)
     || (root.contains("scene") && root["scene"].toInteger(-1)!=0)
     || !knownKeys(scenes[0].toObject(),{"name","nodes"})
     || !knownKeys(buffers[0].toObject(),{"name","byteLength"}))return fail(unsupported());
  const qint64 logical=buffers[0].toObject()["byteLength"].toInteger(-1);
  if(logical<=0||logical>binSize||binSize-logical>3)return fail(unsupported());
  const auto padding=binSize-logical;
  if(padding && (!f.seek(binOffset+logical) || f.read(padding)!=QByteArray(padding,'\0')))
    return fail(unsupported());
  const auto node=nodes[0].toObject(); const auto mesh=meshes[0].toObject();
  if(!knownKeys(node,{"name","mesh","translation"}) || node["mesh"].toInteger(-1)!=0 ||
     !knownKeys(mesh,{"name","primitives"}))return fail(unsupported());
  const QJsonArray t=node.value("translation").isUndefined()?QJsonArray{0,0,0}:node["translation"].toArray();
  if(!finite3(t))return fail(unsupported());
  const auto primitives=mesh["primitives"].toArray(); if(primitives.size()!=1)return fail(unsupported());
  const auto prim=primitives[0].toObject(); const auto ext=prim["extensions"].toObject();
  if(!knownKeys(prim,{"mode","attributes","extensions","material"}) ||
     prim["mode"].toInteger(-1)!=0 || ext.size()!=1 || !ext.contains(K))return fail(unsupported());
  // A fallback material is ignored by the ellipse kernel. It must still reference a material.
  if(prim.contains("material")) {
    const auto index=prim["material"].toInteger(-1);
    const auto materials=root["materials"].toArray();
    if(index<0 || index>=materials.size() || !materials[index].isObject())return fail(unsupported());
  }
  const auto kernel=ext[K].toObject();
  const bool surfel=kernel["kernel"].toString()=="surfel"; const int dims=surfel?2:3;
  if(!knownKeys(kernel,{"kernel","colorSpace","projection","sortingMethod","extensions"}) ||
     (!surfel && kernel["kernel"].toString()!="ellipse") || kernel["colorSpace"].toString()!="srgb_rec709_display"
     || ((surfel || kernel.contains("projection")) && kernel["projection"].toString()!=(surfel?"rayPlane":"perspective"))
     || (kernel.contains("sortingMethod") && kernel["sortingMethod"].toString()!="cameraDistance"))return fail(unsupported());
  const auto nested=kernel.value("extensions").toObject();
  // The writer always requires K. Retain RC2's support for an optional ellipse
  // extension when the standard 3D asset omits extensionsRequired altogether.
  if(!profileExtensions(root["extensionsUsed"].toArray(),surfel) ||
     ((surfel || root.contains("extensionsRequired")) &&
       !profileExtensions(root["extensionsRequired"].toArray(),surfel)))return fail(unsupported());
  if(surfel) {
    const auto disc=nested[S].toObject();
    if(nested.size()!=1 || !knownKeys(disc,{"version"}) || disc["version"].toInteger(-1)!=1)
      return fail(unsupported());
  } else if(kernel.contains("extensions"))return fail(unsupported());
  const auto attrs=prim["attributes"].toObject();
  int degree=0;for(int l=1;l<=3;++l)if(attrs.contains(shKey(l,0)))degree=l;
  auto expected=layout(dims,degree);
  // COLOR_0 may supplement a splat for a point fallback. It is never a source
  // of SH, but must not bypass index, count, format or range validation.
  if(attrs.contains("COLOR_0")) {
    const auto color=attrs["COLOR_0"].toInteger(-1);
    if(color<0 || color>=access.size())return fail(unsupported());
    const auto type=access[color].toObject()["type"].toString();
    expected.append({QStringLiteral("COLOR_0"),type=="VEC4"?4:3});
  }
  // A partial band, unknown Gaussian attribute or mixed 2D/3D schema must not
  // become a plausible-looking truncated model.
  for(auto it=attrs.begin();it!=attrs.end();++it) {
    if(std::none_of(expected.cbegin(),expected.cend(),[&](const Field& a){return a.name==it.key();}))return fail(unsupported());
  }
  qint64 count=-1;QVector<Page> pages;QVector<ReadField> fields;
  QVector<qint64> unstridedViews;
  std::array<float,3> declaredMin{},declaredMax{},observedMin{},observedMax{};
  for(const auto &field:expected){
    const auto index=attrs.value(field.name).toInteger(-1);
    if(index<0||index>=access.size())return fail(unsupported());
    const auto a=access[index].toObject();const auto vi=a["bufferView"].toInteger(-1);
    const bool color=field.name==QLatin1String("COLOR_0");
    const auto component=a["componentType"].toInteger(-1);
    const int unit=component==5126?4:color && component==5123?2:color && component==5121?1:0;
    const int width=unit*field.dim;
    if(vi<0||vi>=views.size()||!unit||a["type"].toString()!=typeFor(field.dim)
       || !knownKeys(a,{"name","bufferView","componentType","count","type","normalized","min","max","byteOffset"})
       || (a.contains("normalized") && !a["normalized"].isBool())
       || a.value("normalized").toBool()!=(unit!=4))return fail(unsupported());
    if(field.name==QLatin1String("POSITION")) {
      const auto lo=a["min"].toArray(), hi=a["max"].toArray();
      if(!finite3(lo) || !finite3(hi))return fail(unsupported());
      for(int c=0;c<3;++c) {
        declaredMin[c]=float(lo[c].toDouble());
        declaredMax[c]=float(hi[c].toDouble());
        if(!std::isfinite(declaredMin[c]) || !std::isfinite(declaredMax[c]) ||
           declaredMin[c]>declaredMax[c])return fail(unsupported());
      }
    }
    if(count<0)count=a["count"].toInteger(-1);
    if(count<=0||count>MaxGlb/4||count!=a["count"].toInteger(-1))return fail(unsupported());
    const auto w=views[vi].toObject();
    const auto integer=[](const QJsonObject &object,const char *key,qint64 fallback){return object.contains(key)?object[key].toInteger(-1):fallback;};
    const auto base=integer(w,"byteOffset",0),len=integer(w,"byteLength",-1),off=integer(a,"byteOffset",0),
        stride=integer(w,"byteStride",width);
    if(!knownKeys(w,{"name","buffer","byteOffset","byteLength","byteStride","target"}) ||
       w["buffer"].toInteger(-1)!=0 || integer(w,"target",34962)!=34962 ||
       base<0||base>logical||len<=0||len>logical-base||off<0||off>len||base%unit||off%4||
       stride<width||stride>252||stride>len||stride%4||
       (count-1)*stride+width>len-off)return fail(unsupported());
    if(!w.contains("byteStride")) {
      if(unstridedViews.contains(vi))return fail(unsupported());
      unstridedViews.append(vi);
    }
    if(color)continue;
    const int relative=off+field.dim*4<=stride?int(off):0;
    const qint64 first=base+off-relative;
    int group=0;while(group<pages.size()&&(pages[group].start!=first||pages[group].stride!=stride))++group;
    if(group==pages.size())pages.append({first,int(stride),0,{}});
    pages[group].width=std::max(pages[group].width,relative+4*field.dim);
    fields.append({group,relative,field.dim});
  }
  const int rest=(degree+1)*(degree+1)-1;
  QSaveFile dst(destination);dst.setDirectWriteFallback(false);
  if(!dst.open(QIODevice::WriteOnly))return fail(ioError(dst));
  QByteArray header="ply\nformat binary_little_endian 1.0\ncomment units m\nelement vertex "+QByteArray::number(count)+"\n";
  for(auto k:{"x","y","z"})header+="property double "+QByteArray(k)+'\n';
  for(auto k:{"f_dc_0","f_dc_1","f_dc_2","opacity"})header+="property float "+QByteArray(k)+'\n';
  for(int i=0;i<dims;++i)header+="property float scale_"+QByteArray::number(i)+'\n';
  for(int i=0;i<4;++i)header+="property float rot_"+QByteArray::number(i)+'\n';
  for(int i=0;i<rest*3;++i)header+="property float f_rest_"+QByteArray::number(i)+'\n';
  header+="end_header\n";
  if(dst.write(header)!=header.size())return fail(ioError(dst));
  const detail::GaussianPlyTransform inverse(basisChange(false));
  detail::GaussianBakeValues v;v.dimensions=dims;v.sh.resize(rest*3);
  QByteArray data;
  for(qint64 first=0;first<count;){
    if(cancel && cancel(int(first*98/count))){result.cancelled=true;return result;}
    const int n=int(std::min<qint64>(2048,count-first));
    for(auto &page:pages){
      const qint64 bytes=(n-1)*page.stride+page.width;
      if(!f.seek(binOffset+page.start+first*page.stride)||(page.data=f.read(bytes)).size()!=bytes)return fail(unsupported());
    }
    data.clear();
    for(int j=0;j<n;++j){
      const auto value=[&](int field,int component)->double{
        const auto &a=fields[field];const auto &p=pages[a.page];
        return std::bit_cast<float>(get32(p.data.constData()+p.stride*j+a.offset+component*4));
      };
      // Bounds describe the float32 local accessor, before the node's double
      // translation and the Y-up to Z-up conversion. No second pass or point array.
      const std::array<double,3> local{value(0,0),value(0,1),value(0,2)};
      for(int c=0;c<3;++c) {
        const float x=float(local[c]);
        observedMin[c]=(first || j)?std::min(observedMin[c],x):x;
        observedMax[c]=(first || j)?std::max(observedMax[c],x):x;
      }
      const std::array<double,3> pos{t[0].toDouble()+local[0],-t[2].toDouble()-local[2],t[1].toDouble()+local[1]};
      for(double x:pos){if(!std::isfinite(x))return fail(invalidData());f64(data,x);}
      for(int c=0;c<3;++c){const auto dc=value(4,c);if(!std::isfinite(dc))return fail(invalidData());f32(data,float(dc));}
      const auto op=value(3,0);
      if(!(op>=0&&op<=1))return fail(invalidData());
      // Exact endpoint opacities in linear float32; finite logits are safe for the native loader.
      f32(data,float(op==0?-104.:op==1?37.:std::log(op)-std::log1p(-op)));
      v.quaternion={value(1,3),value(1,0),value(1,1),value(1,2)};
      double norm2=0;for(double q:v.quaternion)norm2+=q*q;
      if(!std::isfinite(norm2)||std::abs(norm2-1)>.0002)return fail(invalidData());
      for(int i=0;i<dims;++i){const auto s=value(2,i);if(!(s>0)||!std::isfinite(s))return fail(invalidData());v.logScale[i]=std::log(s);}
      for(int c=0;c<3;++c)for(int i=0;i<rest;++i)v.sh[c*rest+i]=value(5+i,c);
      if(!inverse.apply(v,result.error))return result;
      for(int i=0;i<dims;++i)f32(data,float(v.logScale[i]));
      for(double q:v.quaternion)f32(data,float(q));
      for(double coeff:v.sh){const float fcoeff=float(coeff);if(!std::isfinite(fcoeff))return fail(invalidData());f32(data,fcoeff);}
    }
    if(dst.write(data)!=data.size())return fail(ioError(dst));first+=n;
  }
  if(observedMin!=declaredMin || observedMax!=declaredMax)return fail(invalidData());
  if(cancel && cancel(99)){result.cancelled=true;return result;}
  if(!unchanged(source,size,time))return fail(sourceChanged());
  if(!dst.commit())return fail(ioError(dst));result.success=true;return result;
}
} // namespace gsw
