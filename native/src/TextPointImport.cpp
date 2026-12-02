#include "TextPointImport.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QSaveFile>
#include <QtEndian>
#include <bit>
#include <limits>

namespace gsw::textpoints {
namespace {
using namespace cc_ascii;
constexpr qint64 lineLimit=256*1024, prefixLimit=4*1024*1024;
constexpr int samples=20;
struct Failure { QString message; };
struct Cancel {};
QString changed(){return QCoreApplication::translate("Workbench","预览后或导入期间源文件发生变化，请重新打开。");}
QString cannotRead(){return QCoreApplication::translate("Workbench","无法读取文本点云文件。");}
QString cannotWrite(){return QCoreApplication::translate("Workbench","无法完整写入点云工作文件，请检查可用空间。");}
QString invalidLine(qint64 n){return QCoreApplication::translate("Workbench","第 %1 行的引号不完整或列数超过 256。").arg(n);}
QString widthError(qint64 n,int got,int expected){return QCoreApplication::translate("Workbench","第 %1 行有 %2 列，预期 %3 列；未导入点云。").arg(n).arg(got).arg(expected);}
QString readLine(QFile &file,qint64 n,QCryptographicHash &hash){
  const QByteArray bytes=file.readLine(lineLimit+2);
  if(bytes.isEmpty()&&file.error()!=QFileDevice::NoError)throw Failure{cannotRead()};
  if(bytes.size()>lineLimit)throw Failure{QCoreApplication::translate("Workbench","第 %1 行超过 256 KiB 的单行上限。").arg(n)};
  hash.addData(bytes);QByteArrayView view(bytes);
  if(n==1&&view.startsWith("\xEF\xBB\xBF"))view=view.sliced(3);
  if(!view.isValidUtf8()||view.contains('\0'))throw Failure{QCoreApplication::translate("Workbench","第 %1 行不是有效的 UTF-8 文本。").arg(n)};
  while(!view.empty()&&(view.back()=='\n'||view.back()=='\r'))view.chop(1);
  return QString::fromUtf8(view);
}
bool comment(const QString &s){return s.startsWith(u'#')||s.startsWith(u"//");}
bool missing(const QString &s){return s.isEmpty()||s==u"-"||s.compare(u"nan",Qt::CaseInsensitive)==0||
    s.compare(u"na",Qt::CaseInsensitive)==0||s.compare(u"n/a",Qt::CaseInsensitive)==0||s.compare(u"null",Qt::CaseInsensitive)==0;}
int numericCells(const QStringList &v){double d;return int(std::count_if(v.begin(),v.end(),[&](const auto &s){return number(s,d);}));}
Mapping named(const QStringList &v){
  Mapping m;std::array<int,Roles> seen{};bool normalized=false;
  for(int i=0;i<v.size();++i){const Role r=headerRole(v[i]);if(r==Ignore)continue;
    m.col[r]=++seen[r]==1?i:-1;
    if(r>=Red&&r<=Blue){const auto h=v[i].trimmed().toUpper();normalized|=h==u"RF"||h==u"GF"||h==u"BF";}
  }
  if(normalized)m.color=ColorScale::Unit;
  return m;
}
bool allAxes(const Mapping &m){return m.col[X]>=0&&m.col[Y]>=0&&m.col[Z]>=0;}
bool legacyShape(const QList<QStringList> &rows){
  if(rows.isEmpty())return false;
  for(const auto &r:rows){if(r.size()!=6)return false;
    double d;for(int k=0;k<3;++k)if(!number(r[k],d))return false;
    for(int k=3;k<6;++k){const auto &s=r[k];if(s.isEmpty()||s.size()>3||
        std::any_of(s.begin(),s.end(),[](QChar c){return c<u'0'||c>u'9';})||s.toInt()>255)return false;}
  }return true;
}
struct Parsed {std::array<double,3> xyz{},rgb{}; double intensity=std::numeric_limits<double>::quiet_NaN();bool rgbValid=true,iValid=false;};
Parsed parse(const QStringList &v,const Mapping &m,qint64 line){
  Parsed p;
  for(int a=0;a<3;++a)if(!number(v[m.col[a]],p.xyz[a]))
    throw Failure{QCoreApplication::translate("Workbench","第 %1 行、第 %2 列不是有效的有限坐标。").arg(line).arg(m.col[a]+1)};
  if(m.col[Red]>=0){
    const double max=m.color==ColorScale::Byte?255.:m.color==ColorScale::Word?65535.:1.;
    for(int a=0;a<3;++a){int c=m.col[Red+a];const auto &s=v[c];double &d=p.rgb[a];
      if(missing(s)){p.rgbValid=false;d=std::numeric_limits<double>::quiet_NaN();continue;}
      if(!number(s,d)||d<0.||d>max||(m.color!=ColorScale::Unit&&d!=std::floor(d)))
        throw Failure{QCoreApplication::translate("Workbench","第 %1 行、第 %2 列的颜色不符合所选数值范围。").arg(line).arg(c+1)};
    }
  }
  if(m.col[Intensity]>=0){int c=m.col[Intensity];if(!missing(v[c])){
    if(!number(v[c],p.intensity))throw Failure{QCoreApplication::translate("Workbench","第 %1 行、第 %2 列不是有效的强度值或缺测标记。").arg(line).arg(c+1)};
    p.iValid=true;
  }}
  return p;
}
void real64(QByteArray &b,double d){const auto le=qToLittleEndian(std::bit_cast<quint64>(d));b.append(reinterpret_cast<const char*>(&le),8);}
quint8 intensityCode(double v,double lo,double hi){
  if(lo==hi)return 128;
  if(v<=lo)return 1;if(v>=hi)return 255;
  const double span=hi-lo;
  const double x=std::isfinite(span)?(v-lo)/span:(v*.5-lo*.5)/(hi*.5-lo*.5);
  return quint8(1+qRound(std::clamp(x,0.,1.)*254.));
}
QString sepName(Delimiter d){switch(d){case Delimiter::Tab:return "tab";case Delimiter::Comma:return "comma";case Delimiter::Semicolon:return "semicolon";default:return "space";}}
}

Preview inspect(const QString &path,Options options){
  using namespace cc_ascii;Preview p;p.source=QFileInfo(path).absoluteFilePath();p.options=options;
  try{
    QFile file(p.source);if(!file.open(QIODevice::ReadOnly))throw Failure{cannotRead()};
    const QFileInfo info(file);p.size=info.size();p.mtime=info.lastModified().toMSecsSinceEpoch();
    if(options.skip<0||options.skip>4096)throw Failure{QCoreApplication::translate("Workbench","可跳过的前置行数为 0–4096。")};
    QStringList lines,comments;QList<qint64> nums;QCryptographicHash hash(QCryptographicHash::Sha256);qint64 n=0;
    while(!file.atEnd()&&lines.size()<samples+1&&file.pos()<prefixLimit&&n<options.skip+8192){
      QString line=readLine(file,++n,hash);if(n<=options.skip)continue;
      const auto t=line.trimmed();if(t.isEmpty())continue;
      if(comment(t)){if(lines.isEmpty()){if(comments.size()==8)comments.removeFirst();comments<<t.sliced(t.startsWith(u'#')?1:2).trimmed();}continue;}
      lines<<line;nums<<n;
    }
    p.prefixBytes=file.pos();p.prefixSha=hash.result();
    if(lines.isEmpty())throw Failure{QCoreApplication::translate("Workbench","预览范围内没有点数据。请检查文件、分隔符或跳过的行数。")};
    const bool csv=QFileInfo(path).suffix().compare(u"csv",Qt::CaseInsensitive)==0;
    p.delimiter=options.delimiter==Delimiter::Auto?detect(lines,csv):options.delimiter;
    for(qsizetype i=0;i<lines.size();++i){QStringList f;if(!fields(lines[i],p.delimiter,f))throw Failure{invalidLine(nums[i])};
      p.rows<<f;p.lineNumbers<<nums[i];}
    p.width=int(p.rows.front().size());
    if(options.header==Header::Auto)for(auto i=comments.crbegin();i!=comments.crend();++i){
      QStringList h;if(fields(*i,p.delimiter,h)&&h.size()==p.width&&allAxes(named(h))){p.names=h;break;}
    }
    const bool header=options.header==Header::First||(options.header==Header::Auto&&p.names.isEmpty()&&
      (allAxes(named(p.rows.front()))||(p.rows.size()>1&&numericCells(p.rows.front())==0&&numericCells(p.rows[1])>=3)));
    if(header){p.names=p.rows.takeFirst();p.headerLine=p.lineNumbers.takeFirst();}
    if(p.rows.isEmpty()||p.width<3)throw Failure{QCoreApplication::translate("Workbench","至少需要三个坐标列和一行点数据，请检查分隔符与表头。")};
    for(qsizetype i=0;i<p.rows.size();++i)if(p.rows[i].size()!=p.width)throw Failure{widthError(p.lineNumbers[i],int(p.rows[i].size()),p.width)};
    p.suggested=named(p.names);
    if(p.names.isEmpty()||std::all_of(p.suggested.col.begin(),p.suggested.col.end(),[](int c){return c<0;})){
      p.suggested.col[X]=0;p.suggested.col[Y]=1;p.suggested.col[Z]=2;
      if(p.width==4)p.suggested.col[Intensity]=3;
      if(p.width>=6){p.suggested.col[Red]=3;p.suggested.col[Green]=4;p.suggested.col[Blue]=5;if(p.width==7)p.suggested.col[Intensity]=6;}
    }
    const QStringList standardNames{"x","y","z","red","green","blue"};
    p.standard=(csv&&p.delimiter==Delimiter::Comma&&p.headerLine>0&&p.names==standardNames)||
      (!csv&&p.delimiter==Delimiter::Space&&comments.isEmpty()&&p.names.isEmpty()&&legacyShape(p.rows));
    if(p.rows.size()>samples){p.rows.removeLast();p.lineNumbers.removeLast();}
  }catch(const Failure &e){p.error=e.message;}
  return p;
}

QString mappingError(const Preview &p,const Mapping &m){
  using namespace cc_ascii;if(!p.error.isEmpty())return p.error;
  if(!allAxes(m))return QCoreApplication::translate("Workbench","请分别为 X、Y、Z 选择一列。");
  const int rgb=int(m.col[Red]>=0)+int(m.col[Green]>=0)+int(m.col[Blue]>=0);
  if(rgb!=0&&rgb!=3)return QCoreApplication::translate("Workbench","请选齐 R、G、B 三列，或全部不导入。");
  std::array<bool,maxColumns> used{};
  for(int c:m.col){if(c==-1)continue;if(c<0||c>=p.width||c>=maxColumns||used[c])
      return QCoreApplication::translate("Workbench","同一列不能重复分配；请选择不同的有效列。");used[c]=true;}
  try {for(qsizetype i=0;i<p.rows.size();++i)parse(p.rows[i],m,p.lineNumbers[i]);}
  catch(const Failure &e){return e.message;}
  return {};
}

Result convert(const Preview &p,const Mapping &m,const QString &root,const std::function<bool(int)> &continueAt){
  using namespace cc_ascii;Result result;
  try{
    const auto check=[&](int percent){if(continueAt&&!continueAt(percent))throw Cancel{};};
    check(0);const QString error=mappingError(p,m);if(!error.isEmpty())throw Failure{error};
    QFile f(p.source);if(!f.open(QIODevice::ReadOnly))throw Failure{cannotRead()};
    const auto unchanged=[&]{const QFileInfo fi(p.source);return fi.size()==p.size&&fi.lastModified().toMSecsSinceEpoch()==p.mtime;};
    if(!unchanged()||QCryptographicHash::hash(f.read(p.prefixBytes),QCryptographicHash::Sha256)!=p.prefixSha)throw Failure{changed()};
    qint64 count=0,valid=0,validColors=0;double lo=std::numeric_limits<double>::infinity(),hi=-lo;
    const bool rgb=m.col[Red]>=0,hasI=m.col[Intensity]>=0;
    const auto pass=[&](int phase,auto consume){
      if(!f.seek(0))throw Failure{cannotRead()};QCryptographicHash hash(QCryptographicHash::Sha256);qint64 line=0,records=0;
      while(!f.atEnd()){
        auto data=readLine(f,++line,hash);
        if((line&255)==1)check(phase*50+int(49.*double(f.pos())/std::max<qint64>(1,p.size)));
        if(line<=p.options.skip||line==p.headerLine)continue;
        const auto t=data.trimmed();if(t.isEmpty()||comment(t))continue;
        QStringList fieldsList;if(!fields(data,p.delimiter,fieldsList))throw Failure{invalidLine(line)};
        if(fieldsList.size()!=p.width)throw Failure{widthError(line,int(fieldsList.size()),p.width)};
        consume(parse(fieldsList,m,line));++records;
      }
      if(f.error()!=QFileDevice::NoError)throw Failure{cannotRead()};
      if(!unchanged())throw Failure{changed()};
      return std::pair{records,hash.result()};
    };
    const auto first=pass(0,[&](const Parsed &r){if(r.iValid){++valid;lo=std::min(lo,r.intensity);hi=std::max(hi,r.intensity);}if(rgb&&r.rgbValid)++validColors;});
    count=first.first;if(!count)throw Failure{QCoreApplication::translate("Workbench","没有可导入的点。")};
    check(50);auto stage=std::make_shared<QTemporaryDir>(QDir(root).filePath(QStringLiteral("text-points-XXXXXX")));
    if(!stage->isValid())throw Failure{cannotWrite()};
    const QString path=QDir(stage->path()).filePath(QStringLiteral("points.ply"));QSaveFile out(path);
    if(!out.open(QIODevice::WriteOnly))throw Failure{cannotWrite()};
    QByteArray header="ply\nformat binary_little_endian 1.0\nelement vertex "+QByteArray::number(count)+"\nproperty double x\nproperty double y\nproperty double z\n";
    if(rgb)header+="property uchar red\nproperty uchar green\nproperty uchar blue\nproperty double text_red\nproperty double text_green\nproperty double text_blue\nproperty uchar text_color_valid\n";
    if(hasI)header+="property double intensity\nproperty uchar intensity_valid\nproperty uchar gsw_point_intensity_code\n";
    header+="end_header\n";if(out.write(header)!=header.size())throw Failure{cannotWrite()};
    QByteArray buffer;buffer.reserve(512*1024);const auto flush=[&]{if(out.write(buffer)!=buffer.size())throw Failure{cannotWrite()};buffer.clear();};
    const double cmax=m.color==ColorScale::Byte?255.:m.color==ColorScale::Word?65535.:1.;
    const auto second=pass(1,[&](const Parsed &r){
      for(double v:r.xyz)real64(buffer,v);
      if(rgb){for(double c:r.rgb)buffer.append(char(r.rgbValid?qRound(c/cmax*255.):160));for(double c:r.rgb)real64(buffer,c);buffer.append(char(r.rgbValid));}
      if(hasI){real64(buffer,r.intensity);buffer.append(char(r.iValid));buffer.append(char(r.iValid?intensityCode(r.intensity,lo,hi):0));}
      if(buffer.size()>=512*1024)flush();
    });
    if(first!=second)throw Failure{changed()};flush();check(100);if(!out.commit())throw Failure{cannotWrite()};
    QJsonArray columns;for(int c:m.col)columns.append(c);
    QJsonObject meta{{"schema","gsw.text_points/1"},{"name",QFileInfo(p.source).fileName()},{"pointCount",count},
      {"hasRgb",rgb},{"hasIntensity",hasI},{"validIntensityCount",valid},{"validColorCount",validColors},
      {"delimiter",sepName(p.delimiter)},{"columnsZeroBased",columns},{"headerLine",p.headerLine},
      {"skippedLines",p.options.skip},{"rgbMaximum",cmax},{"sourceSha256",QString::fromLatin1(first.second.toHex())}};
    if(valid)meta.insert("intensityRange",QJsonArray{lo,hi});
    result.metadata=meta;result.path=path;result.stage=std::move(stage);
  }catch(const Cancel &){result.cancelled=true;}catch(const Failure &e){result.error=e.message;}
   catch(const std::bad_alloc &){result.error=QCoreApplication::translate("Workbench","可用内存不足，未导入文本点云。");}
  return result;
}
} // namespace gsw::textpoints
