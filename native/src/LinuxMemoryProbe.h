#pragma once

#include "SystemResourceProbe.h"

#include <QByteArray>

namespace gsw::detail {

// Internal Linux parser. Only the kernel supplies these records in production.
// Memory controller files are read below the matching mount in mountinfo.
[[nodiscard]] SystemResourceSnapshot linuxMemory(
    const QByteArray &meminfo, const QByteArray &overcommitMode,
    const QByteArray &membership, const QByteArray &mountinfo);

} // namespace gsw::detail
