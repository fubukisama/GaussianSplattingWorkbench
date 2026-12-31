#include "ModelCollectionExport.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QTemporaryDir>
#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <io.h>
#elif defined(Q_OS_UNIX)
#include <sys/stat.h>
#endif

namespace gsw {
namespace {
// Another file can take the same path with identical size and modification time.
// Probe the target, not the link, without reading data or retaining handles.
using FileIdentity = std::pair<quint64, quint64>;
std::optional<FileIdentity> fileIdentity(const QString &path) {
#ifdef Q_OS_WIN
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) return {};
  const int descriptor = file.handle();
  if (descriptor < 0) return {};
  const auto handle = reinterpret_cast<HANDLE>(_get_osfhandle(descriptor));
  BY_HANDLE_FILE_INFORMATION info{};
  if (handle == INVALID_HANDLE_VALUE || !GetFileInformationByHandle(handle, &info)) return {};
  return FileIdentity{info.dwVolumeSerialNumber, (quint64(info.nFileIndexHigh) << 32) | info.nFileIndexLow};
#elif defined(Q_OS_UNIX)
  struct stat info{};
  if (::stat(QFile::encodeName(path).constData(), &info) != 0) return {};
  return FileIdentity{quint64(info.st_dev), quint64(info.st_ino)};
#else
  Q_UNUSED(path);
  return {};
#endif
}

struct SourceRevision {
  qint64 size;
  QDateTime modified;
  std::optional<FileIdentity> identity;
  QByteArray cameraRecordSha256; // Empty only for the unrecorded export path.

  bool cameraRecordMatches(const QString &sourcePath) const {
    const QFileInfo record(cameraScaleMetadataPath(sourcePath));
    if (record.isSymLink() || record.isJunction()) return false;
    if (cameraRecordSha256.isEmpty()) return !record.exists();
    QFile file(record.filePath());
    if (!record.isFile() || !file.open(QIODevice::ReadOnly)) return false;
    // Match readCameraScaleSidecar's limit; never rescan the model or chase a growing file.
    qint64 remaining = file.size();
    if (remaining <= 0 || remaining > 64LL * 1024 * 1024) return false;
    QCryptographicHash digest(QCryptographicHash::Sha256);
    while (remaining > 0) {
      const auto chunk = file.read(std::min<qint64>(remaining, 256 * 1024));
      if (chunk.isEmpty()) return false;
      digest.addData(chunk);
      remaining -= chunk.size();
    }
    return file.read(1).isEmpty() && file.error() == QFileDevice::NoError &&
           digest.result().toHex() == cameraRecordSha256;
  }

