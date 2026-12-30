#pragma once

#include "ModelExport.h"

namespace gsw {
[[nodiscard]] ModelExportResult exportGaussianGlb(const ModelExportOptions &options, double metres,
                                                   const std::function<bool()> &beginCommit = {});
// Deliberately scoped to the documented, uncompressed single-primitive profile.
// Refuse unsupported data before a project adopts the decoded working copy.
[[nodiscard]] ModelExportResult importGaussianGlbToPly(const QString &source, const QString &destination,
    const std::function<bool(int)> &cancelled = {});
}
