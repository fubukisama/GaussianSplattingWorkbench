#include "E57Import.h"
#include <E57SimpleWriter.h>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QTemporaryDir>
#include <QtEndian>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <numbers>

int main(int argc,char **argv) {
  QCoreApplication app(argc,argv);QTemporaryDir tmp;
  const auto need=[](bool v,const char *why){if(!v)std::fprintf(stderr,"E57 FIELD FAIL: %s\n",why);return v;};
  if(!tmp.isValid())return 2;
  QDir d(tmp.path());const auto path=d.filePath("fields.e57");
  try {
    e57::Writer writer(path.toUtf8().toStdString(),e57::WriterOptions{});
    e57::Data3D a;a.name="Amplitude";a.pointCount=4;auto &f=a.pointFields;
    f.cartesianXField=f.cartesianYField=f.cartesianZField=f.cartesianInvalidStateField=true;
    f.intensityField=f.isIntensityInvalidField=true;f.pointRangeNodeType=e57::NumericalNodeType::Double;
    f.intensityNodeType=e57::NumericalNodeType::Double;
    std::array<double,4> x{0,1,2,3},y{},z{1,1,1,1},intensity{0,99,50.5,999};
    std::array<int8_t,4> badXYZ{0,0,0,1},badI{0,1,0,0};
    e57::Data3DPointsDouble pa;pa.cartesianX=x.data();pa.cartesianY=y.data();pa.cartesianZ=z.data();
    pa.cartesianInvalidState=badXYZ.data();pa.intensity=intensity.data();pa.isIntensityInvalid=badI.data();
    writer.WriteData3DData(a,pa);
    e57::Data3D b;b.name="Spherical";b.pointCount=1;b.pose.translation.x=1000.;
    auto &s=b.pointFields;s.sphericalRangeField=s.sphericalAzimuthField=s.sphericalElevationField=true;
    s.pointRangeNodeType=e57::NumericalNodeType::Double;s.angleNodeType=e57::NumericalNodeType::Double;
    double range=2.,azimuth=std::numbers::pi/2.,elevation=0.;e57::Data3DPointsDouble pb;
    pb.sphericalRange=&range;pb.sphericalAzimuth=&azimuth;pb.sphericalElevation=&elevation;
    writer.WriteData3DData(b,pb);writer.Close();
  }catch(const std::exception &e){std::fprintf(stderr,"Fixture writer: %s\n",e.what());return 2;}
  auto result=gsw::readE57Stations(path,d.path());
  if(!need(result.stage&&result.layers.size()==2,qPrintable(result.error)))return 2;
  const auto &a=result.layers[0];const auto &b=result.layers[1];
  if(!need(!a.station["poseProvided"].toBool()&&!a.station["hasRgb"].toBool()&&
        a.station["pointCount"].toInteger()==3&&a.station["validIntensityCount"].toInteger()==2&&
        a.station["intensityRange"].toArray()==QJsonArray{0.,50.5},"invalid samples must not enter the measured range"))return 2;
  const auto body=[](const QString &path){
    QFile file(path);if(!file.open(QIODevice::ReadOnly))return QByteArray{};
    while(!file.atEnd())if(file.readLine().trimmed()=="end_header")return file.readAll();return QByteArray{};
  };
  const auto bytes=body(a.path);
  const auto dbl=[](const char *p){return std::bit_cast<double>(qFromLittleEndian<quint64>(p));};
  if(!need(bytes.size()==3*34,"intensity-only stations have no fabricated RGB attributes"))return 2;
  for(int i=0;i<3;++i) {
    const auto p=bytes.constData()+34*i;
    if(!need(dbl(p)==i&&dbl(p+24)==std::array{0.,99.,50.5}[i]&&
          static_cast<unsigned char>(p[32])==std::array{1,0,1}[i]&&
          static_cast<unsigned char>(p[33])==std::array{1,0,255}[i],"valid zero, masked raw amplitude and display code must stay distinct"))return 2;
  }
  const auto xyz=body(b.path);
  if(!need(!b.station["hasIntensity"].toBool()&&xyz.size()==24&&std::abs(dbl(xyz.constData())-1000.)<1.e-10&&
        std::abs(dbl(xyz.constData()+8)-2.)<1.e-10&&std::abs(dbl(xyz.constData()+16))<1.e-10,
        "spherical radians and pose applied exactly once; no fabricated intensity"))return 2;
  const auto dirs=[&]{return d.entryList({QStringLiteral("e57-stations-*")},QDir::Dirs|QDir::NoDotAndDotDot);};
  const auto before=dirs(); QFile broken(d.filePath("truncated.e57"));
  if(!broken.open(QIODevice::WriteOnly)||broken.write("ASTM-E57",8)!=8)return 2;broken.close();
  auto failed=gsw::readE57Stations(broken.fileName(),d.path());
  if(!need(!failed.error.isEmpty()&&!failed.stage&&failed.layers.isEmpty()&&dirs()==before,"decode failure has no partial layers or working folder"))return 2;
  std::puts("E57 FIELD PASS: invalid coordinates, raw amplitudes, zero vs missing, spherical coordinates, absent fields/pose, atomic failure");
  return 0;
}