  bool matches(const QFileInfo &now) const {
    // Losing a known ID is not a match. On filesystems without IDs at
    // either end, retain the existing size and timestamp checks.
    return now.isFile() && now.size() == size && now.lastModified() == modified &&
           fileIdentity(now.filePath()) == identity;
  }
};

QString layerFileName(const QString &name, qsizetype index,ModelExportFormat format) {
  auto chars=QFileInfo(name).completeBaseName().toUcs4();
  if(chars.size()>64)chars.resize(64);
  QString stem=QString::fromUcs4(chars.constData(),chars.size());
  stem.replace(QRegularExpression(QStringLiteral(R"re([<>:"/\\|?*\x00-\x1f])re")),QStringLiteral("_"));
  while(stem.endsWith('.')||stem.endsWith(' '))stem.chop(1);
  // A numeric prefix also avoids Windows device names and case-insensitive collisions.
  return QStringLiteral("%1-%2.%3").arg(index+1,3,10,QChar('0'))
      .arg(stem.isEmpty()?QStringLiteral("model"):stem,modelExportSuffix(format));
}
bool physicalUnit(const QString &unit) {
  return unit==QStringLiteral("m")||unit==QStringLiteral("cm")||unit==QStringLiteral("mm");
}
bool edited(const ModelExportOptions &o) {
  return !o.transform.translation.isNull() || !o.transform.rotation.vector().isNull() ||
         o.transform.scale != QVector3D(1,1,1);
}
}

ModelExportResult exportModelCollection(const ModelCollectionRequest &r) {
  const auto fail=[](const QString &msg){ModelExportResult out;out.error=msg;return out;};
  const auto aborted=[](){ModelExportResult out;out.cancelled=true;return out;};
  const auto memberFailure=[&](const QString &name,const QString &msg){
    return fail(QCoreApplication::translate("Workbench","未导出模型集合。%1：%2").arg(name,msg));
  };
  const auto frameError=[](){return QCoreApplication::translate("Workbench",
      "不能将该模型和相机记录可靠地写入共同场景坐标。请先统一坐标框架，或单独导出。");};
  const bool glb=r.format==ModelExportFormat::Glb;
  if(!glb && r.format!=ModelExportFormat::Ply)
    return fail(QCoreApplication::translate("Workbench","批量导出仅支持 PLY 或 GLB。"));
  // Never validate, read or export a hidden layer for the visible-only scope.
  // Explicit selection is different: a selected hidden layer is intentional.
  auto layers=r.layers;
  if(r.scope==QStringLiteral("visible"))layers.removeIf([](const ModelCollectionLayer &l){return !l.visible;});
  if(layers.isEmpty() || (r.scope!=QStringLiteral("selected")&&r.scope!=QStringLiteral("visible")))
    return fail(QCoreApplication::translate("Workbench","所选导出范围内没有模型。"));
  if(!r.reference.valid || !std::isfinite(r.reference.displayScale) || r.reference.displayScale<=0 ||
      !r.reference.validationError.isEmpty())return fail(frameError());
  const QFileInfo target(r.directory);
  QDir parent=target.absoluteDir();
  if(r.directory.trimmed().isEmpty() || !target.isAbsolute() || target.fileName().isEmpty() ||
     target.fileName()==QStringLiteral(".") || target.fileName()==QStringLiteral("..") ||
     !parent.exists() || target.exists() || target.isSymLink() || target.isJunction())
    return fail(QCoreApplication::translate("Workbench","请选择已有父目录中的新目录；不会覆盖或合并已有文件夹。"));
  if(r.progress&&r.progress(0))return aborted();

  QSet<QString> ids;
  QList<SourceRevision> sourceRevisions;
  const auto metres=sceneMetresPerCoordinate(r.reference);
  const auto metricError=[](){return QCoreApplication::translate("Workbench",
      "批量 GLB 需要场景参考和每个模型都具有可追溯的尺度。请先标定尺度，或改用 PLY。");};
  if(glb && !metres)return fail(metricError());
  bool calibrated=metres.has_value();
  for(const auto &layer:layers) {
    const auto &o=layer.model;const QFileInfo source(o.sourcePath);
    if(!layer.ready||layer.id.isEmpty()||ids.contains(layer.id)||!source.isFile()||
       !o.coordinates.valid||!o.coordinates.validationError.isEmpty()||!o.transform.isValid()||
       !o.pivot.isFinite()||!(o.sceneUnitScale>0)||!std::isfinite(o.sceneUnitScale))
      return memberFailure(source.fileName(),QCoreApplication::translate("Workbench",
          "完整模型尚未就绪或其坐标无效；没有跳过该对象。"));
    ids.insert(layer.id);
    if((layer.loadedSize>=0&&source.size()!=layer.loadedSize) ||
       (layer.loadedModifiedMs>=0&&source.lastModified().toMSecsSinceEpoch()!=layer.loadedModifiedMs))
      return memberFailure(source.fileName(),QCoreApplication::translate("Workbench","The source model changed during export. Please try again after processing finishes."));
    sourceRevisions.append({source.size(),source.lastModified(),fileIdentity(source.filePath()),{}});
    const auto mapping=sceneDisplayMapping(o.coordinates,r.reference);
    if(!mapping.valid || (!mapping.verifiedAlignment&&
        !o.coordinates.coordinateReferenceSystem.isEmpty()&&!r.reference.coordinateReferenceSystem.isEmpty()&&
        o.coordinates.coordinateReferenceSystem!=r.reference.coordinateReferenceSystem))
      return memberFailure(source.fileName(),frameError());
    const bool physical=sceneMetresPerCoordinate(o.coordinates).has_value();
    if(glb && !physical)return memberFailure(source.fileName(),metricError());
    calibrated &= physical;
  }
  // Staging is a fresh sibling, so a failed/cancelled member (including its
  // sidecars and images) has never been visible under the requested name.
  QTemporaryDir stage(parent.filePath(QStringLiteral(".gsw-collection-XXXXXX")));
  if(!stage.isValid())return fail(QCoreApplication::translate("Workbench","无法创建模型集合临时目录。"));
  QJsonArray entries;
  for(qsizetype i=0;i<layers.size();++i) {
    const auto &layer=layers[i];auto o=layer.model;const QFileInfo source(o.sourcePath);
    const QString file=layerFileName(source.fileName(),i,r.format);
    const QString finalPath=QDir(stage.path()).filePath(file);
    o.format=r.format;o.applyTransform=true;o.collectionTextures=true;
    const auto mapping=sceneDisplayMapping(o.coordinates,r.reference);
    // Undo the two independent viewport display normalizations. Only the
    // true source-to-reference length ratio belongs in the PLY.
    o.sceneUnitScale=mapping.lengthScale*o.coordinates.displayScale/r.reference.displayScale;
    o.collectionArbitraryUnits=!calibrated || !r.reference.unitDeclared;
    o.sceneUnitDeclared=!o.collectionArbitraryUnits;o.sceneUnit=r.reference.unit;
    o.destinationPath=finalPath;
    const auto progress=[&r,&layers,i](int p){return r.progress && r.progress(static_cast<int>((i*99+std::clamp(p,0,100)*99/100)/layers.size()));};
    if(progress(0))return aborted();
    const QFileInfo record(cameraScaleMetadataPath(o.sourcePath));
    const bool recorded=record.exists()||record.isSymLink();
    const bool recoverThenEncode=recorded&&glb;
    o.progress=[&](int p){return progress(recoverThenEncode?p*60/100:p);};
    std::optional<QTemporaryDir> recovered;
    if(!recorded && (!o.coordinates.provenance.isEmpty() || mapping.verifiedAlignment))
      return memberFailure(source.fileName(),frameError());
    if(recorded) {
      if(recoverThenEncode){
        // Only recorded coordinate chains need a private recovery pass. Its
        // sidecars/textures must never leak into the published GLB collection.
        recovered.emplace(parent.filePath(QStringLiteral(".gsw-collection-frame-XXXXXX")));
        if(!recovered->isValid())return fail(QCoreApplication::translate("Workbench","无法创建模型集合临时目录。"));
        o.format=ModelExportFormat::Ply;
        o.destinationPath=QDir(recovered->path()).filePath(QStringLiteral("frame.ply"));
      }
      const auto capability=cameraScaleRecoveryCapability(o.sourcePath);
      if(!capability.preserve || !capability.validationError.isEmpty())return memberFailure(source.fileName(),frameError());
      const auto &map=mapping;
      o.cameraCoordinateRecovery=QStringLiteral("preserve");o.cameraOutputUnit.clear();
      if(!map.rawFrameIsIdentity()){
        if(map.verifiedAlignment) {
          const auto frame=r.reference.provenance.value(QStringLiteral("coordinate_frame")).toString();
          if(frame!=QStringLiteral("canonical")&&frame!=QStringLiteral("training")&&frame!=QStringLiteral("source"))
            return memberFailure(source.fileName(),frameError());
          o.cameraCoordinateRecovery=frame;
          const auto unit=r.reference.provenance.value(QStringLiteral("coordinate_unit")).toString();
          if(physicalUnit(unit))o.cameraOutputUnit=unit;
        } else if(!o.collectionArbitraryUnits) o.cameraOutputUnit=sceneLengthUnitSymbol(r.reference.unit);
        else return memberFailure(source.fileName(),frameError());
      }
      // The recorded backend performs passive conversion itself and keeps its
      // camera/geometry lineage intact. Never feed it a fabricated CRS/scale.
      o.applyTransform=edited(o);o.recoveryPythonPath=r.recoveryPythonPath;o.recoveryRepositoryRoot=r.recoveryRepositoryRoot;
    } else if(glb) {
      // Without a verified passive frame the viewport's raw mapping is only
      // the source/reference metre ratio. Bake directly into common metres:
      // no per-model normalization, no integer unit guess, no second scale.
      o.sceneUnitScale=*sceneMetresPerCoordinate(o.coordinates);
      o.sceneUnit=SceneLengthUnit::Metres;o.sceneUnitDeclared=true;
    }
    const auto result=exportModelFile(o);
    if(result.cancelled)return aborted();
    if(!result.success)return memberFailure(source.fileName(),result.error);
    if(recorded){
      // Bind to the record actually consumed by recovery, including the private PLY for GLB.
      const auto digest = result.coordinateRecovery.value(QStringLiteral("input_metadata_sha256")).toString().toLatin1();
      if (digest.size() != 64) return memberFailure(source.fileName(), frameError());
      sourceRevisions[i].cameraRecordSha256 = digest;
      const auto meta=parsePlyCoordinateMetadata({},o.destinationPath,false);
      auto output=SceneCoordinateTracker(meta).info();output.valid=true;
      const auto verified=sceneDisplayMapping(output,r.reference);
      if(!meta.validationError.isEmpty()||meta.provenance.isEmpty()||!verified.rawFrameIsIdentity()||
         (sceneDisplayMapping(o.coordinates,r.reference).verifiedAlignment&&!verified.verifiedAlignment))
        return memberFailure(source.fileName(),frameError());
      if(recoverThenEncode){
        const auto physical=sceneMetresPerCoordinate(output);
        if(!physical || std::abs(*physical-*metres)>1e-9*std::max(*physical,*metres))
          return memberFailure(source.fileName(),frameError());
        ModelExportOptions delivery;
        delivery.sourcePath=o.destinationPath;delivery.destinationPath=finalPath;delivery.format=ModelExportFormat::Glb;
        delivery.coordinates=output;delivery.recordedRepresentation=o.recordedRepresentation;delivery.collectionTextures=true;
        // This is only the precision anchor for ordinary mesh/point GLB; the
        // verified PLY already contains the crop, TRS and passive frame mapping.
        delivery.pivot=mapping.mapCoordinate({o.pivot.x+o.transform.translation.x(),
            o.pivot.y+o.transform.translation.y(),o.pivot.z+o.transform.translation.z()});
        delivery.progress=[&](int p){return progress(60+40*p/100);};
        const auto encoded=exportModelFile(delivery);
        if(encoded.cancelled)return aborted();
        if(!encoded.success)return memberFailure(source.fileName(),encoded.error);
      }
    }
    entries.append(QJsonObject{{"id",layer.id},{"name",source.fileName()},{"file",file},
        {"visible",layer.visible},{"representation",o.recordedRepresentation}});
  }
  QJsonObject manifest{{"schema","gsw.model_collection/1"},{"scope",r.scope},{"referenceId",r.referenceId},
      {"coordinateSpace","scene"},{"unit",calibrated&&r.reference.unitDeclared?sceneLengthUnitSymbol(r.reference.unit):QStringLiteral("u")},
      {"objects",entries}};
  if(glb){
    manifest["format"]="glb";manifest["unit"]="m";manifest["upAxis"]="Y";
    manifest["metresPerCoordinate"]=1.;manifest["referenceMetresPerCoordinate"]=*metres;
  }else if(calibrated)manifest.insert(QStringLiteral("metresPerCoordinate"),*metres);
  const auto bytes=QJsonDocument(manifest).toJson(QJsonDocument::Indented);
  QSaveFile f(QDir(stage.path()).filePath(QStringLiteral("scene.json")));
  if(!f.open(QIODevice::WriteOnly)||f.write(bytes)!=bytes.size()||!f.commit())
    return fail(QCoreApplication::translate("Workbench","无法写入模型集合清单。"));
  if(r.progress&&r.progress(99))return aborted();
  // Recheck every companion (including absence) before the final, cheap model ID checks.
  for (qsizetype i = 0; i < layers.size(); ++i) {
    const auto &path = layers[i].model.sourcePath;
    if (!sourceRevisions[i].cameraRecordMatches(path))
      return memberFailure(QFileInfo(path).fileName(), QCoreApplication::translate("Workbench",
          "The source model changed during export. Please try again after processing finishes."));
  }
  // Manifest I/O and the last progress callback can outlive the source
  // revision used to build a member. Check after both, just before publication.
  for(qsizetype i=0;i<layers.size();++i) {
    const QFileInfo now(layers[i].model.sourcePath);
    if(!sourceRevisions[i].matches(now))
      return memberFailure(now.fileName(),QCoreApplication::translate("Workbench","The source model changed during export. Please try again after processing finishes."));
  }
  const QFileInfo fresh(target.absoluteFilePath());
  if(fresh.exists()||fresh.isSymLink()||fresh.isJunction()||!parent.rename(QFileInfo(stage.path()).fileName(),target.fileName()))
    return fail(QCoreApplication::translate("Workbench","无法发布模型集合；目标目录必须是新目录。"));
  stage.setAutoRemove(false);
  ModelExportResult result;result.success=true;return result;
}
} // namespace gsw
