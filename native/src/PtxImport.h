#pragma once
#include <QJsonObject>
#include <QList>
#include <QTemporaryDir>
#include <functional>
#include <memory>

namespace gsw::ptx {
struct Layer {
  QString path;
  QJsonObject metadata;
};
struct Result {
  QList<Layer> layers;
  std::shared_ptr<QTemporaryDir> stage;
  QString error;
  bool cancelled = false;
};

// Caller must have selected Leica Cyclone ASCII conventions. There is no unit
// tag or reliable dialect signature in PTX. False from continueAt cancels.
[[nodiscard]] Result readCyclone(const QString &source, const QString &workspaceRoot,
                                 const std::function<bool(int)> &continueAt = {});
} // namespace gsw::ptx
