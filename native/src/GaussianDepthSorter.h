#pragma once

#include "PlyPointCloudLoader.h"
#include "GaussianMemory.h"

namespace gsw {

// Exact back-to-front float-depth ordering, with sourceIndex as the tie-breaker.
// Scratch storage belongs to a scene, not a frame; no quantization or sampling.
class GaussianDepthSorter {
public:
  const QVector<quint32> &sortIndices(const QVector<PointCloudVertex> &vertices, const QVector3D &forward);
  void accountStorage(GaussianMemory &usage, const QVector<quint32> *upload = nullptr) const {
    usage.capacity(usage.sortRam, mOrder);
    usage.capacity(usage.sortRam, mScratch);
    usage.capacity(usage.sortRam, mIndices);
    usage.capacity(usage.sortRam, mGathered);
    if (upload && !mIndices.isSharedWith(*upload)) usage.capacity(usage.sortRam, *upload);
  }
  void sort(QVector<PointCloudVertex> &vertices, const QVector3D &forward);

private:
  struct Entry {
    quint32 key;
    quint32 index;
  };
  QVector<Entry> mOrder;
  QVector<Entry> mScratch;
  QVector<quint32> mIndices;
  QVector<PointCloudVertex> mGathered;
};

} // namespace gsw
