#pragma once

#include "SceneCoordinates.h"
#include <QByteArray>
#include <QRegularExpression>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <cmath>

namespace gsw::scale_observations {

// Keep input units independent of the scale being fitted. Never borrow a
// display preference or a declaration from another file or layer.
inline QJsonObject modelContext(const QJsonObject &model, const QJsonObject &snapshot) {
  QJsonObject context{{"layer_id", snapshot.value("layer_id")}, {"source_name", snapshot.value("source_name")}};
  const auto sidecar = model.value("sidecar");
  if (sidecar.isObject()) {
    if (!snapshot.value("ply_sha256").toString().isEmpty() && snapshot.value("ply_sha256") == model.value("sha256") &&
        !snapshot.value("sidecar_sha256").toString().isEmpty() &&
        snapshot.value("sidecar_sha256") == sidecar.toObject().value("sha256"))
      return snapshot;
    return context;
  }
  if (!sidecar.isNull()) return context;
  SceneCoordinateInfo info;
  static const QRegularExpression declaration(
      QStringLiteral(R"(^(?:coordinate[_ ]?unit|units?)\s*[:=]?\s*[a-z]+$)"), QRegularExpression::CaseInsensitiveOption);
  for (const auto &lines : {model.value("header").toObject().value("comments").toArray(),
                            model.value("obj_info_units").toArray()}) {
    for (const auto &line : lines) {
      const auto text = line.toString().trimmed();
      if (!declaration.match(text).hasMatch()) continue;
      const auto parsed = parsePlyCoordinateMetadata({text}, {}, false);
      if (!parsed.unitDeclared || (info.unitDeclared && info.unit != parsed.unit)) return context;
      info.unitDeclared = true;
      info.unit = parsed.unit;
    }
  }
  if (const auto ratio = sceneMetresPerCoordinate(info)) {
    context.insert("status", QStringLiteral("ply_header_declared"));
    context.insert("source_unit", sceneLengthUnitSymbol(info.unit));
    context.insert("meters_per_unit", *ratio);
  }
  return context;
}

// A read-only projection of the accepted worker report. Machine column names,
// numeric tokens and enum values are independent of the UI and system locale.
inline QByteArray cell(const QJsonValue &value) {
  if (value.isUndefined() || value.isNull())
    return {};
  if (value.isBool())
    return value.toBool() ? "true" : "false";
  if (value.isDouble()) {
    // Keep Qt's round-trip decimal form, including native integer JSON tokens.
    const QByteArray number = QJsonDocument(QJsonArray{value}).toJson(QJsonDocument::Compact);
    return number.mid(1, number.size() - 2);
  }
  QByteArray bytes;
  if (value.isString()) {
    auto text = value.toString();
    // Quoting by itself does not prevent spreadsheet formula interpretation.
    // Escape the prefix itself as well. The exact original row is in row_json.
    const auto first = text.normalized(QString::NormalizationForm_KC).trimmed();
    if (text.startsWith(QLatin1Char('\'')) || text.startsWith(QLatin1Char('\t')) ||
        text.startsWith(QLatin1Char('\r')) || text.startsWith(QLatin1Char('\n')) ||
        (!first.isEmpty() && QStringLiteral("=+-@").contains(first.front())))
      text.prepend(QLatin1Char('\''));
    bytes = text.toUtf8();
  } else {
    const auto json = value.isObject() ? QJsonDocument(value.toObject()) : QJsonDocument(value.toArray());
    bytes = json.toJson(QJsonDocument::Compact);
  }
  return '"' + bytes.replace("\"", "\"\"") + '"';
}

inline QByteArray csv(const QJsonObject &report, const QString &sourceKind,
                      const QJsonObject &context, const QString &reportSha256) {
  const auto request = report.value("request").toObject();
  const auto raw = request.value("constraints").toArray();
  const auto canonical = report.value("canonical_request").toObject().value("constraints").toArray();
  const auto fit = report.value("fit").toObject();
  const auto checks = report.value("independent_checks").toObject();
  if (raw.isEmpty() || raw.size() != canonical.size() ||
      report.value("schema") != QStringLiteral("gsw.scale_solution/1") ||
      report.value("model_geometry_accuracy") != QStringLiteral("not_measured") ||
      report.value("input_data_identity") != request.value("input_data_identity") ||
      request.value("input_frame") != QStringLiteral("source") || !fit.value("accepted").toBool())
    return {};

  // A solver may group roles and put distances before controls. Never join
  // results by position or emit correlated control pairs as new observations.
  QHash<QString, QJsonObject> results;
  for (const auto *group : {&fit, &checks}) {
    const QString expected = group == &fit ? QStringLiteral("fit") : QStringLiteral("check");
    for (const auto &value : group->value("per_constraint").toArray()) {
      const auto row = value.toObject();
      const auto id = row.value("id").toString();
      if (id.isEmpty() || results.contains(id) || row.value("role") != expected)
        return {};
      results.insert(id, row);
    }
  }
  if (results.size() != raw.size())
    return {};

  const auto ratio = context.value("meters_per_unit");
  const bool declared = std::isfinite(ratio.toDouble()) && ratio.toDouble() > 0. &&
                        context.value("status") != QStringLiteral("arbitrary");
  auto unit = context.value("source_unit").toString();
  if (!declared)
    unit = QStringLiteral("unknown");
  else if (unit.isEmpty() || unit == QStringLiteral("u") || unit == QStringLiteral("unknown"))
    unit = QStringLiteral("source_units");
  const auto scaleStatus = context.value("status").toString(QStringLiteral("unknown"));
  const QByteArray header(
      "schema,row_number,source_kind,layer_id,source_name,input_data_identity,input_frame,"
      "input_unit,input_scale_status,input_meters_per_unit,mode,solution_meters_per_source_unit,"
      "constraint_id,kind,role,reference_id,measurement_id,reference_source,uncertainty_notes,"
      "source_a_x,source_a_y,source_a_z,source_b_x,source_b_y,source_b_z,view_a,view_b,"
      "source_x,source_y,source_z,reference_x,reference_y,reference_z,"
      "reference_distance,reference_unit,reference_sigma,reference_sigma_m,weight,"
      "independent_of_fit,tolerance_m,numerical_allowance_m,predicted_distance_m,"
      "signed_residual_m,residual_m,residual_semantics,row_status,independent_checks_status,"
      "model_geometry_accuracy,scope,request_sha256,solution_sha256,report_sha256,row_json");
  QByteArray bytes = QByteArray::fromHex("efbbbf") + header + "\r\n";
  for (qsizetype i = 0; i < raw.size(); ++i) {
    const auto row = raw.at(i).toObject();
    const auto normalized = canonical.at(i).toObject();
    const auto result = results.take(row.value("id").toString());
    if (result.isEmpty() || row.value("id") != normalized.value("id") ||
        row.value("kind") != result.value("kind") || row.value("role") != result.value("role") ||
        row.value("reference_unit") != normalized.value("reference_unit"))
      return {};
    const auto origin = row.value("provenance").toObject();
    const bool control = row.value("kind") == QStringLiteral("control");
    const bool baseline = row.value("kind") == QStringLiteral("baseline");
    const auto a = control ? QJsonArray{} : row.value("source_a").toArray();
    const auto b = control ? QJsonArray{} : row.value("source_b").toArray();
    const auto p = control ? row.value("source_xyz").toArray() : QJsonArray{};
    const auto r = control ? row.value("reference_xyz").toArray() : QJsonArray{};
    const auto status = row.value("role") == QStringLiteral("fit")
        ? QStringLiteral("fit_accepted") : result.value("status").toString();
    if (status.isEmpty())
      return {};
    const auto semantics = result.value("residual_semantics").toString(
        control ? QStringLiteral("point_vector_norm") : QStringLiteral("absolute_distance_difference"));
    const QJsonArray fields{
        QStringLiteral("gsw.scale_observations/1"), i + 1, sourceKind,
        context.value("layer_id"), context.value("source_name"), report.value("input_data_identity"),
        request.value("input_frame"), unit, scaleStatus, declared ? ratio : QJsonValue(),
        request.value("mode"), report.value("source_to_metric").toObject().value("s"),
        row.value("id"), row.value("kind"), row.value("role"), row.value("reference_id"),
        origin.value("measurement_id"), origin.value("source"), origin.value("uncertainty_notes"),
        a.at(0), a.at(1), a.at(2), b.at(0), b.at(1), b.at(2),
        baseline ? row.value("view_a") : QJsonValue(), baseline ? row.value("view_b") : QJsonValue(),
        p.at(0), p.at(1), p.at(2), r.at(0), r.at(1), r.at(2),
        control ? QJsonValue() : row.value("reference_distance"), row.value("reference_unit"),
        row.value("reference_sigma"), normalized.value("reference_sigma_m"), normalized.value("weight"),
        row.value("independent_of_fit"), result.value("tolerance_m"), result.value("numerical_allowance_m"),
        result.value("predicted_distance_m"), result.value("signed_residual_m"), result.value("residual_m"),
        semantics, status, checks.value("status"), report.value("model_geometry_accuracy"), report.value("scope"),
        report.value("request_sha256"), report.value("solution_sha256"), reportSha256, row};
    if (fields.size() != header.count(',') + 1)
      return {};
    for (qsizetype j = 0; j < fields.size(); ++j) {
      if (j) bytes += ',';
      bytes += cell(fields.at(j));
    }
    bytes += "\r\n";
    if (bytes.size() > 64 * 1024 * 1024)
      return {};
  }
  return bytes.contains('\0') ? QByteArray{} : bytes;
}
} // namespace gsw::scale_observations
