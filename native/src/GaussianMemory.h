#pragma once

#include <QtGlobal>
#include <limits>

namespace gsw {

// Last glBufferData size requested for each store, not a driver measurement.
// Clear is deferred. An upload can replace just one store (e.g. camera motion).
struct GaussianBufferBytes {
  qint64 attributes = 0;
  qint64 order = 0;
  qint64 sh = 0;
};

// Read only. Never debit the mesh controller or subtract from a live probe.
struct GaussianMemory {
  qint64 layers3D = 0, layers2D = 0, hidden = 0;
  qint64 indexed = 0, compatible = 0, shReady = 0;
  qint64 source = 0, preview = 0, retained = 0, shRecords = 0;
  qint64 ledgerRam = 0, ledgerPointGpu = 0;
  qint64 vertexRam = 0, sortRam = 0, extraRam = 0, largestPacking = 0;
  qint64 requestedGpu = 0, targetGpu = 0;
  qint64 pendingGpu = 0, pendingPointGpu = 0;
  GaussianBufferBytes target;
  bool overflow = false;

  void add(qint64 &to, qint64 count, qint64 stride = 1) {
    constexpr auto limit = std::numeric_limits<qint64>::max();
    if (count < 0 || stride <= 0 || count > (limit - to) / stride) {
      overflow = true;
      to = limit;
    } else {
      to += count * stride;
    }
  }

  template<class Vector>
  void capacity(qint64 &to, const Vector &v) {
    add(to, v.capacity(), sizeof(typename Vector::value_type));
  }
};

} // namespace gsw
