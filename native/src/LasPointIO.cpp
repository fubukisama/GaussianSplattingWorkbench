#include "LasPointIO.h"
#include "SourceCropPartition.h"
#include <laszip_api.h>
#include "../third_party/laszip/src/bytestreamin_array.hpp"
#include "../third_party/laszip/src/integercompressor.hpp"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QSaveFile>
#include <QStorageInfo>
#include <QtEndian>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <cstddef>
#include <type_traits>
#include <filesystem>
#include <fstream>
#include <limits>
#include <numeric>

namespace gsw::lidar {
namespace {
struct Failure {QString msg;};
struct Cancel {};
QString invalid(){return QCoreApplication::translate("Workbench","LAS/LAZ 文件头、点记录或坐标无效，未完成操作。");}
QString ioError(){return QCoreApplication::translate("Workbench","无法完整读写点云文件，请检查路径与可用空间。");}
QString changed(){return QCoreApplication::translate("Workbench","点云源数据与工程记录不一致，未写入目标文件。");}
QString unsupported(){return QCoreApplication::translate("Workbench","仅支持 LAS 1.2–1.4 的标准非波形点记录（0–3、6–8）；不丢弃未支持的扩展数据。");}
QString rangeError(){return QCoreApplication::translate("Workbench","测量值超出 LAS 字段范围或坐标无法量化，未写入文件。");}
void need(bool v,const QString &msg){if(!v)throw Failure{msg};}
void check(const Progress &p,int v){if(p&&p(std::clamp(v,0,100)))throw Cancel{};}
void codec(laszip_I32 rc){if(rc)throw Failure{invalid()};}
std::filesystem::path native(const QString &s){
#ifdef Q_OS_WIN
  return std::filesystem::path(s.toStdWString());
#else
  return std::filesystem::path(s.toStdString());
#endif
}
struct Handle {
  laszip_POINTER h=nullptr;bool reading=false,writing=false;
  Handle(){codec(laszip_create(&h));}Handle(const Handle&)=delete;
  ~Handle(){if(h){if(reading)laszip_close_reader(h);if(writing)laszip_close_writer(h);laszip_destroy(h);}}
  laszip_header_struct *header(){laszip_header_struct *p=nullptr;codec(laszip_get_header_pointer(h,&p));return p;}
  laszip_point_struct *point(){laszip_point_struct *p=nullptr;codec(laszip_get_point_pointer(h,&p));return p;}
  void finish(){if(reading){codec(laszip_close_reader(h));reading=false;}if(writing){codec(laszip_close_writer(h));writing=false;}}
};
template<class U> U at(const QByteArray &b,int off){return qFromLittleEndian<U>(b.constData()+off);}
template<class U> void append(QByteArray &b,U value){auto le=qToLittleEndian(value);b.append(reinterpret_cast<const char*>(&le),sizeof(le));}
void putDouble(QByteArray &b,double d){append(b,std::bit_cast<quint64>(d));}
QByteArray take(QFile &f,qint64 n){auto b=f.read(n);need(b.size()==n,invalid());return b;}
bool rgb(int fmt){return fmt==2||fmt==3||fmt==7||fmt==8;}
bool gps(int fmt){return fmt==1||fmt==3||fmt>=6;}
struct Shape {int version=0,format=0,compressor=0;bool zipped=false,geoKeys=false,wkt=false;qint64 n=0,evlrOffset=0,evlrBytes=0;quint32 evlrs=0,chunkSize=0;QString crs;};
QString epsg(const QByteArray &b){
  if(b.size()<8||b.size()%2)return {};
  const int n=at<quint16>(b,6);if(8+8*n>b.size())return {};
  int geographic=0;
  bool projected=false;
  for(int i=0;i<n;++i){int o=8+8*i,id=at<quint16>(b,o),code=at<quint16>(b,o+6);
    if(at<quint16>(b,o+2)!=0||at<quint16>(b,o+4)!=1)continue;
    // A projected grid may name its base geographic CRS even when its own
    // code is user-defined (32767). That base does not label the point axes.
    if((id==1024&&code==1)||id==3072)projected=true;
    if(code<=0||code>=32767)continue;
    if(id==3072)return QStringLiteral("EPSG:%1").arg(code);
    if(id==2048)geographic=code;
  }
  return !projected&&geographic?QStringLiteral("EPSG:%1").arg(geographic):QString();
}
void metadataRecord(QFile &f,const QByteArray &record,qint64 len,Shape &s,bool extended){
  const auto owner=record.mid(2,16).split('\0').value(0).trimmed();int id=at<quint16>(record,18);
  const bool projection=owner=="LASF_Projection"&&(id==2111||id==2112||id==34735||id==34736||id==34737);
  const bool compression=!extended&&owner=="laszip encoded"&&id==22204;
  need((projection||compression||(!extended&&owner=="LASF_Spec"&&id==0)),
       QCoreApplication::translate("Workbench","未支持的 LAS 扩展记录 %1/%2；不会静默丢弃，请保留原文件。")
           .arg(QString::fromLatin1(owner.toPercentEncoding()),QString::number(id)));
  need(len>=0&&len<=f.size()-f.pos()&&len<=64*1024*1024,invalid());
  if(compression){
    const auto vlr=take(f,len);need(len>=34,invalid());s.compressor=at<quint16>(vlr,0);s.chunkSize=at<quint32>(vlr,12);
    const int items=at<quint16>(vlr,32);
    need(s.compressor>=1&&s.compressor<=3&&at<quint16>(vlr,2)==0&&items>0&&items<=256&&34+items*6==len,invalid());
  }else if(projection&&id==2112){
    // Only the display description is bounded. The actual VLR/EVLR bytes
    // stay in the private survey snapshot and are copied verbatim on export.
    const auto to=f.pos()+len;auto prefix=take(f,std::min<qint64>(len,16384));const auto zero=prefix.indexOf('\0');
    if(zero>=0)prefix.truncate(zero);const auto label=QString::fromUtf8(prefix).simplified().left(4096);
    need(!label.isEmpty()&&f.seek(to),invalid());s.wkt=true;s.crs=label;
  }else if(projection&&id==34735){
    auto data=take(f,len);need(data.size()>=8&&data.size()%2==0&&at<quint16>(data,0)==1&&
        8+8*at<quint16>(data,6)<=data.size(),invalid());s.geoKeys=true;
    if(!s.wkt){const auto authority=epsg(data);s.crs=authority.isEmpty()?QStringLiteral("GeoTIFF"):authority;}
  } else need(f.seek(f.pos()+len),invalid());
}
// LASzip can recover an interrupted fixed-size index or read through it
// into an adjacent EVLR / footer. Decode only the bounded index before
// opening the point reader. The pinned arithmetic decoder uses getByte().
struct TableInput final : ByteStreamInArrayLE {
  QFile &file;
  qint64 limit;
  TableInput(QFile &f,qint64 end):file(f),limit(end){}
  U32 getByte() override {
    char c;
    if(file.pos()>=limit||!file.getChar(&c))throw Failure{invalid()};
    return quint8(c);
  }
};
void checkTable(QFile &f,qint64 end,qint64 payload,quint32 chunks,const Shape &s,const Progress &progress,int pc){
  const bool adaptive=!s.chunkSize||s.chunkSize==UINT32_MAX;
  if(!adaptive)need((s.n-1)/s.chunkSize+1==chunks,invalid());
  TableInput input(f,end);
  try {
    ArithmeticDecoder decoder;
    need(decoder.init(&input),invalid());
    IntegerCompressor delta(&decoder,32,2);
    delta.initDecompressor();
    qint64 points=s.n;
    I32 rows=0,bytes=0;
    for(quint32 i=0;i<chunks;++i){
      if(i&&!(i&4095))check(progress,pc);
      if(adaptive){
        rows=delta.decompress(rows,0);
        if(rows<=0||rows>points)throw Failure{invalid()};
        points-=rows;
      }
      bytes=delta.decompress(bytes,1);
      if(bytes<=0||bytes>payload)throw Failure{invalid()};
      payload-=bytes;
    }
    decoder.done();
    need(payload==0&&(!adaptive||points==0),invalid());
  }catch(int){throw Failure{invalid()};} // LASzip arithmetic stream error
}
Shape inspect(const QString &path,const Progress &progress,int pc){
  QFile f(path);need(f.open(QIODevice::ReadOnly),ioError());auto b=take(f,227);Shape s;
  need(b.startsWith("LASF")&&quint8(b[24])==1,invalid());s.version=quint8(b[25]);
  need(s.version>=2&&s.version<=4,unsupported());int hs=at<quint16>(b,94),minimum=s.version==2?227:s.version==3?235:375;
  need(hs>=minimum&&hs<=f.size(),invalid());b+=take(f,hs-227);
  int raw=quint8(b[104]);s.zipped=(raw&128)!=0;s.format=raw&63;const int fmt=s.format;
  static constexpr int sizes[]={20,28,26,34,57,63,30,36,38,59,67};
  need(!(raw&64)&&((fmt>=0&&fmt<=3)||(s.version==4&&fmt>=6&&fmt<=8))&&at<quint16>(b,105)==sizes[fmt],unsupported());
  const auto data=at<quint32>(b,96),nv=at<quint32>(b,100),legacy=at<quint32>(b,107);
  need(data>=quint32(hs)&&data<=f.size()&&quint64(data)-hs<=64ULL*1024*1024&&nv<=4096,invalid());
  if(s.version>=3)need(at<quint64>(b,227)==0,unsupported());
  quint64 n=legacy;
  if(s.version==4){auto ext=at<quint64>(b,247);
    need((!legacy||!ext||legacy==ext)&&(fmt<6||!legacy),invalid());if(ext)n=ext;
    const auto eo=at<quint64>(b,235);s.evlrs=at<quint32>(b,243);
    need(s.evlrs<=4096&&((!s.evlrs&&!eo)||(s.evlrs&&eo>=data&&eo<=quint64(f.size()))),invalid());s.evlrOffset=qint64(eo);}
  need(n>0,invalid());
  need(n<=quint64(std::numeric_limits<int>::max()),QCoreApplication::translate("Workbench","单个 LAS/LAZ 图层超过 2,147,483,647 个点，未截断或导入。"));
  s.n=qint64(n);
  for(int k=0;k<3;++k){double scale=std::bit_cast<double>(at<quint64>(b,131+k*8)),offset=std::bit_cast<double>(at<quint64>(b,155+k*8));
    need(std::isfinite(scale)&&scale>0&&std::isfinite(offset),invalid());}
  int compressionRecords=0;
  for(quint32 i=0;i<nv;++i){need(f.pos()+54<=data,invalid());auto t=take(f,54);auto l=at<quint16>(t,20);need(f.pos()+l<=data,invalid());
    if(t.mid(2,16).split('\0').value(0).trimmed()=="laszip encoded"&&at<quint16>(t,18)==22204)++compressionRecords;
    metadataRecord(f,t,l,s,false);}
  need(compressionRecords==(s.zipped?1:0),invalid());
  const qint64 end=s.evlrs?s.evlrOffset:f.size();need(qint64(data)<end,invalid());
  if(!s.zipped)need(qint64(data)+s.n*sizes[fmt]==end,invalid());
  else if(s.compressor==1)need(end-qint64(data)>=sizes[fmt],invalid());
  else {
    // A chunked stream starts with a signed 64-bit chunk-table pointer. A
    // valid first chunk contains at least its uncompressed seed point. Reject
    // interrupted streams before asking the codec to initialize its decoder.
    need(end-qint64(data)>=8+sizes[fmt]+8&&f.seek(data),invalid());
    qint64 table=at<qint64>(take(f,8),0),tableEnd=end;
    if(table==-1){need(!s.evlrs&&f.seek(end-8),invalid());table=at<qint64>(take(f,8),0);tableEnd-=8;}
    need(table>=qint64(data)+8+sizes[fmt]&&table<=tableEnd-8&&f.seek(table),invalid());
    const auto index=take(f,8);const auto chunks=at<quint32>(index,4);
    need(at<quint32>(index,0)==0&&chunks>0&&chunks<=quint64(s.n)&&chunks<=8'000'000,invalid());
    checkTable(f,tableEnd,table-qint64(data)-8,chunks,s,progress,pc);
  }
  if(s.evlrs){need(f.seek(s.evlrOffset),invalid());for(quint32 i=0;i<s.evlrs;++i){auto t=take(f,60);auto n64=at<quint64>(t,20);need(n64<=64ULL*1024*1024,invalid());metadataRecord(f,t,qint64(n64),s,true);}
    need(f.pos()==f.size(),invalid());s.evlrBytes=f.pos()-s.evlrOffset;}
  return s;
}
struct Reader {
  std::ifstream stream; Handle zip;laszip_header_struct *h;laszip_point_struct *p;
  Reader(const QString &file,const Shape &s):stream(native(file),std::ios::binary){
    need(stream.is_open(),ioError());laszip_BOOL compressed=0;codec(laszip_open_reader_stream(zip.h,stream,&compressed));zip.reading=true;
    h=zip.header();p=zip.point();need(bool(compressed)==s.zipped&&h->point_data_format==s.format,invalid());
  }
  void next(){codec(laszip_read_point(zip.h));}
};
QByteArray transfer(QFile &src,QIODevice *dst,const Progress &progress,int from,int to){
  QCryptographicHash hash(QCryptographicHash::Sha256);QByteArray b(1024*1024,Qt::Uninitialized);const auto size=src.size();
  while(true){check(progress,from+int((to-from)*double(src.pos())/std::max<qint64>(size,1)));auto n=src.read(b.data(),b.size());
    need(n>=0,ioError());if(!n)break;hash.addData(QByteArrayView(b.constData(),n));if(dst)need(dst->write(b.constData(),n)==n,ioError());}
  need(src.pos()==size,changed());return hash.result().toHex();
}
QByteArray fileHash(const QString &p,const Progress &progress,int from,int to){QFile f(p);need(f.open(QIODevice::ReadOnly),ioError());return transfer(f,nullptr,progress,from,to);}
enum class Output { Destination, WorkerStage };
template<class Fn> void atomicWrite(const QString &dest,const Progress &progress,Fn encode,Output output=Output::Destination){
  QFileInfo info(dest);need(!dest.isEmpty()&&info.dir().exists()&&!info.isSymLink()&&!info.isJunction()&&!info.isDir(),ioError());
  QTemporaryDir dir(info.dir().filePath(".gsw-las-export-XXXXXX"));need(dir.isValid(),ioError());
  const QString p=QDir(dir.path()).filePath("encoded");encode(p);
  if(output==Output::WorkerStage){
    // Same-volume private handoff. The parent checks completion and owns the
    // only commit to the user path. Never rename over an existing file.
    check(progress,100);
    need(QFile::rename(p,dest),ioError());
    return;
  }
  QFile in(p);need(in.open(QIODevice::ReadOnly),ioError());QSaveFile out(dest);out.setDirectWriteFallback(false);
  need(out.open(QIODevice::WriteOnly),ioError());transfer(in,&out,progress,85,99);check(progress,100);need(out.commit(),ioError());
}
template<class F> Result outcome(F f){Result r;try{f();r.ok=true;}catch(const Failure &e){r.error=e.msg;}
  catch(const Cancel &){r.cancelled=true;}catch(const std::exception &){r.error=ioError();}return r;}
std::array<double,3> position(const Reader &r){return {r.p->X*r.h->x_scale_factor+r.h->x_offset,r.p->Y*r.h->y_scale_factor+r.h->y_offset,r.p->Z*r.h->z_scale_factor+r.h->z_offset};}
void patchEvlr(const QString &path,const QString &original,const Shape &s,const Progress &progress){
  if(!s.evlrs)return;QFile src(original),dst(path);need(src.open(QIODevice::ReadOnly)&&src.seek(s.evlrOffset)&&dst.open(QIODevice::ReadWrite),ioError());
  auto offset=dst.size();need(dst.seek(offset),ioError());qint64 left=s.evlrBytes;
  while(left){check(progress,84);auto b=take(src,std::min<qint64>(left,1024*1024));need(dst.write(b)==b.size(),ioError());left-=b.size();}
  QByteArray fields;append(fields,quint64(offset));append(fields,quint32(s.evlrs));need(dst.seek(235)&&dst.write(fields)==fields.size()&&dst.flush(),ioError());
}
void writerOpen(Handle &w,std::ofstream &out,bool compressed,int fmt){
  need(out.is_open(),ioError());if(fmt>=6)codec(laszip_request_native_extension(w.h,1));
  codec(laszip_preserve_generating_software(w.h,1));codec(laszip_open_writer_stream(w.h,out,compressed,0));w.writing=true;
}
void finishFile(Handle &w,std::ofstream &out){w.finish();out.flush();need(bool(out),ioError());out.close();need(!out.fail(),ioError());}
void emitPoint(Handle &w){codec(laszip_write_point(w.h));codec(laszip_update_inventory(w.h));}
}
QString companion(const QString &ply){return QFileInfo(ply).dir().filePath(QStringLiteral("source.lasblob"));}
ImportResult importCloud(const QString &source,const QString &root,const Progress &progress){
  ImportResult result;
  auto r=outcome([&]{
    check(progress,0);const auto initial=inspect(source,progress,0);
    const qint64 free=QStorageInfo(root).bytesAvailable();
    const int rowBytes=32+(rgb(initial.format)?9:0)+(gps(initial.format)?8:0)+(initial.format==8?2:0);
    const qint64 workBytes=initial.n*rowBytes;
    need(free<0||(free>=QFileInfo(source).size()&&free-QFileInfo(source).size()>=workBytes+4096),ioError());
    auto stage=std::make_shared<QTemporaryDir>(QDir(root).filePath("las-points-XXXXXX"));need(stage->isValid(),ioError());
    const QString path=QDir(stage->path()).filePath("points.ply"),original=companion(path);QFile src(source),snapshot(original);
    need(src.open(QIODevice::ReadOnly)&&snapshot.open(QIODevice::NewOnly|QIODevice::WriteOnly),ioError());const QFileInfo before(src);const auto modified=before.lastModified();const auto sourceSize=before.size();
    const auto digest=transfer(src,&snapshot,progress,0,15);need(snapshot.flush(),ioError());snapshot.close();
    need(QFileInfo(source).size()==sourceSize&&QFileInfo(source).lastModified()==modified,changed());src.close();
    const auto s=inspect(original,progress,15);quint16 lo=65535,hi=0;
    {Reader rd(original,s);for(qint64 i=0;i<s.n;++i){if(!(i&4095))check(progress,15+int(25*i/s.n));rd.next();
      lo=std::min(lo,rd.p->intensity);hi=std::max(hi,rd.p->intensity);
      // At both representable limits the range is final. The next pass still
      // decodes, validates and writes every point, including the remaining tail.
      if(lo==0&&hi==std::numeric_limits<quint16>::max())break;
    }rd.zip.finish();}
    Reader rd(original,s);const auto h=rd.h;const auto p=rd.p;
    QJsonArray scale{h->x_scale_factor,h->y_scale_factor,h->z_scale_factor},offset{h->x_offset,h->y_offset,h->z_offset};
    QSaveFile out(path);need(out.open(QIODevice::WriteOnly),ioError());QByteArray head="ply\nformat binary_little_endian 1.0\n";
    if(!s.crs.isEmpty())head+="comment crs: "+s.crs.toUtf8()+"\n";
    head+="element vertex "+QByteArray::number(s.n)+"\nproperty double x\nproperty double y\nproperty double z\n";
    head+="property ushort intensity\nproperty uchar gsw_point_intensity_code\nproperty uchar classification\nproperty uchar return_number\nproperty uchar number_of_returns\nproperty ushort point_source_id\n";
    if(rgb(s.format))head+="property uchar red\nproperty uchar green\nproperty uchar blue\nproperty ushort las_red\nproperty ushort las_green\nproperty ushort las_blue\n";
    if(gps(s.format))head+="property double gps_time\n";if(s.format==8)head+="property ushort nir\n";
    head+="end_header\n";need(out.write(head)==head.size(),ioError());QCryptographicHash plyHash(QCryptographicHash::Sha256);plyHash.addData(head);
    constexpr int blockBytes=512*1024;
    QByteArray block;block.reserve(blockBytes+rowBytes);
    auto flush=[&]{need(out.write(block)==block.size(),ioError());plyHash.addData(block);block.resize(0);};
    for(qint64 i=0;i<s.n;++i){if(!(i&4095))check(progress,40+int(58*i/s.n));rd.next();
      for(double v:position(rd)){if(!std::isfinite(v))throw Failure{invalid()};putDouble(block,v);}
      append(block,quint16(p->intensity));block+=char(hi==lo?128:1+qRound((p->intensity-lo)*254./(hi-lo)));
      block+=char(s.format>=6?p->extended_classification:p->classification);block+=char(s.format>=6?p->extended_return_number:p->return_number);
      block+=char(s.format>=6?p->extended_number_of_returns:p->number_of_returns);append(block,quint16(p->point_source_ID));
      if(rgb(s.format)){for(int k=0;k<3;++k)block+=char(qRound(p->rgb[k]/257.));for(int k=0;k<3;++k)append(block,quint16(p->rgb[k]));}
      if(gps(s.format))putDouble(block,p->gps_time);if(s.format==8)append(block,quint16(p->rgb[3]));
      if(block.size()>=blockBytes)flush();}
    flush();rd.zip.finish();check(progress,100);need(out.commit(),ioError());
    result.metadata={{"schema","gsw.las_points/1"},{"name",QFileInfo(source).fileName()},{"pointCount",s.n},{"minorVersion",s.version},{"pointFormat",s.format},
      {"compressed",s.zipped},{"hasRgb",rgb(s.format)},{"hasIntensity",true},{"validIntensityCount",s.n},{"intensityRange",QJsonArray{lo,hi}},
      {"scale",scale},{"offset",offset},{"crs",s.crs},{"crsEncoding",s.wkt?"WKT":s.geoKeys?"GeoTIFF":""},{"sourceSha256",QString::fromLatin1(digest)},{"workingSha256",QString::fromLatin1(plyHash.result().toHex())}};
    result.path=path;result.stage=stage;
  });static_cast<Result&>(result)=r;return result;
}

static Result writeSnapshot(const QString &work,const QJsonObject &m,const QString &dest,bool compressed,
                            const QBitArray &deleted,const Progress &progress,Output output){
  return outcome([&]{check(progress,0);const QString original=companion(work);const QFileInfo a(original),b(dest),wp(work);
    need(m["schema"]=="gsw.las_points/1"&&!a.isSymLink()&&!a.isJunction()&&a.isFile()&&a.canonicalFilePath()!=b.canonicalFilePath()&&wp.canonicalFilePath()!=b.canonicalFilePath(),changed());
    need(fileHash(original,progress,0,9)==m["sourceSha256"].toString().toLatin1()&&fileHash(work,progress,9,15)==m["workingSha256"].toString().toLatin1(),changed());
    Shape s=inspect(original,progress,15);need(s.n==m["pointCount"].toInteger()&&(deleted.isEmpty()||deleted.size()==s.n),changed());
    const qint64 count=s.n-deleted.count(true);need(count>0,invalid());
    atomicWrite(dest,progress,[&](const QString &tmp){Reader rd(original,s);std::ofstream out(native(tmp),std::ios::binary);Handle wr;codec(laszip_set_header(wr.h,rd.h));
      auto *h=wr.header();h->start_of_waveform_data_packet_record=0;h->number_of_extended_variable_length_records=0;h->start_of_first_extended_variable_length_record=0;
      writerOpen(wr,out,compressed,s.format);
      for(qint64 i=0;i<s.n;++i){if(!(i&4095))check(progress,15+int(68*i/s.n));rd.next();if(!deleted.isEmpty()&&deleted.testBit(i))continue;
        codec(laszip_set_point(wr.h,rd.p));emitPoint(wr);}
      rd.zip.finish();finishFile(wr,out);patchEvlr(tmp,original,s,progress);
      need(fileHash(original,progress,82,84)==m["sourceSha256"].toString().toLatin1(),changed());
    },output);});
}
Result exportSnapshot(const QString &work,const QJsonObject &m,const QString &dest,bool compressed,const QBitArray &deleted,const Progress &progress){
  return writeSnapshot(work,m,dest,compressed,deleted,progress,Output::Destination);
}
Result stageSnapshot(const QString &work,const QJsonObject &m,const QString &transactionDirectory,
                     bool compressed,const QBitArray &deleted,const Progress &progress){
  return writeSnapshot(work,m,QDir(transactionDirectory).filePath("encoded"),compressed,deleted,progress,Output::WorkerStage);
}
Result exportNew(const QString &source,const QString &dest,bool compressed,int fmt,const QString &crs,const Stream &stream,const Progress &progress){
  return outcome([&]{need(fmt>=6&&fmt<=8,invalid());check(progress,0);
    const QFileInfo src(source),dst(dest);need(src.isFile()&&src.canonicalFilePath()!=dst.canonicalFilePath(),ioError());
    const auto digest=fileHash(source,progress,0,7);
    std::array<double,3> low,high,scale,offset;low.fill(std::numeric_limits<double>::infinity());high.fill(-low[0]);qint64 count=0;
    QString err;bool ok=stream([&](const Point &p){if(!(count&4095))check(progress,12);for(int k=0;k<3;++k){
      need(std::isfinite(p.xyz[k]),rangeError());low[k]=std::min(low[k],p.xyz[k]);high[k]=std::max(high[k],p.xyz[k]);}++count;},err);
    need(ok,err.isEmpty()?invalid():err);need(count>0&&count<=std::numeric_limits<int>::max(),invalid());
    for(int k=0;k<3;++k){offset[k]=std::midpoint(low[k],high[k]);scale[k]=std::max(1.e-9,std::max(high[k]-offset[k],offset[k]-low[k])/2147483000.);
      need(std::isfinite(scale[k])&&std::isfinite(offset[k]),rangeError());}
    atomicWrite(dest,progress,[&](const QString &tmp){std::ofstream out(native(tmp),std::ios::binary);Handle w;auto h=w.header();
      h->version_major=1;h->version_minor=4;h->header_size=375;h->offset_to_point_data=375;h->global_encoding=16;
      h->point_data_format=quint8(fmt);h->point_data_record_length=fmt==6?30:fmt==7?36:38;
      h->number_of_point_records=0;h->extended_number_of_point_records=count;
      h->x_scale_factor=scale[0];h->y_scale_factor=scale[1];h->z_scale_factor=scale[2];h->x_offset=offset[0];h->y_offset=offset[1];h->z_offset=offset[2];
      h->min_x=low[0];h->max_x=high[0];h->min_y=low[1];h->max_y=high[1];h->min_z=low[2];h->max_z=high[2];
      if(!crs.isEmpty()){
        auto wkt=crs.trimmed().toUtf8();need(!wkt.contains('\0')&&wkt.size()<65535&&wkt.contains('[')&&wkt.endsWith(']'),QCoreApplication::translate("Workbench","此点云的坐标系标识不能无损写为 LAS WKT；请保留原工程或 PLY。"));
        wkt.append('\0');codec(laszip_add_vlr(w.h,"LASF_Projection",2112,laszip_U16(wkt.size()),"OGC Coordinate System WKT",reinterpret_cast<const laszip_U8*>(wkt.constData())));
      }
      writerOpen(w,out,compressed,fmt);auto *p=w.point();qint64 written=0;
      ok=stream([&](const Point &v){if(!(written&4095))check(progress,25+int(50*written/count));
        std::array<qint32,3> q{};for(int k=0;k<3;++k){double x=std::round((v.xyz[k]-offset[k])/scale[k]);need(std::isfinite(x)&&x>=INT32_MIN&&x<=INT32_MAX,rangeError());q[k]=qint32(x);}
        p->X=q[0];p->Y=q[1];p->Z=q[2];p->intensity=v.intensity;p->extended_point_type=1;p->extended_classification=v.classification;p->classification=v.classification<32?v.classification:0;
        p->extended_return_number=v.returnNumber;p->extended_number_of_returns=v.returnCount;p->return_number=std::min<int>(7,v.returnNumber);p->number_of_returns=std::min<int>(7,v.returnCount);
        p->point_source_ID=v.source;p->user_data=v.user;p->extended_classification_flags=v.flags;
        p->synthetic_flag=v.flags&1;p->keypoint_flag=(v.flags>>1)&1;p->withheld_flag=(v.flags>>2)&1;
        p->scan_direction_flag=v.scanDirection;p->edge_of_flight_line=v.edge;p->extended_scanner_channel=v.channel;p->extended_scan_angle=v.angle;
        p->gps_time=v.gps;std::copy(v.rgbNir.begin(),v.rgbNir.end(),p->rgb);emitPoint(w);++written;},err);
      need(ok,err.isEmpty()?invalid():err);need(written==count&&fileHash(source,progress,76,84)==digest,changed());finishFile(w,out);
    });});
}
} // namespace gsw::lidar

