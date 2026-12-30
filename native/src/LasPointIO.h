#pragma once
#include <QBitArray>
#include <QJsonObject>
#include <QTemporaryDir>
#include <array>
#include <functional>
#include <memory>

namespace gsw::lidar {
using Progress = std::function<bool(int)>; // true requests cancellation
struct Result {
  bool ok=false, cancelled=false;
  QString error;
};
struct ImportResult : Result {
  std::shared_ptr<QTemporaryDir> stage;
  QString path;
  QJsonObject metadata;
};
struct Point {
  std::array<double,3> xyz{};
  std::array<quint16,4> rgbNir{};
  quint16 intensity=0, source=0;
  quint8 classification=0, returnNumber=1, returnCount=1, user=0, flags=0, channel=0, scanDirection=0, edge=0;
  qint16 angle=0;
  double gps=0;
};
using Sink=std::function<void(const Point&)>;
using Stream=std::function<bool(const Sink&, QString&)>;
ImportResult importCloud(const QString &source,const QString &projectRoot,const Progress &progress={});
Result exportSnapshot(const QString &workPly,const QJsonObject &metadata,const QString &dest,bool compressed,
                      const QBitArray &deleted,const Progress &progress={});
// For the private transaction only. The parent still publishes with QSaveFile.
Result stageSnapshot(const QString &workPly,const QJsonObject &metadata,const QString &transactionDirectory,
                     bool compressed,const QBitArray &deleted,const Progress &progress);
Result exportNew(const QString &source,const QString &dest,bool compressed,int format,const QString &crs,
                 const Stream &stream,const Progress &progress={});
QString companion(const QString &workPly);
} // namespace gsw::lidar
