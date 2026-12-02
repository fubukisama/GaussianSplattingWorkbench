// Adapted from CloudCompare qCC_io AsciiOpenDlg.cpp / AsciiFilter.cpp, v2.13.2.
// Copyright EDF R&D / TELECOM ParisTech (ENST-TSI). SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QStringList>
#include <algorithm>
#include <array>
#include <cmath>

namespace gsw::cc_ascii {
enum class Delimiter { Auto, Space, Tab, Comma, Semicolon };
enum Role { X, Y, Z, Red, Green, Blue, Intensity, Roles, Ignore=-1 };
constexpr int maxColumns=256;
inline QChar separator(Delimiter d) {
  switch(d){case Delimiter::Tab:return u'\t';case Delimiter::Comma:return u',';
    case Delimiter::Semicolon:return u';';default:return u' ';}
}
// Based on CouldBeX/Y/Z/R/G/B/Rf/Gf/Bf/Scal. These are suggestions, never
// authority to convert an arbitrary named survey column without confirmation.
inline Role headerRole(QString colHeader) {
  colHeader=colHeader.trimmed().toUpper();
  const auto head=colHeader.section(u'[',0,0).section(u'(',0,0).trimmed();
  if(head==u"X"||head==u"TX"||head==u"COORD_X"||head==u"EASTING")return X;
  if(head==u"Y"||head==u"TY"||head==u"COORD_Y"||head==u"NORTHING")return Y;
  if(head==u"Z"||head==u"TZ"||head==u"COORD_Z"||head==u"ELEVATION"||head==u"HEIGHT")return Z;
  if(head==u"R"||head==u"RF"||head==u"RED"||head==u"COLOR_RED")return Red;
  if(head==u"G"||head==u"GF"||head==u"GREEN"||head==u"COLOR_GREEN")return Green;
  if(head==u"B"||head==u"BF"||head==u"BLUE"||head==u"COLOR_BLUE")return Blue;
  if(head.contains(u"INTENSITY")||head==u"SCALAR"||head==u"REFLECTANCE"||head==u"I"||
     head==u"强度"||head==u"反射强度"||head==u"強度"||head==u"反射強度")return Intensity;
  return Ignore;
}
// The unquoted whitespace path is AsciiFilter's simplified()/split. CSV
// deliberately keeps empty fields, where SkipEmptyParts would shift roles.
inline bool fields(const QString &line,Delimiter d,QStringList &out) {
  out.clear();const auto sep=separator(d);const bool ws=d==Delimiter::Space;
  if(!line.contains(u'"')){
    const QString input=ws?line.simplified():line;
    if(input.count(sep)>=maxColumns)return false;
    out=input.split(sep,ws?Qt::SkipEmptyParts:Qt::KeepEmptyParts);
    for(auto &s:out)s=s.trimmed();
    return true;
  }
  QString cell;bool quoted=false,closed=false;
  auto push=[&]{if(out.size()>=maxColumns)return false;out<<cell.trimmed();cell.clear();closed=false;return true;};
  for(qsizetype i=0;i<line.size();++i){
    const QChar c=line[i];
    if(quoted){if(c==u'"'){
          if(i+1<line.size()&&line[i+1]==u'"'){cell+=c;++i;}else{quoted=false;closed=true;}
        }else cell+=c;continue;}
    if(ws?c.isSpace():c==sep){
      if(!ws||closed||!cell.isEmpty()){if(!push())return false;}
    }else if(closed){if(!c.isSpace())return false;}
    else if(c==u'"'){if(!cell.trimmed().isEmpty())return false;cell.clear();quoted=true;}
    else cell+=c;
  }
  if(quoted)return false;
  return (ws&&!closed&&cell.isEmpty())||push();
}
inline bool number(const QString &s,double &v){bool ok=false;v=s.toDouble(&ok);return ok&&std::isfinite(v);}
// Adapted from AsciiOpenDlg::autoFindBestSeparator: try each candidate and
// prefer the one yielding the most usable columns. Score consistent data rows
// first, so a delimiter inside a quoted label does not beat the data delimiter.
inline Delimiter detect(const QStringList &lines,bool csv) {
  std::array<Delimiter,4> ds{Delimiter::Tab,csv?Delimiter::Comma:Delimiter::Space,
      Delimiter::Semicolon,csv?Delimiter::Space:Delimiter::Comma};
  Delimiter best=csv?Delimiter::Comma:Delimiter::Space;int bestScore=-1;
  for(auto d:ds){std::array<int,maxColumns+1> scores{};
    for(const auto &line:lines){
      QStringList parts;if(!fields(line,d,parts)||parts.size()<3)continue;
      int numeric=0;double v=0;for(const auto &s:parts)numeric+=number(s,v);
      if(numeric>=3)scores[parts.size()]+=1024+std::min(numeric,32);
    }
    const int s=*std::max_element(scores.begin(),scores.end());
    if(s>0&&s>bestScore){bestScore=s;best=d;}
  }
  return best;
}
} // namespace gsw::cc_ascii