namespace gsw::crop {
// The input and every output record stay in LASzip's original integer frame.
// Spools use only the fixed standard fields of this pinned ABI, never a
// pointer, external extra bytes, waveform, or a floating/display point.
void cropLas(const Request &r,const QDir &out,Partition &part,const Progress &progress,QString &ext){
  using namespace lidar;
  const bool snapshot=!r.survey.isEmpty();
  const QString original=snapshot?companion(r.source):r.source;
  const auto result=outcome([&]{
    const auto before=fileHash(original,progress,0,5);
    const Shape s=inspect(original,progress,5);
    if(snapshot){
      const QFileInfo raw(original);need(raw.isFile()&&!raw.isSymLink()&&!raw.isJunction()&&r.survey["schema"]=="gsw.las_points/1"&&
          r.survey["pointCount"].toInteger()==s.n&&before==r.survey["sourceSha256"].toString().toLatin1()&&
          (r.editSourceSha256.isEmpty()||r.editSourceSha256==r.survey["workingSha256"].toString())&&
          fileHash(r.source,progress,5,10)==r.survey["workingSha256"].toString().toLatin1(),crop::changed());
    }
    ext=s.zipped?QStringLiteral("laz"):QStringLiteral("las");
    part.begin(s.n);Reader rd(original,s);
    static_assert(std::is_standard_layout_v<laszip_point_struct> && std::is_trivially_copyable_v<laszip_point_struct>);
    constexpr int saved=offsetof(laszip_point_struct,wave_packet);
    for(qint64 i=0;i<s.n;++i){
      if(!(i&4095))check(progress,10+int(46.*i/s.n));rd.next();
      if(rd.p->num_extra_bytes!=0)throw Error{unsuitable()};
      part.append(i,position(rd),QByteArrayView(reinterpret_cast<const char*>(rd.p),saved),
                  {double(rd.p->intensity),true,rgb(s.format)});
    }
    part.finish();qint64 total=0;
    // Reader stays open: copying the LAS header also needs its VLR storage.
    for(auto it=part.buckets().cbegin();it!=part.buckets().cend();++it){
      const auto path=out.filePath(part.stem(it.key())+'.'+ext);QFile spool(part.spool(it.key()));
      need(spool.open(QIODevice::ReadOnly)&&spool.size()==it->count*saved,io());
      std::ofstream file(native(path),std::ios::binary);Handle wr;codec(laszip_set_header(wr.h,rd.h));
      auto *h=wr.header();h->start_of_waveform_data_packet_record=0;h->start_of_first_extended_variable_length_record=0;h->number_of_extended_variable_length_records=0;
      writerOpen(wr,file,s.zipped,s.format);laszip_point_struct record{};
      for(qint64 row=0;row<it->count;){
        check(progress,56+int(30.*total/part.writtenCount()));
        const auto n=std::min<qint64>(8192,it->count-row);const auto bytes=take(spool,n*saved);
        for(qint64 j=0;j<n;++j){std::memcpy(&record,bytes.constData()+j*saved,saved);codec(laszip_set_point(wr.h,&record));emitPoint(wr);}
        row+=n;total+=n;
      }
      finishFile(wr,file);patchEvlr(path,original,s,[&](int){return progress&&progress(56+int(30.*total/part.writtenCount()));});
      // Verify header count/bounds inventory and a complete compression table before admission.
      need(inspect(path,progress,56+int(30.*total/part.writtenCount())).n==it->count,io());
      spool.close();need(spool.remove(),io());
    }
    rd.zip.finish();need(fileHash(original,progress,86,96)==before,crop::changed());part.sourceDigest=before;
    if(snapshot)need(fileHash(r.source,progress,96,99)==r.survey["workingSha256"].toString().toLatin1(),crop::changed());
  });
  if(result.cancelled)throw crop::Cancel{};if(!result.ok)throw Error{result.error};
}
} // namespace gsw::crop
