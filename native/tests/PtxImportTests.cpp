#include "PtxImport.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QtEndian>
#include <bit>
#include <cstdio>
#include <stdexcept>

namespace {
using namespace gsw;
void check(bool ok,const char *what) {
  if (!ok) throw std::runtime_error(what);
}
void put(const QString &path,const QByteArray &bytes) {
  QFile file(path);
  check(file.open(QIODevice::WriteOnly|QIODevice::Truncate) && file.write(bytes)==bytes.size() && file.flush(),"fixture");
}
QByteArray read(const QString &path) {
  QFile file(path);
  check(file.open(QIODevice::ReadOnly),"read");
  return file.readAll();
}
QByteArray records(const QString &path) {
  const auto file=read(path);
  check(file.contains("comment unit m\n") && file.contains("comment gsw_ptx_source ") &&
        file.contains("property uint ptx_cell\nend_header\n"),"point header");
  return file.mid(file.indexOf("end_header\n")+11);
}
double scalar(const QByteArray &b,int i) {
  return std::bit_cast<double>(qFromLittleEndian<quint64>(b.constData()+i));
}
void test() {
  QTemporaryDir work;
  check(work.isValid(),"temporary directory");
  const QString path=work.filePath("two.PTX");
  const auto staged=[&]{
    return QDir(work.path()).entryList({QStringLiteral("ptx-stations-*")},QDir::Dirs|QDir::NoDotAndDotDot);
  };
  const QByteArray pose="2\n1\n10 20 30\n0 -1 0\n1 0 0\n0 0 1\n";
  const QByteArray unit="1 0 0 0\n0 1 0 0\n0 0 1 0\n0 0 0 1\n";
  const QByteArray turn="0 1 0 0\n-1 0 0 0\n0 0 1 0\n10 20 30 1\n";
  const QByteArray first=pose+unit+"1 2 3 0 0 0 0\n2 0 1 1 0 1 255\n";
  const QByteArray second=pose+turn+"0 0 0 1\n1 2 3 .125\n";
  const auto both=first+second;
  put(path,both);
  {
    int last=-1;
    auto res=ptx::readCyclone(path,work.path(),[&](int i) { check(i>=last && i<=100,"progress");last=i;return true; });
    check(res.stage && res.error.isEmpty() && !res.cancelled && res.layers.size()==2 && last==100,"two scans");
    const auto a=res.layers.at(0), b=res.layers.at(1);
    check(a.path!=b.path && a.metadata["name"]!=b.metadata["name"] && b.metadata["pointCount"]==1,"separate stations");
    const auto source=a.metadata["ptxSource"].toObject();
    check(source["columns"]==2 && source["rows"]==1 && source["scannerPosition"].toArray()==QJsonArray{10,20,30} &&
          source["sourceSha256"].toString().toLatin1()==QCryptographicHash::hash(both,QCryptographicHash::Sha256).toHex(),"source");
    const auto x=records(a.path), y=records(b.path);
    check(x.size()==180 && y.size()==62,"row sizes");
    check(scalar(x,0)==1 && scalar(x,8)==2 && scalar(x,16)==3,"pose is not the point matrix");
    check(scalar(y,0)==8 && scalar(y,8)==21 && scalar(y,16)==33 && scalar(y,24)==.125 &&
          qFromLittleEndian<quint32>(y.constData()+58)==1,"row-vector rotation and translation");
    check(a.metadata["validColorCount"]==1 && a.metadata["validIntensityCount"]==2 &&
          scalar(x,27)==0 && scalar(x,35)==0 && scalar(x,43)==0 && x[51]==0 &&
          scalar(x,52)==0 && x[60]==1 && x[61]==1 && x[90+51]==1 && quint8(x[90+26])==255,"color and valid intensity zero");
  }
  check(staged().isEmpty(),"unadopted cleanup");
  for (int stop:{0,1,50,55,100}) {
    auto r=ptx::readCyclone(path,work.path(),[&](int n){return n<stop;});
    check(r.cancelled && !r.stage && r.layers.isEmpty() && r.error.isEmpty() && staged().isEmpty(),"cancel");
  }
  check(read(path)==both,"original bytes");
  const auto raw=pose+unit;
  const auto row=QByteArray("1 2 3 1\n");
  const QList<QByteArray> invalid{
    {}, "0\n3\n","-2\n-1\n","1.0\n1\n","2147483647\n2147483647\n","9223372036854775808\n1\n",
    "2 1\n1\n",raw,raw+row,raw+row+row+row,raw+row+"0 0 0 1 0 0 0\n",
    both+"garbage\n",first+second.left(second.size()-6),first+raw+"0 0 0 1\n0 0 0 0\n",
    QByteArray(first).replace("0 -1 0\n","0 0 0\n"),QByteArray(first).replace("1 0 0 0\n","1 0 0 2\n"),
    QByteArray(second).replace("10 20 30 1","10 20 30 0"),QByteArray(first).replace("1 0 0 0\n","2 0 0 0\n"),
    QByteArray(first).replace("1 0 0 0\n","-1 0 0 0\n"),QByteArray(first).replace("1 0 0 0\n","1 0 1 0\n"),
    raw+row+"1 nan 3 .5\n",raw+row+"inf 2 3 1\n",raw+row+"1 2 3 nan\n",raw+row+"1 2 3 1.001\n",
    raw+row+"0 0 0 -0.2\n",raw+row+"1 2 3 1a\n",raw+row+"1 2 3\n",raw+row+"1,2,3,.5\n",
    raw+row+"1 2 3 0 0\n",raw+row+"1 2 3 1 0 0\n",raw+row+"1 2 3 .2 0 0 1 1\n",
    raw+row+"1e99 2 3 1\n",raw+row+"1e-400 2 3 1\n",raw+row+"+-1 2 3 1\n",
    pose+turn+row+"0 -1000000000 1 .2\n",raw+row+QByteArray(4100,' ')+row,
    raw+row+"1 2 3 1"+QByteArray(1,0)+"\n",raw+row+QByteArray(1,char(255))+row,
    QByteArray(first).replace("1 255","1 256"),QByteArray(first).replace("1 255","1 0.5"),
    QByteArray(first).replace("1 255","1 -1"),QByteArray(first).replace("1 255","1 1.0"),
    QByteArray(first).replace("1 255","1 5 6"),QByteArray(first).repeated(4097)
  };
  for (qsizetype i=0;i<invalid.size();++i) {
    put(path,invalid.at(i));
    const auto r=ptx::readCyclone(path,work.path());
    if (r.error.isEmpty()) std::fprintf(stderr,"unexpected acceptance at %lld\n",static_cast<long long>(i));
    check(!r.stage && r.layers.isEmpty() && !r.cancelled && !r.error.isEmpty() && staged().isEmpty(),"invalid input");
  }
  // Same byte length and restored timestamp. Check the independent byte hash.
  put(path,both);
  bool modified=false;
  const auto originalTime=QFileInfo(path).lastModified();
  const auto changed=ptx::readCyclone(path,work.path(),[&](int n) {
    if (n==50 && !modified) {
      modified=true;
      put(path,QByteArray(both).replace(".125",".625"));
      QFile f(path);
      check(f.open(QIODevice::ReadWrite) && f.setFileTime(originalTime,QFileDevice::FileModificationTime),"reset fixture mtime");
    }
    return true;
  });
  check(modified && !changed.stage && !changed.error.isEmpty() && changed.layers.isEmpty() && staged().isEmpty(),"changed source");
  put(path,QByteArray(raw+row+"\t+1e2\t0 -2 +.5").replace("\n","\r\n"));
  const auto retry=ptx::readCyclone(path,work.path());
  check(retry.stage && retry.layers.size()==1 && scalar(records(retry.layers.first().path),62)==100,"CRLF retry");
  std::printf("PASS Cyclone PTX: identity, row matrix, holes, color, zero intensity, %lld malformed inputs, five cancellations, mutation, retry\n",
              static_cast<long long>(invalid.size()));
}
} // namespace
int main(int argc,char **argv) {
  QCoreApplication app(argc,argv);
  try { test();return 0; }
  catch (const std::exception &e) { std::fprintf(stderr,"FAIL %s\n",e.what());return 1; }
}
