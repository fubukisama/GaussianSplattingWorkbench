#pragma once
#include <QString>
#include <functional>

class QWidget;
class QJsonObject;

namespace gsw {
class WorkspaceDocument;
QString chooseModelFile(QWidget *parent,const QString &root);
QString ptxStationSummary(const QJsonObject &metadata);

enum class PtxAdoption { Cancel, KeepActive, Activate };
struct PtxImportStatus {
  qsizetype stations=0;
  QString error;
};
[[nodiscard]] PtxImportStatus importCyclonePtx(QWidget *parent,WorkspaceDocument &document,
                                               const QString &path,bool append,
                                               const std::function<PtxAdoption()> &authorize);
} // namespace gsw
