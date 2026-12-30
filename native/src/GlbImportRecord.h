#pragma once

#include <QCoreApplication>
#include <QDir>
#include <QJsonObject>
#include <QObject>
#include <QRegularExpression>
#include <QVariant>

// Optional document annotations. Keep them off SceneObject, which is also
// copied to renderer and export jobs. Only the per-layer record is persisted.
namespace gsw::glbImport {

inline QJsonObject record(const QString &name, const QString &sha) {
  QJsonObject r{{"schema", "gsw.glb_import/1"}, {"sourceName", name},
                {"sourceFormat", "GLB"}, {"workingFormat", "PLY"}, {"originalEmbedded", false}};
  if (!sha.isEmpty()) r.insert("sourceSha256", sha);
  return r;
}

inline QJsonObject validated(const QJsonObject &r) {
  const auto name = r.value("sourceName").toString();
  const auto sha = r.value("sourceSha256").toString();
  static const QRegularExpression invalidName(QStringLiteral("[/\\\\\\p{Cc}\\p{Zl}\\p{Zp}]"));
  static const QRegularExpression digest(QStringLiteral("\\A[0-9a-f]{64}\\z"));
  if (name.size() > 1024 || !name.endsWith(".glb", Qt::CaseInsensitive) ||
      name.contains(invalidName) || (r.contains("sourceSha256") && !digest.match(sha).hasMatch()))
    return {};
  const auto clean = record(name, sha);
  return clean == r ? clean : QJsonObject{};
}

inline constexpr char Layers[] = "gswGlbImportLayers";
inline constexpr char Pending[] = "gswPendingGlbImport";

inline QJsonObject layers(const QObject &doc) {
  return doc.property(Layers).toJsonObject();
}

inline void forget(QObject &doc, const QString &id) {
  auto all = layers(doc);
  if (all.contains(id)) {
    all.remove(id);
    doc.setProperty(Layers, all);
  }
}

// WorkspaceDocument allocates the layer ID during adoption. Bind the record
// before changed() triggers autosave, and only to this newly decoded path.
inline void bind(QObject &doc, const QString &id, const QString &path) {
  const auto pending = doc.property(Pending).toJsonObject();
  if (pending.value("path").toString() != path) return;
  const auto r = validated(pending.value("record").toObject());
  if (r.isEmpty()) return;
  auto all = layers(doc);
  all.insert(id, r);
  doc.setProperty(Layers, all);
}

inline QString description(const QJsonObject &r, const QString &id, const QString &path) {
  const auto digest = r.value("sourceSha256").toString();
  const auto hash = digest.isEmpty() ? QCoreApplication::translate("Workbench", "未记录") : digest;
  return QCoreApplication::translate("Workbench",
      "原始 GLB 未嵌入此图层，请单独保存。未检查外部原件是否可用。\n原文件名 %1\n原件 SHA-256 %2\n图层 ID %3\nPLY 工作副本 %4")
      .arg(r.value("sourceName").toString(), hash, id, QDir::toNativeSeparators(path));
}

} // namespace gsw::glbImport
