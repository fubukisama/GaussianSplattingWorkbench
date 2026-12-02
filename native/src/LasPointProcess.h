#pragma once
#include "LasPointIO.h"
namespace gsw::lidar {
// The public desktop never loads untrusted compressed input into its own process.
ImportResult importIsolated(const QString &source,const QString &root,const QString &language,const Progress &);
Result exportIsolatedSnapshot(const QString &ply,const QJsonObject &meta,const QString &dest,bool compressed,
                              const QBitArray &deleted,const QString &language,const Progress &);
int workerMain(const QString &transactionDirectory);
}
