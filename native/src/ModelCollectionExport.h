#pragma once

#include "ModelExport.h"

namespace gsw {

// Immutable UI-thread snapshots of full sources; no GPU buffers or active
// viewport switches are needed on the export thread.
struct ModelCollectionLayer {
  QString id;
  ModelExportOptions model;
  bool visible = true;
  bool ready = false;
  qint64 loadedSize = -1;
  qint64 loadedModifiedMs = -1;
};

struct ModelCollectionRequest {
  QString directory;
  QString scope; // selected | visible
  QString referenceId;
  SceneCoordinateInfo reference;
  QList<ModelCollectionLayer> layers; // requested layers in project order
  QString recoveryPythonPath;
  QString recoveryRepositoryRoot;
  std::function<bool(int)> progress;
};

[[nodiscard]] ModelExportResult exportModelCollection(const ModelCollectionRequest &request);
} // namespace gsw
