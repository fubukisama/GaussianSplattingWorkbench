#pragma once
#include <QBitArray>
#include <QDir>
#include <QJsonObject>
#include <QStringList>
#include <array>
#include <functional>

namespace gsw::crop {
using Point = std::array<double,3>;
using Progress = std::function<bool(int)>; // true cancels, 0..100
struct Region { Point low{},high{}; std::array<int,3> grid{1,1,1}; bool outside=false; };
struct Request {
  QString source; // authoritative PLY, or raw LAS/LAZ for the CLI
  QJsonObject survey; // imported LAS: verified work PLY + matching original snapshot
  QString editSourceSha256;
  qint64 loadedBytes=-1,loadedModifiedMs=-1;
  Region region;
  qint64 maskBits=0; // sequential mask.bits in the private transaction, not LOD indices
  QString ownedSpool; // created and retained by the parent until its worker exits
  bool prepareLayers=false;
};
struct Result {
  bool ok=false,cancelled=false;
  QString error;
  QJsonObject manifest;
};
// All writes remain inside the caller's fresh private directory. No overwrite.
Result runWorker(const Request &,const QDir &privateDir,const Progress &);
Result runIsolated(const Request &,const QBitArray &deleted,const QDir &privateDir,const QString &language,const Progress &);
int workerMain(const QString &transaction);
int commandLine(const QStringList &arguments);
bool publishDirectory(const QDir &privateDir,const QString &newDirectory);
}
