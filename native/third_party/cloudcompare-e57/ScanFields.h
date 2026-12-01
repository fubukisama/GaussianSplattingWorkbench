// Adapted from CloudCompare qE57IO, E57Filter.cpp, v2.13.2.
// Copyright EDF R&D / TELECOM ParisTech (ENST-TSI).
// SPDX-License-Identifier: GPL-2.0-or-later
// See README.gsw.md. No global mutable state or CloudCompare GUI dependencies.
#pragma once
#include <E57Format.h>
#include <algorithm>
#include <array>
#include <cmath>

namespace gsw::cc_e57 {
using Vec = std::array<double,3>;
struct Pose {
  bool declared = false;
  std::array<double,4> q{1.,0.,0.,0.}; // original file order: w,x,y,z
  Vec t{};
  std::array<Vec,3> rows{{{1.,0.,0.},{0.,1.,0.},{0.,0.,1.}}};
  Vec world(const Vec &v) const {
    Vec out=t;
    for(int i=0;i<3;++i) for(int j=0;j<3;++j) out[i]+=rows[i][j]*v[j];
    return out;
  }
};
// GetPoseInformation: rotation and translation are independently optional.
// Keep the original quaternion; calculate the scene transform in double, once.
inline bool readPose(const e57::StructureNode &node,Pose &out) {
  out={};
  if(!node.isDefined("pose")) return true;
  out.declared=true;
  const e57::StructureNode pose(node.get("pose"));
  if(pose.isDefined("rotation")) {
    const e57::StructureNode rotNode(pose.get("rotation"));
    out.q[0]=e57::FloatNode(rotNode.get("w")).value();
    out.q[1]=e57::FloatNode(rotNode.get("x")).value();
    out.q[2]=e57::FloatNode(rotNode.get("y")).value();
    out.q[3]=e57::FloatNode(rotNode.get("z")).value();
    const auto [w,x,y,z]=out.q;
    const double n=w*w+x*x+y*y+z*z;
    if(!std::isfinite(n)||std::abs(n-1.)>1.e-5) return false;
    const double a=2./n;
    out.rows={{{1-a*(y*y+z*z), a*(x*y-z*w), a*(x*z+y*w)},
               {a*(x*y+z*w), 1-a*(x*x+z*z), a*(y*z-x*w)},
               {a*(x*z-y*w), a*(y*z+x*w), 1-a*(x*x+y*y)}}};
  }
  if(pose.isDefined("translation")) {
    const e57::StructureNode transNode(pose.get("translation"));
    out.t[0]=e57::FloatNode(transNode.get("x")).value();
    out.t[1]=e57::FloatNode(transNode.get("y")).value();
    out.t[2]=e57::FloatNode(transNode.get("z")).value();
  }
  return std::all_of(out.t.begin(),out.t.end(),[](double v){return std::isfinite(v);});
}
inline Vec cartesian(bool spherical,double r,double theta,double phi) {
  if(!spherical) return {r,theta,phi};
  const double cos_phi=std::cos(phi);
  return {r*cos_phi*std::cos(theta),r*cos_phi*std::sin(theta),r*std::sin(phi)};
}
inline bool validIntensity(bool hasField,int invalid,double value) {
  return hasField && invalid==0 && std::isfinite(value);
}
} // namespace gsw::cc_e57
