#pragma once
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QTemporaryDir>
#include <functional>
#include <memory>

namespace gsw {
struct E57Layer {
  QString path;
  QJsonObject station;
  QString plySha256; // Entire working PLY emitted by this import, including the header.
};
struct E57ImportResult {
  QList<E57Layer> layers;
  std::shared_ptr<QTemporaryDir> stage;
  QString error;
  bool cancelled=false;
};
// Only this new private directory is written. Until the whole result is
// adopted, destruction (including on cancellation) removes it automatically.
E57ImportResult readE57Stations(const QString &path,const QString &workspaceRoot,
                               const std::function<bool(int)> &continueAt={});
} // namespace gsw
