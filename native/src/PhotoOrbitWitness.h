#pragma once

// Windows QA only. Analytically calibrated photographs (polygon rasterization)
// and independent point samples of the same surfaces. No user assets, model
// readback, or viewport projection helpers are involved in deriving the photos.
#include <QByteArray>
#include <QColor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPolygonF>
#include <QQuaternion>
#include <QVector3D>
#include <array>
#include <cmath>
#include <utility>

namespace gsw::orbitqa {

inline constexpr int count = 24;
inline constexpr int raster = 512;
// One lower-ring portrait exercises a different aspect ratio and intrinsics.
inline constexpr int photoHeight(int i) { return i == 3 ? 640 : raster; }
inline constexpr int focal = 530;
inline constexpr double radius = 4.5;
inline constexpr double pi = 3.14159265358979323846;
inline constexpr float halfSide = .52F;
inline constexpr float markerHalf = .105F;
inline constexpr float plateRadius = 1.38F;

inline QString name(int i) {
  return QStringLiteral("orbit_%1.png").arg(i, 3, 10, QLatin1Char('0'));
}
inline QColor badge(int i) { return {32 + 60 * (i % 4), 45 + 72 * ((i / 4) % 3), 46 + 110 * (i / 12)}; }
inline QColor background() { return {76,103,123}; }
inline QColor markerInk() { return {247,16,210}; }
inline QColor modelMarkerInk() { return {249,231,19}; }
inline QVector3D marker() { return {.32F,-.27F,halfSide}; }
inline double azimuth(int i) { return (7.5 + 30. * (i % 12)) * pi / 180.; }
inline double elevation(int i) { return (i < 12 ? 30. : 50.) * pi / 180.; }

struct Camera {
  QVector3D eye, right, down, forward;
};

inline Camera camera(int i) {
  const double a=azimuth(i), e=elevation(i);
  const double s=std::sin(a), c=std::cos(a), se=std::sin(e), ce=std::cos(e);
  // Columns of the OpenCV camera-to-world rotation; world +Z points up.
  return {{float(radius*s*ce), float(-radius*c*ce), float(radius*se)},
          {float(c),float(s),0},
          {float(s*se),float(-c*se),float(-ce)},
          {float(-s*ce),float(c*ce),float(-se)}};
}

inline QPointF project(int i, QVector3D world) {
  const auto c = camera(i);
  const auto d = world - c.eye;
  const double f = focal / double(QVector3D::dotProduct(d,c.forward));
  return {raster*.5 + f*QVector3D::dotProduct(d,c.right),
          photoHeight(i)*.5 + f*QVector3D::dotProduct(d,c.down)};
}

struct Board {
  QByteArray ply;
  QJsonArray cameras;
  std::array<QImage,count> photos;

