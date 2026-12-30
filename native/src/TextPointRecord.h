#pragma once
#include <QByteArray>
#include <QtEndian>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <limits>

namespace gsw::textpoints::record {
// These properties are shared by XYZ/CSV and Cyclone PTX. RGB for display
// stays separate from the unscaled source channels and their validity flag.
struct Parsed {
  std::array<double,3> xyz{},rgb{};
  double intensity=std::numeric_limits<double>::quiet_NaN();
  bool rgbValid=true,iValid=false;
};
inline void real64(QByteArray &b,double d){
  const auto le=qToLittleEndian(std::bit_cast<quint64>(d));
  b.append(reinterpret_cast<const char*>(&le),8);
}
inline quint8 intensityCode(double v,double lo,double hi){
  if(lo==hi)return 128;
  if(v<=lo)return 1;
  if(v>=hi)return 255;
  const double span=hi-lo;
  const double x=std::isfinite(span)?(v-lo)/span:(v*.5-lo*.5)/(hi*.5-lo*.5);
  return quint8(1+qRound(std::clamp(x,0.,1.)*254.));
}
inline void properties(QByteArray &header,bool rgb,bool hasI) {
  header+="property double x\nproperty double y\nproperty double z\n";
  if(rgb)header+="property uchar red\nproperty uchar green\nproperty uchar blue\nproperty double text_red\nproperty double text_green\nproperty double text_blue\nproperty uchar text_color_valid\n";
  if(hasI)header+="property double intensity\nproperty uchar intensity_valid\nproperty uchar gsw_point_intensity_code\n";
}
inline void append(QByteArray &buffer,const Parsed &r,bool rgb,bool hasI,double cmax,double lo,double hi) {
  for(double v:r.xyz)real64(buffer,v);
  if(rgb){
    for(double c:r.rgb)buffer.append(char(r.rgbValid?qRound(c/cmax*255.):160));
    for(double c:r.rgb)real64(buffer,c);
    buffer.append(char(r.rgbValid));
  }
  if(hasI){
    real64(buffer,r.intensity);
    buffer.append(char(r.iValid));
    buffer.append(char(r.iValid?intensityCode(r.intensity,lo,hi):0));
  }
}
} // namespace gsw::textpoints::record
