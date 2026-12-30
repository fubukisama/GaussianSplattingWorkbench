#include "SourceCropPartition.h"
#include <QCoreApplication>
#include <QFileInfo>
#include <algorithm>
#include <cmath>

namespace gsw::crop {
QString invalid(){return QCoreApplication::translate("Workbench","裁剪范围或分块数无效。每个轴的范围须有序，总分块数不能超过 4096。");}
QString io(){return QCoreApplication::translate("Workbench","无法完整读写裁剪数据，请检查磁盘空间和目标路径。");}
QString unsuitable(){return QCoreApplication::translate("Workbench","此操作仅支持普通标量点云；不会丢弃网格、高斯或未支持的源数据。");}
QString changed(){return QCoreApplication::translate("Workbench","原始点云或删除记录不一致，未提交裁剪结果。");}
void require(bool b,const QString &s){if(!b)throw Error{s};}
void poll(const Progress &p,int x){if(p&&p(std::clamp(x,0,100)))throw Cancel{};}
namespace {
QString maskReadError(){return QCoreApplication::translate("Workbench","无法完整读取删除掩码。请检查删除记录是否存在且可读后重试。");}
// Rounding j/n before interpolation can move an exactly representable plane
// (e.g. 7 in [0,100] or 0 in [-2,3]) across a source point. Use integer
// weights and compensate the product, sum and division errors. Scaling both
// ends by the same power of two also handles opposite, near-limit bounds.
double plane(double a,double b,int j,int n){
  int exponent=0;
  std::frexp(std::max(std::abs(a),std::abs(b)),&exponent);
  a=std::scalbn(a,-exponent);b=std::scalbn(b,-exponent);
  const double u=n-j,v=j;
  const double left=a*u,right=b*v,sum=left+right;
  const double z=sum-left;
  const double sumError=(left-(sum-z))+(right-z);
  const double error=sumError+(std::fma(a,u,-left)+std::fma(b,v,-right));
  const double q=sum/n;
  return std::scalbn(q+(std::fma(-q,double(n),sum)+error)/n,exponent);
}
}
bool Partition::valid(const Region &r){
  int product=1;
  for(int k=0;k<3;++k){
    const double a=r.low[k],b=r.high[k];const int n=r.grid[k];
    if(!std::isfinite(a)||!std::isfinite(b)||a>b||n<1||n>MaxCells/product||(r.outside&&n!=1))return false;
    product*=n;double prev=a;
    for(int j=1;j<n;++j){const double p=plane(a,b,j,n);if(!(p>prev&&p<b))return false;prev=p;}
  }
  return true;
}
Partition::Partition(const Request &r,const QDir &work,const QString &maskFile):mRegion(r.region),mPrepareLayers(r.prepareLayers),mWork(work),
 mMask(maskFile),mMaskBits(r.maskBits){
  require(valid(r.region),invalid());
  for(int k=0;k<3;++k)for(int j=1;j<mRegion.grid[k];++j)
    mPlanes[k].append(plane(mRegion.low[k],mRegion.high[k],j,mRegion.grid[k]));
}
void Partition::begin(qint64 n){
  require(n>0&&mExpected==0,changed());
  if(mMaskBits&&mMaskBits!=n)
    throw Error{QCoreApplication::translate("Workbench","删除掩码记录了 %1 个点，源点云声明了 %2 个点。请核对源文件与删除记录是否配套。").arg(mMaskBits).arg(n)};
  mExpected=n;
  if(mMaskBits){
    const QFileInfo f(mMask);
    if(!f.isFile()||f.isSymLink()||f.isJunction()||!mMask.open(QIODevice::ReadOnly))
      throw Error{maskReadError()};
    if(mMask.size()!=(n/8+(n%8!=0)))
      throw Error{QCoreApplication::translate("Workbench","删除掩码的字节数与 %1 个源点不符。请检查删除记录是否完整。").arg(n)};
  }
}
QString Partition::spool(int k)const{return mWork.filePath(QStringLiteral("cell-%1.rows").arg(k));}
QString Partition::stem(int k)const{
  if(mRegion.grid==std::array<int,3>{1,1,1})return QStringLiteral("crop");
  int x=k%mRegion.grid[0];k/=mRegion.grid[0];const int y=k%mRegion.grid[1],z=k/mRegion.grid[1];
  return QStringLiteral("tile_%1_%2_%3").arg(x).arg(y).arg(z);
}
void Partition::append(qint64 i,const Point &v,QByteArrayView row,const Measurements &m,const Point *asciiPosition){
  if(i!=mRead||i>=mExpected)throw Error{changed()};
  // Report the source ordinal before applying either the deletion mask or the box.
  if(!std::all_of(v.begin(),v.end(),[](double x){return std::isfinite(x);}))
    throw Error{QCoreApplication::translate("Workbench","第 %1 个源点的 XYZ 坐标含非有限值（NaN 或无穷大），未生成裁剪结果。请备份原件，在副本中仅保留坐标均为有限值的点后重试。").arg(i+1)};
  ++mRead;
  if(mMaskBits){
    constexpr qint64 page=65536;
    if(i%(8*page)==0){const auto n=std::min<qint64>(page,mMask.size()-mMask.pos());mMaskPage=mMask.read(n);if(mMaskPage.size()!=n)throw Error{maskReadError()};}
    if(quint8(mMaskPage[(i/8)%page])&(1u<<(i%8)))return;
  }
  const bool inside=cc_crop::contains(mRegion.low,mRegion.high,v);
  if(inside==mRegion.outside)return;
  int key=0;
  if(inside){for(int k=2;k>=0;--k){const auto &planes=mPlanes[k];
    key=key*mRegion.grid[k]+int(std::upper_bound(planes.cbegin(),planes.cend(),v[k])-planes.cbegin());}}
  if(row.size()<=0||row.size()>BufferBudget)throw Error{unsuitable()};
  if(mBytes>BufferBudget-row.size())flush();
  auto &b=mBuckets[key];++b.count;++mWritten;b.payloadBytes+=row.size();
  if(mPrepareLayers){
    const auto &p=asciiPosition?*asciiPosition:v;
    if(b.count==1)b.first=b.low=b.high=p;
    else for(int k=0;k<3;++k){b.low[k]=std::min(b.low[k],p[k]);b.high[k]=std::max(b.high[k],p[k]);}
  }
  if(m.intensityValid){if(!b.validIntensity)b.minIntensity=b.maxIntensity=m.intensity;
    else{b.minIntensity=std::min(b.minIntensity,m.intensity);b.maxIntensity=std::max(b.maxIntensity,m.intensity);}++b.validIntensity;}
  if(m.colorValid)++b.validColor;
  mBuffer[key].append(row.data(),row.size());mBytes+=row.size();mPeak=std::max(mPeak,mBytes);
}
void Partition::flush(){
  for(auto it=mBuffer.cbegin();it!=mBuffer.cend();++it){QFile f(spool(it.key()));
    require(f.open(QIODevice::WriteOnly|QIODevice::Append)&&f.write(it.value())==it.value().size()&&f.flush(),io());}
  mBuffer.clear();mBytes=0;
}
void Partition::finish(){
  require(mRead==mExpected&&mExpected>0,changed());
  require(mWritten>0,QCoreApplication::translate("Workbench","没有符合裁剪条件的原始点，未创建结果。"));
  flush();mMask.close();
}
}
