#include "LasModelExport.h"
#include "LasPointIO.h"
#include "LasPointProcess.h"
#include "PlyPointCloudLoader.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <cmath>

namespace gsw {
namespace {
QString badFields(){return QCoreApplication::translate("Workbench","LAS 无法无损表示此点云的未映射字段、缺测值或数值范围。请使用保留源属性的 PLY。");}
struct Labels {
  int intensity,cls,rn,nr,gps,nir,source,user,flags,channel,angle,dir,edge,iv,cv;
  std::array<int,3> color{},colorMax{};
  QStringList names,extra;
  bool good=true;
  explicit Labels(const PlySourceGeometry &s,const QJsonObject &meta):names(s.scalarNames){
    QSet<int> used;
    auto index=[&](std::initializer_list<const char*> aliases){int ix=-1;for(auto a:aliases){
      for(int j=0;j<names.size();++j)if(names[j]==QLatin1String(a)){used.insert(j);if(ix!=-1)good=false;ix=j;}}
      return ix;};
    index({"x"});index({"y"});index({"z"});index({"gsw_point_intensity_code","gsw_e57_intensity_code"});
    intensity=index({"intensity"});cls=index({"classification"});rn=index({"return_number"});nr=index({"number_of_returns"});
    gps=index({"gps_time"});nir=index({"nir","near_infrared"});source=index({"point_source_id"});user=index({"user_data"});
    flags=index({"classification_flags"});channel=index({"scanner_channel"});angle=index({"scan_angle"});dir=index({"scan_direction_flag"});edge=index({"edge_of_flight_line"});
    iv=index({"intensity_valid","e57_intensity_valid"});cv=index({"text_color_valid","e57_color_valid"});
    for(int k=0;k<3;++k){
      const int display=k==0?index({"red","r","diffuse_red"}):k==1?index({"green","g","diffuse_green"}):index({"blue","b","diffuse_blue"});
      const int raw=k==0?index({"text_red","e57_color_red","las_red"}):k==1?index({"text_green","e57_color_green","las_green"}):index({"text_blue","e57_color_blue","las_blue"});
      color[k]=raw>=0?raw:display;
      if(raw<0) colorMax[k]=display>=0?s.scalarRanges.value(display,-1):0;
      else if(names[raw].startsWith("las_")) colorMax[k]=65535;
      else colorMax[k]=meta.value("rgbMaximum").toInt(-1);
      if(color[k]>=0&&(colorMax[k]!=1&&colorMax[k]!=255&&colorMax[k]!=65535))good=false;
    }
    for(int i=0;i<names.size();++i)if(!used.contains(i))extra.append(names[i]);
    good&=(color[0]<0)==(color[1]<0)&&(color[1]<0)==(color[2]<0)&&(nir<0||color[0]>=0)&&
        (iv<0||intensity>=0)&&(cv<0||color[0]>=0);
  }
  bool decode(const QVector<double> &v,const SceneCoordinate3D &pos,lidar::Point &p)const{
    bool exact=true;
    auto integer=[&](int index,int low,int high,int fallback=0){if(index<0)return fallback;double n=v[index];
      if(!std::isfinite(n)||n<low||n>high||std::floor(n)!=n){exact=false;return 0;}return int(n);};
    if((iv>=0&&v[iv]!=1)||(cv>=0&&v[cv]!=1))return false;
    p.xyz={pos.x,pos.y,pos.z};p.intensity=quint16(integer(intensity,0,65535));p.classification=quint8(integer(cls,0,255));
    p.returnNumber=quint8(integer(rn,0,15,1));p.returnCount=quint8(integer(nr,0,15,1));
    p.source=quint16(integer(source,0,65535));p.user=quint8(integer(user,0,255));p.flags=quint8(integer(flags,0,15));
    p.channel=quint8(integer(channel,0,3));p.angle=qint16(integer(angle,-32768,32767));p.scanDirection=quint8(integer(dir,0,1));p.edge=quint8(integer(edge,0,1));
    if(gps>=0){p.gps=v[gps];if(!std::isfinite(p.gps))return false;}
    for(int k=0;k<3;++k)if(color[k]>=0){const double value=v[color[k]],max=colorMax[k],code=value*65535./max;
      if(!std::isfinite(code)||value<0||value>max||std::abs(code-std::round(code))>1e-6)return false;
      p.rgbNir[k]=quint16(std::round(code));}
    p.rgbNir[3]=quint16(integer(nir,0,65535));return exact;
  }
};
}
ModelExportResult exportLasModelFile(const ModelExportOptions &o){
  ModelExportResult result;
  if(o.applyTransform||!o.cameraCoordinateRecovery.isEmpty()){
    result.error=QCoreApplication::translate("Workbench","LAS/LAZ 保留源坐标，不烘焙场景变换或推测坐标系。");return result;}
  const bool compressed=o.format==ModelExportFormat::Laz;
  lidar::Result r;
  if(o.surveySource.value("schema").toString()=="gsw.las_points/1")
    r=o.surveyWorkerLanguage.isEmpty()?lidar::exportSnapshot(o.sourcePath,o.surveySource,o.destinationPath,compressed,o.deletedVertices,o.progress):
       lidar::exportIsolatedSnapshot(o.sourcePath,o.surveySource,o.destinationPath,compressed,o.deletedVertices,o.surveyWorkerLanguage,o.progress);
  else {
    QString error;PlySourceGeometry header;PlyGeometryVisitor scan;scan.includeSourceScalars=true;
    scan.begin=[&](const PlySourceGeometry &s){header=s;return true;};
    if(!PlyPointCloudLoader::visitSourceGeometry(o.sourcePath,scan,error)){result.error=error;return result;}
    if(header.gaussian||header.hasSplatFields||header.hasOtherData||header.faceCount||(!o.deletedVertices.isEmpty()&&o.deletedVertices.size()!=header.vertexCount)){
      result.error=QCoreApplication::translate("Workbench","LAS/LAZ 仅用于普通点云，不能舍弃网格、高斯或其他几何数据。");return result;}
    Labels fields(header,o.surveySource);
    if(!fields.extra.isEmpty()){result.error=QCoreApplication::translate("Workbench","LAS 无法保留这些 PLY 字段：%1。请改用保留源属性的 PLY。").arg(fields.extra.mid(0,12).join(", "));return result;}
    if(o.surveySource.value("schema")=="gsw.e57_station/1" && o.surveySource.value("hasRgb").toBool() &&
       !o.surveySource.contains("rgbMaximum")){
      result.error=QCoreApplication::translate("Workbench","无法确定此站适用的 LAS/LAZ 颜色范围。请使用 PLY，或重新导入原始 E57。");
      return result;
    }
    if(!fields.good){result.error=badFields();return result;}
    bool cancelled=false;int pass=0;
    const lidar::Stream stream=[&](const lidar::Sink &sink,QString &why){
      ++pass;PlyGeometryVisitor visitor;visitor.includeSourceScalars=true;
      visitor.begin=[&](const PlySourceGeometry &s){return s.vertexCount==header.vertexCount&&s.scalarNames==header.scalarNames&&s.scalarRanges==header.scalarRanges&&!s.hasOtherData;};
      visitor.cancelled=[&](int n){cancelled=o.progress&&o.progress((pass==1?8:25)+n*(pass==1?15:50)/100);return cancelled;};
      bool invalid=false;
      visitor.vertex=[&](qint64 i,const PlySourceVertex &v){if(!o.deletedVertices.isEmpty()&&o.deletedVertices.testBit(i))return true;
        lidar::Point p;if(!v.sourceScalars||!fields.decode(*v.sourceScalars,v.position,p)){invalid=true;return false;}sink(p);return true;};
      const bool ok=PlyPointCloudLoader::visitSourceGeometry(o.sourcePath,visitor,why);
      if (invalid) {
        why = badFields();
      }
      return ok;
    };
    QString crs=o.coordinates.coordinateReferenceSystem;
    const QFileInfo src(o.sourcePath);QFile prj(src.dir().filePath(src.completeBaseName()+".prj"));
    if(prj.exists()){if(prj.size()>65534||!prj.open(QIODevice::ReadOnly)){result.error=badFields();return result;}crs=QString::fromUtf8(prj.readAll()).trimmed();}
    r=lidar::exportNew(o.sourcePath,o.destinationPath,compressed,fields.nir>=0?8:fields.color[0]>=0?7:6,crs,stream,o.progress);
    if(cancelled){r.cancelled=true;r.ok=false;r.error.clear();}
  }
  result.success=r.ok;result.cancelled=r.cancelled;result.error=r.error;return result;
}
} // namespace gsw