  bool writeDataset(const QString &dataset) const {
    const QDir dir(dataset);
    for (const auto &folder : {QStringLiteral("images"), QStringLiteral("input"),
                               QStringLiteral("source/originals"), QStringLiteral("sparse/0")})
      if (!dir.mkpath(folder)) return false;
    const auto put = [&](const QString &path,const QByteArray &data) {
      QFile f(dir.filePath(path));
      return f.open(QIODevice::WriteOnly|QIODevice::NewOnly) &&
             f.write(data)==data.size() && f.flush();
    };
    QJsonArray media;
    QByteArray poses, tracks;
    for (int i=0; i<count; ++i) {
      const auto file=name(i);
      const auto registered=QStringLiteral("images/")+file;
      const auto archive=QStringLiteral("source/originals/")+file;
      const auto original=dir.filePath(archive);
      if (QFileInfo::exists(original) || !photos[i].save(original) ||
          !QFile::copy(original,dir.filePath(registered)) ||
          !QFile::copy(original,dir.filePath(QStringLiteral("input/")+file))) return false;
      media.append(QJsonObject{{"kind","image"},{"relativePath",file},{"archivePath",archive},
                               {"trainingPath",registered},{"byteSize",QFileInfo(original).size()}});
      // Independent world-to-camera quaternion: Rx(pi/2+elevation)*Rz(-azimuth).
      // All optical axes target the origin. Preserve double precision because
      // the loader checks each recovered centre against cameras.json.
      const double a=azimuth(i)*.5, h=pi*.25+elevation(i)*.5;
      const double ca=std::cos(a),sa=std::sin(a),ch=std::cos(h),sh=std::sin(h);
      poses += QByteArray::number(3+7*i);
      for (double value : {ch*ca, sh*ca, sh*sa, -ch*sa, 0., 0., radius}) {
        poses += ' '; poses += QByteArray::number(value,'g',17);
      }
      poses += (i==3 ? " 92 " : " 91 "); poses += file.toUtf8(); poses += '\n';
      // A surveyed tie point on the top face visible from both camera rings.
      const auto uv=project(i,marker());
      poses += QByteArray::number(uv.x(),'g',12)+' '+QByteArray::number(uv.y(),'g',12)+" 1\n";
      tracks += ' '; tracks += QByteArray::number(3+7*i); tracks += " 0";
    }
    return put(QStringLiteral("sparse/0/cameras.txt"),
               "91 PINHOLE 512 512 530 530 256 256\n92 PINHOLE 512 640 530 530 256 320\n") &&
           put(QStringLiteral("sparse/0/images.txt"),poses) &&
           put(QStringLiteral("sparse/0/points3D.txt"),"1 0.32 -0.27 0.52 247 16 210 0.0"+tracks+'\n') &&
           put(QStringLiteral("source/metadata_manifest.json"),
               QJsonDocument(QJsonObject{{"version",1},{"files",media}}).toJson());
  }
};

inline Board makeBoard(bool volume, QColor underlay = {}) {
  Board board;
  const QColor disk(182,187,192);
  const auto plate=[](double r,double angle) {
    return QVector3D(float(r*std::cos(angle)),float(r*std::sin(angle)),-halfSide);
  };
  for (int i=0; i<count; ++i) {
    const auto cam=camera(i);
    QJsonArray rotation;
    for (int k=0;k<3;++k) rotation.append(QJsonArray{cam.right[k],cam.down[k],cam.forward[k]});
    board.cameras.append(QJsonObject{{"id",i},{"img_name",name(i)},{"width",raster},{"height",photoHeight(i)},
      {"fx",focal},{"fy",focal},{"position",QJsonArray{cam.eye.x(),cam.eye.y(),cam.eye.z()}},
      {"rotation",rotation}});
    auto &img=board.photos[i];
    img=QImage(raster,photoHeight(i),QImage::Format_RGB32);
    img.fill(background());
    QPainter paint(&img);
    paint.setRenderHint(QPainter::Antialiasing);
    // The outer frame and surrounding field have no corresponding splats.
    paint.setPen(QPen(QColor(229,239,246),3));
    paint.drawRect(QRectF(12,12,raster-24,img.height()-24));
    paint.fillRect(0,0,32,32,badge(i));
    // Repeat the source ID away from cropped corners in the free viewport.
    paint.fillRect(244,44,24,18,badge(i));
    paint.fillRect(244,img.height()-62,24,18,badge(i));
    paint.setPen(Qt::NoPen);
    paint.setBrush(disk);
    QPolygonF rim;
    for (int k=0;k<128;++k) rim << project(i,plate(plateRadius,k*2.*pi/128.));
    paint.drawPolygon(rim);
    // Bright plates with asymmetric black registration dots outside the cube.
    for (int k=0;k<8;++k) {
      const auto c=plate(1.085,k*pi*.25);
      const auto square=[&](QVector3D center,float half,const QColor &ink) {
        QPolygonF polygon;
        for (auto [x,y]:std::array<std::pair<float,float>,4>{{
                 {-half,-half},{half,-half},{half,half},{-half,half}}})
          polygon << project(i,center+QVector3D(x,y,0));
        paint.setBrush(ink);
        paint.drawPolygon(polygon);
      };
      square(c,.137F,QColor(247,247,247));
      square(c,.036F,QColor(18,18,18));
      square(c+plate(.085,k*pi*.25)+QVector3D(0,0,halfSide),.021F,QColor(18,18,18));
    }
  }

  QByteArray rows;
  int n=0;
  const auto point=[&](QVector3D p,QVector3D normal,QColor color,float sigma) {
    if (underlay.isValid()) {
      // Same deep notch in both palettes. The photograph still has the full face.
      if (normal.z() > .9F && p.z() > 0 && std::abs(p.x()) < .14F && std::abs(p.y()) < .22F)
        return;
      color = underlay;
    }
    const auto q=QQuaternion::rotationTo({0,0,1},normal);
    const auto field=[&](float value){rows+=QByteArray::number(value,'g',8);rows+=' ';};
    for (float v:{p.x(),p.y(),p.z(),(float(color.redF())-.5F)/.2820948F,
                 (float(color.greenF())-.5F)/.2820948F,(float(color.blueF())-.5F)/.2820948F,
                 4.F,std::log(sigma),std::log(sigma)}) field(v);
    if (volume) field(std::log(sigma*.65F));
    field(q.scalar());field(q.x());field(q.y());rows+=QByteArray::number(q.z(),'g',8);rows+='\n';
    ++n;
  };
  const QVector3D up(0,0,1);
  for (int y=-42;y<=42;++y) for (int x=-42;x<=42;++x) {
    if (x*x+y*y>42*42) continue;
    const QVector3D p(x*plateRadius/42.F,y*plateRadius/42.F,-halfSide);
    if (std::abs(p.x())<halfSide && std::abs(p.y())<halfSide) continue;
    point(p,up,disk,.028F);
  }
  const auto face=[&](QVector3D normal,QVector3D u,QVector3D v,QColor ink) {
    const bool top=normal==up;
    const auto position=[&](float x,float y){return normal*halfSide+x*u+y*v;};
    const auto checkered=[&](int x,int y){return (x+y)%2?ink.lighter(115):ink;};
    for (int y=0;y<32;++y) for (int x=0;x<32;++x) {
      const auto p=position(halfSide*((x+.5F)/16.F-1.F),halfSide*((y+.5F)/16.F-1.F));
      const auto offset=p-marker();
      const bool patch=top && std::abs(offset.x())<=markerHalf && std::abs(offset.y())<=markerHalf;
      point(p,normal,patch?modelMarkerInk():checkered(x/4,y/4),.027F);
    }
    for (int i=0;i<count;++i) {
      if (QVector3D::dotProduct(camera(i).eye,normal)<=halfSide) continue;
      QPainter paint(&board.photos[i]);
      paint.setRenderHint(QPainter::Antialiasing);
      const auto panel=[&](float x,float y,float size,QColor color) {
        QPolygonF quad;
        quad << project(i,position(x,y)) << project(i,position(x+size,y))
             << project(i,position(x+size,y+size)) << project(i,position(x,y+size));
        paint.setBrush(color);paint.setPen(QPen(color,1));paint.drawPolygon(quad);
      };
      const float step=halfSide/4.F;
      for(int y=0;y<8;++y) for(int x=0;x<8;++x)
        panel(x*step-halfSide,y*step-halfSide,step,checkered(x,y));
      if (top) panel(marker().x()-markerHalf,marker().y()-markerHalf,2.F*markerHalf,markerInk());
    }
  };
  const QVector3D right(1,0,0),back(0,1,0);
  face(-back,right,up,{207,39,46});face(right,back,up,{22,184,57});
  face(back,-right,up,{211,91,24});face(-right,-back,up,{114,47,189});
  face(up,right,back,{34,59,199});
  board.ply="ply\nformat ascii 1.0\nelement vertex "+QByteArray::number(n)+
    "\nproperty float x\nproperty float y\nproperty float z\n"
    "property float f_dc_0\nproperty float f_dc_1\nproperty float f_dc_2\n"
    "property float opacity\nproperty float scale_0\nproperty float scale_1\n";
  if (volume) board.ply+="property float scale_2\n";
  board.ply+="property float rot_0\nproperty float rot_1\nproperty float rot_2\nproperty float rot_3\nend_header\n"+rows;
  return board;
}
} // namespace gsw::orbitqa
