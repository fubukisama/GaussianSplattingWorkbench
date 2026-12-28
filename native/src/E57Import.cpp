#include "E57Import.h"
#include "../third_party/cloudcompare-e57/ScanFields.h"
#include <E57SimpleReader.h>
#include <QCoreApplication>
#include "ProjectPayloadSha256.h"
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QtEndian>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <limits>
#include <vector>

namespace gsw {
namespace {
using cc_e57::Pose;
using cc_e57::Vec;
constexpr size_t block=32768;
struct Error { QString message; };
struct Cancelled {};
struct Scan {
  e57::Data3D header;
  Pose pose;
  bool spherical=false, rgb=false, intensity=false;
  qint64 count=0, kept=0, validIntensity=0;
};
struct Row { Vec world, rgb; double intensity=0.; bool rgbValid=false, intensityValid=false; };
bool finite(const Vec &v) {return std::all_of(v.begin(),v.end(),[](double x){return std::isfinite(x);});}
template<size_t N> QJsonArray json(const std::array<double,N> &v) {
  QJsonArray a; for(double x:v)a.append(x); return a;
}
void appendDouble(QByteArray &b,double v) {
  const quint64 le=qToLittleEndian(std::bit_cast<quint64>(v));
  b.append(reinterpret_cast<const char*>(&le),sizeof(le));
}
int displayByte(double v,double lo,double hi) {
  if(!(hi>lo)) return 128;
  if(v<=lo)return 0;
  if(v>=hi)return 255;
  const double span=hi-lo;
  // Preserve narrow ranges at a large offset; halve only in the overflow case.
  const double t=std::isfinite(span)?(v-lo)/span:(v*.5-lo*.5)/(hi*.5-lo*.5);
  return qRound(std::clamp(t,0.,1.)*255.);
}
void writeAll(QIODevice &out,ProjectPayloadSha256 &hash,const QByteArray &b) {
  if(out.write(b)!=b.size()||!hash.addData(b))throw Error{QCoreApplication::translate("Workbench","无法写入 E57 扫描站工作文件；请检查可用空间。")};
}
// Read only the requested buffers. libE57Format applies the stored integer
// scale/offset, not the station pose. No scan-size allocations or GUI globals.
template<class Progress,class Consume>
void visit(e57::Reader &file,int index,const Scan &s,bool colors,Progress progress,Consume consume) {
  e57::StructureNode node(file.GetRawData3D().get(index));
  e57::CompressedVectorNode points(node.get("points"));
  e57::StructureNode proto(points.prototype());
  const auto imf=file.GetRawIMF();
  std::array<std::vector<double>,3> xyz, rgb;
  std::vector<double> intensity;
  std::vector<int8_t> invalid,invalidRgb,invalidI;
  std::vector<e57::SourceDestBuffer> buffers;
  const auto put=[&](const char *field,auto &v) {
    if(!proto.isDefined(field)) return;
    v.resize(block);
    buffers.emplace_back(imf,field,v.data(),block,true,proto.get(field).type()==e57::TypeScaledInteger);
  };
  const std::array<const char*,3> coord=s.spherical?
      std::array{"sphericalRange","sphericalAzimuth","sphericalElevation"}:std::array{"cartesianX","cartesianY","cartesianZ"};
  const std::array<const char*,3> channel{"colorRed","colorGreen","colorBlue"};
  for(int a=0;a<3;++a) {put(coord[a],xyz[a]); if(colors&&s.rgb)put(channel[a],rgb[a]);}
  put(s.spherical?"sphericalInvalidState":"cartesianInvalidState",invalid);
  if(s.intensity){put("intensity",intensity);put("isIntensityInvalid",invalidI);}
  if(colors&&s.rgb)put("isColorInvalid",invalidRgb);
  auto stream=points.reader(buffers);
  qint64 n=0;
  for(unsigned got;(got=stream.read())!=0;) {
    if(got>block||n>s.count-qint64(got))throw Error{QCoreApplication::translate("Workbench","E57 扫描站点数不匹配。")};
    for(unsigned i=0;i<got;++i) {
      if(!invalid.empty()&&invalid[i]!=0)continue;
      Row r{};
      r.world=s.pose.world(cc_e57::cartesian(s.spherical,xyz[0][i],xyz[1][i],xyz[2][i]));
      if(!finite(r.world))continue;
      if(s.intensity) {
        r.intensity=intensity[i];
        r.intensityValid=cc_e57::validIntensity(true,invalidI.empty()?0:invalidI[i],r.intensity);
      }
      if(colors&&s.rgb) {
        r.rgb={rgb[0][i],rgb[1][i],rgb[2][i]};
        r.rgbValid=(invalidRgb.empty()||invalidRgb[i]==0)&&finite(r.rgb);
      }
      consume(r);
    }
    n+=got;progress(n);
  }
  stream.close();
  if(n!=s.count)throw Error{QCoreApplication::translate("Workbench","E57 扫描站点数不匹配。")};
}
}

E57ImportResult readE57Stations(const QString &path,const QString &workspaceRoot,
                               const std::function<bool(int)> &continueAt) {
  E57ImportResult result;
  try {
    const auto tick=[&](int p){if(continueAt&&!continueAt(p))throw Cancelled{};};
    tick(0);
    const QFileInfo input(path);
    if(!input.isFile()||!input.isReadable()||!QFileInfo(workspaceRoot).isDir())
      throw Error{QCoreApplication::translate("Workbench","无法读取 E57 或打开工程工作目录。")};
    const auto beforeSize=input.size(); const auto beforeTime=input.lastModified();
    auto stage=std::make_shared<QTemporaryDir>(QDir(workspaceRoot).filePath(QStringLiteral("e57-stations-XXXXXX")));
    if(!stage->isValid())throw Error{QCoreApplication::translate("Workbench","无法创建 E57 导入暂存目录。")};
    e57::Reader file(input.absoluteFilePath().toUtf8().toStdString(),e57::ReaderOptions{});
    const qint64 scanCount=file.GetData3DCount();
    if(scanCount<=0||scanCount>4096)throw Error{QCoreApplication::translate("Workbench","E57 文件必须包含 1–4096 个扫描站。")};
    e57::E57Root root;
    if(!file.GetE57Root(root))throw Error{QCoreApplication::translate("Workbench","无法读取 E57 文件头。")};
    std::vector<Scan> scans(static_cast<size_t>(scanCount));
    qint64 records=0;
    for(int i=0;i<scanCount;++i) {
      tick(0);
      auto &s=scans[i];
      const e57::StructureNode node(file.GetRawData3D().get(i));
      if(!file.ReadData3D(i,s.header)||!cc_e57::readPose(node,s.pose))
        throw Error{QCoreApplication::translate("Workbench","第 %1 个 E57 扫描站的位姿无效。").arg(i+1)};
      const auto &f=s.header.pointFields;
      const bool cart=f.cartesianXField&&f.cartesianYField&&f.cartesianZField;
      s.spherical=!cart&&f.sphericalRangeField&&f.sphericalAzimuthField&&f.sphericalElevationField;
      if(!cart&&!s.spherical)throw Error{QCoreApplication::translate("Workbench","第 %1 个 E57 扫描站没有完整的三维坐标。").arg(i+1)};
      s.intensity=f.intensityField;s.rgb=f.colorRedField&&f.colorGreenField&&f.colorBlueField;
      s.count=e57::CompressedVectorNode(node.get("points")).childCount();
      if(s.count<=0||records>std::numeric_limits<qint64>::max()-s.count)
        throw Error{QCoreApplication::translate("Workbench","第 %1 个 E57 扫描站没有可用点或点数超限。").arg(i+1)};
      records+=s.count;
    }
    // One measured range across the entire file, ignoring invalid readings.
    // A first bounded pass also determines exact output counts without trusting
    // invalid records or writing a plausible zero at the origin.
    double lo=std::numeric_limits<double>::infinity(),hi=-lo;
    qint64 done=0;
    const auto progress=[&](int phase,qint64 n){tick(phase*50+int(49.*(double(done)+double(n))/double(records)));};
    for(int i=0;i<scanCount;++i) {
      auto &s=scans[i];
      visit(file,i,s,false,[&](qint64 n){progress(0,n);},[&](const Row &r){
        ++s.kept;if(r.intensityValid){++s.validIntensity;lo=std::min(lo,r.intensity);hi=std::max(hi,r.intensity);}
      });
      if(!s.kept)throw Error{QCoreApplication::translate("Workbench","第 %1 个 E57 扫描站没有有效三维点；未导入任何扫描站。").arg(i+1)};
      done+=s.count;
    }
    QList<E57Layer> layers;
    done=0;
    for(int i=0;i<scanCount;++i) {
      tick(50+int(49.*double(done)/double(records)));
      const auto &s=scans[i];
      QJsonObject meta{{"schema","gsw.e57_station/1"},{"index",i+1},{"name",QString::fromStdString(s.header.name)},
        {"guid",QString::fromStdString(s.header.guid)},{"fileGuid",QString::fromStdString(root.guid)},
        {"sourceFile",input.fileName()},{"coordinateMetadata",QString::fromStdString(root.coordinateMetadata)},
        {"poseProvided",s.pose.declared},{"rotationWxyz",json(s.pose.q)},{"translationMetres",json(s.pose.t)},
        {"pointFrame","file"},{"sourcePointCount",s.count},{"pointCount",s.kept},{"hasRgb",s.rgb},
        {"hasIntensity",s.intensity},{"validIntensityCount",s.validIntensity}};
      if(std::isfinite(lo))meta.insert("intensityRange",QJsonArray{lo,hi});
      // Preserve the scanner's channel scale for exchange. The brightest
      // observed sample and the preview bytes are not a bit-depth declaration.
      const auto &c=s.header.colorLimits;
      if(s.rgb && c.colorRedMinimum==0 && c.colorGreenMinimum==0 && c.colorBlueMinimum==0 &&
         c.colorRedMaximum==c.colorGreenMaximum && c.colorGreenMaximum==c.colorBlueMaximum &&
         (c.colorRedMaximum==1 || c.colorRedMaximum==255 || c.colorRedMaximum==65535))
        meta.insert("rgbMaximum", c.colorRedMaximum);
      QByteArray encoded=QJsonDocument(meta).toJson(QJsonDocument::Compact).toBase64();
      // Keep previously importable stations at the header size limit.
      if(encoded.size()>60000 && meta.contains("rgbMaximum")) {
        meta.remove("rgbMaximum");
        encoded=QJsonDocument(meta).toJson(QJsonDocument::Compact).toBase64();
      }
      if(encoded.size()>60000)throw Error{QCoreApplication::translate("Workbench","E57 扫描站元数据超过可安全保存的大小。")};
      const QString dest=QDir(stage->path()).filePath(QStringLiteral("station-%1.ply").arg(i+1,5,10,QLatin1Char('0')));
      QSaveFile out(dest);
      ProjectPayloadSha256 digest(ProjectPayloadSha256::Input::StationPly);
      if(!out.open(QIODevice::WriteOnly))throw Error{QCoreApplication::translate("Workbench","无法写入 E57 扫描站工作文件；请检查可用空间。")};
      QByteArray header="ply\nformat binary_little_endian 1.0\ncomment unit m\ncomment gsw_e57_station "+encoded+
        "\nelement vertex "+QByteArray::number(s.kept)+"\nproperty double x\nproperty double y\nproperty double z\n";
      if(s.rgb)header+="property uchar red\nproperty uchar green\nproperty uchar blue\nproperty double e57_color_red\nproperty double e57_color_green\nproperty double e57_color_blue\nproperty uchar e57_color_valid\n";
      if(s.intensity)header+="property double intensity\nproperty uchar e57_intensity_valid\nproperty uchar gsw_e57_intensity_code\n";
      writeAll(out,digest,header+"end_header\n");
      QByteArray bytes;bytes.reserve(512*1024);qint64 written=0;
      const Vec minimum{c.colorRedMinimum,c.colorGreenMinimum,c.colorBlueMinimum},maximum{c.colorRedMaximum,c.colorGreenMaximum,c.colorBlueMaximum};
      visit(file,i,s,true,[&](qint64 n){progress(1,n);},[&](const Row &r){
        for(double v:r.world)appendDouble(bytes,v);
        if(s.rgb) {
          for(int a=0;a<3;++a) {
            const bool declared=std::isfinite(minimum[a])&&std::isfinite(maximum[a])&&maximum[a]>minimum[a];
            const int value=!r.rgbValid?160:declared?displayByte(r.rgb[a],minimum[a],maximum[a]):
              qRound(std::clamp(r.rgb[a],0.,255.));
            bytes.append(char(value));
          }
          for(double v:r.rgb)appendDouble(bytes,v);
          bytes.append(char(r.rgbValid));
        }
        if(s.intensity) {
          // Code zero denotes missing only. Sensor value zero remains a valid
          // black; full original amplitudes are never replaced with this byte.
          appendDouble(bytes,r.intensity);bytes.append(char(r.intensityValid));
          bytes.append(char(r.intensityValid?1+qRound(displayByte(r.intensity,lo,hi)*254./255.):0));
        }
        ++written;
        if(bytes.size()>=512*1024){writeAll(out,digest,bytes);bytes.clear();}
      });
      writeAll(out,digest,bytes);
      const auto hash=digest.finishHex();
      if(written!=s.kept||hash.size()!=64||!out.commit())throw Error{QCoreApplication::translate("Workbench","无法完整写入 E57 扫描站；未修改工程。")};
      layers.append({dest,meta,QString::fromLatin1(hash)});done+=s.count;
    }
    file.Close();
    const QFileInfo after(path);
    if(beforeSize!=after.size()||beforeTime!=after.lastModified())throw Error{QCoreApplication::translate("Workbench","读取期间 E57 文件发生变化，请重新导入。")};
    tick(100);result.layers=std::move(layers);result.stage=std::move(stage);
  } catch(const Cancelled &) {result.cancelled=true;}
    catch(const Error &e){result.error=e.message;}
    catch(const e57::E57Exception &e){result.error=QCoreApplication::translate("Workbench","无法解码 E57 文件：%1").arg(QString::fromStdString(e.errorStr()));}
    catch(const std::exception &e){result.error=QCoreApplication::translate("Workbench","无法解码 E57 文件：%1").arg(QString::fromUtf8(e.what()));}
  return result;
}
} // namespace gsw
