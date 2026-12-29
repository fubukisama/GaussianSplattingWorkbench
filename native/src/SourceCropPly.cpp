#include "SourceCropPartition.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QtEndian>
#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <limits>

namespace gsw::crop {
namespace {
// Geometry visitors unpack attributes and preview caches drop rows. This reader
// keeps the original row bytes (including ASCII spelling and unknown scalars).
constexpr qsizetype MaxHeader=1024*1024, MaxRow=1024*1024, Block=1024*1024;
enum class Type { I8,U8,I16,U16,I32,U32,F32,F64 };
struct Field{QByteArray name;Type type;int offset;};
struct Layout{
  QList<QByteArray> lines;QVector<Field> fields;int countLine=-1,e57Line=-1,width=0,ix=-1,iy=-1,iz=-1,intensity=-1,ivalid=-1,cvalid=-1;
  bool ascii=false,big=false,rgb=false; qint64 count=0;QJsonObject embeddedStation;
};
Type type(const QByteArray &s){
  if(s=="char"||s=="int8")return Type::I8;if(s=="uchar"||s=="uint8")return Type::U8;
  if(s=="short"||s=="int16")return Type::I16;if(s=="ushort"||s=="uint16")return Type::U16;
  if(s=="int"||s=="int32")return Type::I32;if(s=="uint"||s=="uint32")return Type::U32;
  if(s=="float"||s=="float32")return Type::F32;if(s=="double"||s=="float64")return Type::F64;
  throw Error{unsuitable()};
}
int bytes(Type t){constexpr int n[]{1,1,2,2,4,4,4,8};return n[int(t)];}
Layout layout(QFile &f,QCryptographicHash &hash){
  Layout h;bool ended=false,format=false,vertex=false,scale=false,rotation=false,dc=false,sh=false,opacity=false;qsizetype n=0;int elements=0;
  bool red=false,green=false,blue=false;
  while(!f.atEnd()&&n<MaxHeader){
    auto line=f.readLine(MaxHeader-n+1);if(line.isEmpty()||!line.endsWith('\n'))throw Error{unsuitable()};
    n+=line.size();hash.addData(line);const int ln=h.lines.size();h.lines.append(line);
    auto s=line.simplified();if(!ln){require(s=="ply",unsuitable());continue;}
    if(s.startsWith("comment ")||s=="comment"||s.startsWith("obj_info ")){
      require(!s.contains("GSW_QUALITY_REQUIRES_SIDECAR")&&!s.startsWith("comment TextureFile "),unsuitable());
      if(s.startsWith("comment gsw_e57_station ")){
        h.embeddedStation=QJsonDocument::fromJson(QByteArray::fromBase64(s.mid(24))).object();
        require(h.e57Line<0&&h.embeddedStation["schema"]=="gsw.e57_station/1",unsuitable());h.e57Line=ln;
      }continue;
    }
    const auto p=s.split(' ');
    if(p[0]=="format"&&p.size()==3&&!format&&!elements&&p[2]=="1.0"){
      h.ascii=p[1]=="ascii";h.big=p[1]=="binary_big_endian";
      require(h.ascii||h.big||p[1]=="binary_little_endian",unsuitable());format=true;
    }else if(p[0]=="element"&&p.size()==3&&format){
      bool ok=false;auto num=p[2].toLongLong(&ok);require(ok&&num>=0,unsuitable());++elements;vertex=p[1]=="vertex";
      if(vertex){require(h.countLine<0&&num>0,unsuitable());h.countLine=ln;h.count=num;}
      else require(num==0,unsuitable()); // mesh/auxiliary elements may refer to source row ids
    }else if(p[0]=="property"&&elements){
      if(!vertex)continue;
      require(p.size()==3&&h.fields.size()<1024,unsuitable());const auto name=p[2];const auto st=type(p[1]);
      require(std::none_of(h.fields.cbegin(),h.fields.cend(),[&](const auto &a){return a.name==name;}),unsuitable());
      const int i=h.fields.size();
      // Match the native reader without folding arbitrary survey fields or rewriting the header.
      const auto key=name.toLower();
      if(key=="x"||key=="y"||key=="z"){
        int &axis=key=="x"?h.ix:(key=="y"?h.iy:h.iz);
        if(axis>=0)throw Error{QCoreApplication::translate("Workbench",
            "Multiple PLY vertex fields match coordinate %1. "
            "Check the source and keep one column per axis in a separate copy.").arg(QString::fromLatin1(key))};
        axis=i;
      }else if(name=="intensity")h.intensity=i;else if(name=="intensity_valid"||name=="e57_intensity_valid")h.ivalid=i;
      else if(name=="text_color_valid"||name=="e57_color_valid")h.cvalid=i;
      else {
        // Match the PLY loader's case-insensitive RGB aliases. A single survey scalar is not RGB.
        red|=key=="red"||key=="r"||key=="diffuse_red";
        green|=key=="green"||key=="g"||key=="diffuse_green";
        blue|=key=="blue"||key=="b"||key=="diffuse_blue";
      }
      scale|=key=="scale_0";rotation|=key=="rot_0";dc|=key=="f_dc_0";sh|=key.startsWith("f_rest_");opacity|=key=="opacity";
      h.fields.append({name,st,h.width});h.width+=bytes(st);
    }else if(s=="end_header"){ended=true;break;}else throw Error{unsuitable()};
  }
  // Match the existing source export classification: one unrelated survey
  // scalar named scale_0 alone is not a 3D or 2D Gaussian representation.
  const bool splat=(scale&&rotation)||((scale||rotation)&&(dc||sh||opacity))||(sh&&opacity);
  require(ended&&format&&h.countLine>=0&&h.ix>=0&&h.iy>=0&&h.iz>=0&&h.width>0&&!splat,unsuitable());
  h.rgb=red&&green&&blue;
  return h;
}
template<class U> U from(const char *p,bool big){return big?qFromBigEndian<U>(p):qFromLittleEndian<U>(p);}
double binary(const Field &f,const char *r,bool big){
  auto p=r+f.offset;
  switch(f.type){
    case Type::I8:return qint8(*p); case Type::U8:return quint8(*p);
    case Type::I16:return from<qint16>(p,big);case Type::U16:return from<quint16>(p,big);
    case Type::I32:return from<qint32>(p,big);case Type::U32:return from<quint32>(p,big);
    case Type::F32:return std::bit_cast<float>(from<quint32>(p,big));case Type::F64:return std::bit_cast<double>(from<quint64>(p,big));
  }throw Error{unsuitable()};
}
// QByteArray::simplified() recognizes ASCII space and HT through CR, regardless
// of the locale. Preserve the exact row for hashing and copying to the spool.
constexpr bool rowSpace(char c){return c==' '||(c>='\t'&&c<='\r');}
bool splitRow(QByteArrayView row,QVector<QByteArrayView> &words){
  const char *p=row.data(),*end=p+row.size();
  qsizetype count=0;
  while(p!=end){
    while(p!=end&&rowSpace(*p))++p;
    if(p==end)break;
    if(count==words.size())throw Error{unsuitable()};
    const char *begin=p;
    while(p!=end&&!rowSpace(*p))++p;
    words[count++]=QByteArrayView(begin,p);
  }
  if(!count)return false;
  if(count!=words.size())throw Error{unsuitable()};
  return true;
}
double number(QByteArrayView s,Type t){
  const char *p=s.constData(),*end=p+s.size();if(p!=end&&*p=='+')++p;
  double d=0;
  if(t==Type::F32||t==Type::F64){
    auto a=std::from_chars(p,end,d,std::chars_format::general);
    if(a.ec!=std::errc()||a.ptr!=end||(t==Type::F32&&std::isfinite(d)&&std::abs(d)>std::numeric_limits<float>::max()))throw Error{unsuitable()};
    return t==Type::F32?double(float(d)):d;
  }
  qint64 k=0;auto a=std::from_chars(p,end,k);
  constexpr qint64 lo[]{-128,0,-32768,0,INT32_MIN,0},hi[]{127,255,32767,65535,INT32_MAX,UINT32_MAX};
  if(a.ec!=std::errc()||a.ptr!=end||k<lo[int(t)]||k>hi[int(t)])throw Error{unsuitable()};return double(k);
}
template<class Value> void route(const Layout &h,Partition &b,qint64 i,QByteArrayView raw,const Value &v){
  Measurements m;
  if(h.intensity>=0){m.intensity=v(h.intensity);m.intensityValid=std::isfinite(m.intensity)&&(h.ivalid<0||v(h.ivalid)==1);}
  m.colorValid=h.rgb&&(h.cvalid<0||v(h.cvalid)==1);
  b.append(i,{v(h.ix),v(h.iy),v(h.iz)},raw,m);
}
void copy(QFile &f,QFile &to,qint64 expected,const Progress &progress,int pc){
  // Row lengths vary in ASCII. EOF alone is not proof of a complete spool.
  require(f.open(QIODevice::ReadOnly)&&f.size()==expected,io());
  QByteArray buf(std::min<qint64>(Block,expected),Qt::Uninitialized);
  while(expected>0){
    poll(progress,pc);
    const auto n=f.read(buf.data(),std::min<qint64>(expected,buf.size()));
    require(n>0&&to.write(buf.constData(),n)==n,io());
    expected-=n;
  }
  require(f.atEnd()&&f.error()==QFileDevice::NoError,io());
}
}
void cropPly(const Request &r,const QDir &out,Partition &b,const Progress &progress){
  const QFileInfo si(r.source);const auto prefix=si.dir().filePath(si.completeBaseName());
  require(!QFileInfo::exists(prefix+".camera-scale.json")&&!QFileInfo::exists(prefix+".quality.json"),unsuitable());
  QByteArray prj;QFile projection(prefix+".prj");const bool hasPrj=projection.exists();
  if(hasPrj){require(projection.size()<=MaxHeader&&projection.open(QIODevice::ReadOnly),io());prj=projection.readAll();require(prj.size()==projection.size(),io());}
  QFile f(r.source);require(f.open(QIODevice::ReadOnly),io());const auto length=f.size();const auto stamp=si.lastModified();
  QCryptographicHash hash(QCryptographicHash::Sha256);auto h=layout(f,hash);b.begin(h.count);
  if(!h.ascii){
    const auto remainder=length-f.pos();require(remainder>=0&&remainder%h.width==0&&remainder/h.width==h.count,changed());
    const qint64 per=std::max<qint64>(1,Block/h.width);
    for(qint64 i=0;i<h.count;){poll(progress,int(62.*i/h.count));auto n=std::min(per,h.count-i);
      const auto raw=f.read(n*h.width);require(raw.size()==n*h.width,io());hash.addData(raw);
      for(qint64 j=0;j<n;++j,++i){
        const char *row=raw.constData()+j*h.width;route(h,b,i,QByteArrayView(row,h.width),[&](int k){return binary(h.fields[k],row,h.big);});
      }
    }
  }else{
    QVector<double> v(h.fields.size());
    QVector<QByteArrayView> words(h.fields.size());
    // Reuse the bounded read buffer. readLine reserves one byte for its terminator.
    QByteArray buffer(MaxRow+1,Qt::Uninitialized);
    for(qint64 i=0;i<h.count;){
      if(!(i&2047))poll(progress,int(62.*f.pos()/std::max<qint64>(1,length)));
      const auto n=f.readLine(buffer.data(),buffer.size());
      require(n>0&&n<MaxRow,unsuitable());
      // All consumers finish before the next read. Partition copies the original bytes.
      const QByteArrayView row(buffer.constData(),n);
      hash.addData(row);
      if(!splitRow(row,words))continue;
      for(qsizetype k=0;k<v.size();++k)v[k]=number(words[k],h.fields[k].type);
      route(h,b,i++,row,[&](int k){return v[k];});
    }
    while(!f.atEnd()){auto tail=f.read(Block);require(!tail.isEmpty()&&tail.trimmed().isEmpty(),unsuitable());hash.addData(tail);poll(progress,62);}
  }
  require(f.pos()==length&&f.error()==QFileDevice::NoError,io());b.finish();f.close();
  qint64 done=0;
  for(auto it=b.buckets().cbegin();it!=b.buckets().cend();++it){
    int pc=62+int(19.*done/b.writtenCount());poll(progress,pc);
    const auto stem=b.stem(it.key());QFile tile(out.filePath(stem+".ply"));require(tile.open(QIODevice::WriteOnly|QIODevice::NewOnly),io());
    for(qsizetype i=0;i<h.lines.size();++i){QByteArray line=h.lines[i];
      if(i==h.countLine)line="element vertex "+QByteArray::number(it->count)+(line.endsWith("\r\n")?"\r\n":"\n");
      if(i==h.e57Line){auto m=h.embeddedStation;m["pointCount"]=it->count;m["validIntensityCount"]=it->validIntensity;m["cropTile"]=stem+".ply";
        line="comment gsw_e57_station "+QJsonDocument(m).toJson(QJsonDocument::Compact).toBase64()+'\n';}
      require(tile.write(line)==line.size(),io());
    }
    QFile spool(b.spool(it.key()));copy(spool,tile,it->payloadBytes,progress,pc);
    require(tile.flush(),io());tile.close();done+=it->count;
    spool.close();require(spool.remove(),io());
    if(hasPrj){QFile side(out.filePath(stem+".prj"));require(side.open(QIODevice::WriteOnly|QIODevice::NewOnly)&&side.write(prj)==prj.size()&&side.flush(),io());}
  }
  // Re-read the authoritative input, not the cache, before publishing any output.
  require(f.open(QIODevice::ReadOnly),io());QCryptographicHash verify(QCryptographicHash::Sha256);
  while(!f.atEnd()){poll(progress,82+int(16.*f.pos()/std::max<qint64>(1,length)));const auto v=f.read(Block);require(!v.isEmpty(),io());verify.addData(v);}
  require(QFileInfo(r.source).lastModified()==stamp&&f.size()==length&&hash.result()==verify.result(),changed());
  b.sourceDigest=hash.result().toHex();
  require(r.editSourceSha256.isEmpty()||r.editSourceSha256.toLatin1()==b.sourceDigest,changed());
  if(hasPrj){projection.close();require(projection.open(QIODevice::ReadOnly)&&projection.size()==prj.size()&&projection.readAll()==prj,changed());}
  else require(!projection.exists(),changed());
}
}
