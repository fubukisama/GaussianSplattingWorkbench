#pragma once
#include "SourceCloudCrop.h"
#include "../third_party/cloudcompare-crop/ClosedBox.h"
#include <QByteArrayView>
#include <QFile>
#include <QMap>
#include <QTemporaryDir>
#include <QVector>
#include <memory>

namespace gsw::crop {
struct Error {QString text;};
struct Cancel {};
QString invalid();
QString io();
QString unsuitable();
QString changed();
void require(bool,const QString &);
void poll(const Progress &,int);
std::unique_ptr<QTemporaryDir> scratchFor(const QDir &);
struct Measurements {
  double intensity=0; bool intensityValid=false,colorValid=false;
};
struct Bucket {
  qint64 count=0,validIntensity=0,validColor=0,payloadBytes=0;
  double minIntensity=0,maxIntensity=0;
  Point first{},low{},high{}; // retained source rows, private layer placement only
};
class Partition {
public:
  static constexpr int MaxCells=4096;
  static constexpr qsizetype BufferBudget=4*1024*1024;
  Partition(const Request &,const QDir &privateSpool,const QString &maskFile);
  void begin(qint64 sourceCount);
  void append(qint64 sourceIndex,const Point &,QByteArrayView row,const Measurements &m={},
              const Point *asciiPosition=nullptr);
  void finish();
  QString spool(int key) const;
  QString stem(int key) const;
  const QMap<int,Bucket> &buckets() const {return mBuckets;}
  qint64 readCount() const{return mRead;}
  qint64 writtenCount() const{return mWritten;}
  qsizetype peakDataBytes() const{return mPeak;}
  QByteArray sourceDigest;
  static bool valid(const Region &);
private:
  void flush();
  Region mRegion;
  bool mPrepareLayers=false;
  QDir mWork;
  std::array<QVector<double>,3> mPlanes;
  QFile mMask;
  qint64 mMaskBits=0,mExpected=0,mRead=0,mWritten=0;
  QByteArray mMaskPage;
  QMap<int,QByteArray> mBuffer;
  QMap<int,Bucket> mBuckets;
  qsizetype mBytes=0,mPeak=0;
};
// These functions operate only in a private transaction, and throw Error/Cancel on failure.
void cropPly(const Request &,const QDir &out,Partition &,const Progress &);
void cropLas(const Request &,const QDir &out,Partition &,const Progress &,QString &suffix);
}
