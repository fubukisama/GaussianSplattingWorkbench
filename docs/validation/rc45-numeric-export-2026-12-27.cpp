// Headless probe for the two existing report writers. Synthetic fixtures only.
#include "ScaleObservationCsv.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QLocale>
#include <cstdio>

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  const auto args = app.arguments();
  if (args.size() != 5) return 2;
  QFile inspection(args[2]), solution(args[3]);
  if (!inspection.open(QIODevice::ReadOnly) || !solution.open(QIODevice::ReadOnly)) return 3;
  const auto raw = solution.readAll();
  const auto report = QJsonDocument::fromJson(raw).object();
  const auto envelope = QJsonDocument::fromJson(inspection.readAll()).object();
  const auto model = envelope.value("model").toObject();
  if (model.isEmpty() || report.value("input_data_identity") != envelope.value("data_identity")) return 4;
  const auto digest = QCryptographicHash::hash(raw, QCryptographicHash::Sha256).toHex();
  const auto context = gsw::scale_observations::modelContext(model, {});
  const auto csv = gsw::scale_observations::csv(report, "model", context, QString::fromLatin1(digest));
  if (csv.isEmpty()) return 5;

  // The four endpoints in this fixture are exactly the four input PLY vertices.
  QStringList comments;
  for (const auto &line : model.value("header").toObject().value("comments").toArray())
    comments.append(line.toString());
  gsw::SceneCoordinateTracker tracker(gsw::parsePlyCoordinateMetadata(comments, args[1], true));
  const auto rows = report.value("request").toObject().value("constraints").toArray();
  if (rows.size() != 2) return 6;
  for (const auto &row : rows) {
    for (const auto &key : {"source_a", "source_b"}) {
      const auto xyz = row.toObject().value(key).toArray();
      QVector3D local;
      if (xyz.size() != 3 || !tracker.observeAndMap(xyz[0].toDouble(), xyz[1].toDouble(),
                                                   xyz[2].toDouble(), local)) return 7;
    }
  }
  const auto &info = tracker.info();
  const QDir out(args[4]);
  if (!QDir().mkdir(out.absolutePath())) return 8;
  QFile observations(out.filePath("observations.csv"));
  if (!observations.open(QIODevice::WriteOnly | QIODevice::NewOnly) ||
      observations.write(csv) != csv.size() || !observations.flush()) return 9;
  for (const auto &name : {"bounds.csv", "bounds.json"}) {
    if (!gsw::writeSceneCoordinateReport(out.filePath(name), args[1], info,
                                        info.globalMinimum.z, "modelBase")) return 10;
  }
  const QJsonObject display{{"locale", QLocale().name()}, {"decimal", QLocale().decimalPoint()},
                            {"length_label", gsw::formatSceneLength(info.globalDiagonal(), info)},
                            {"qt", QString::fromLatin1(qVersion())}};
  const auto line = QJsonDocument(display).toJson(QJsonDocument::Compact);
  return std::fwrite(line.constData(), 1, line.size(), stdout) == size_t(line.size()) ? 0 : 11;
}
