// Companion to run.py. Inputs and outputs live in its synthetic case directory.
#include "ScaleObservationCsv.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QLocale>

namespace {
QByteArray read(const QString &path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly))
    qFatal("Cannot read fixture");
  return file.readAll();
}

void writeNew(const QString &path, const QByteArray &bytes) {
  QFile file(path);
  if (bytes.isEmpty() || !file.open(QIODevice::WriteOnly | QIODevice::NewOnly) ||
      file.write(bytes) != bytes.size() || !file.flush())
    qFatal("Cannot save fixture output");
}
} // namespace

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  if (argc != 2)
    qFatal("Expected a synthetic case directory");
  const QDir dir(app.arguments().at(1));
  const auto bytes = read(dir.filePath("report.json"));
  const auto digest = QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
  const auto report = QJsonDocument::fromJson(bytes).object();
  const auto input = QJsonDocument::fromJson(read(dir.filePath("input.json"))).object();
  const auto kind = input.value("kind").toString();
  const auto context = kind == "model"
      ? gsw::scale_observations::modelContext(input.value("model").toObject(), input.value("snapshot").toObject())
      : input.value("scale").toObject();
  const auto request = report.value("request").toObject();
  writeNew(dir.filePath("reopened.json"), QJsonDocument(request).toJson());
  auto mismatched = report;
  mismatched.insert("input_data_identity", QString(64, 'f'));
  if (!gsw::scale_observations::csv(mismatched, kind, context, digest).isEmpty())
    qFatal("An unrelated request was accepted");

  // Independent bounds example. Do not infer source units from the fit.
  const auto header = input.value("bounds_header").toString();
  auto metadata = gsw::parsePlyCoordinateMetadata({header}, {}, true);
  metadata.dataIdentity = report.value("input_data_identity").toString();
  metadata.coordinateReferenceSystem = QStringLiteral("座標, \"场景\", Test");
  metadata.provenance = {{"label", QStringLiteral("測量,中文, \"EN\"")}, {"id", metadata.dataIdentity}};
  gsw::SceneCoordinateTracker tracker(metadata);
  QVector3D local;
  if (!tracker.observeAndMap(4000000.01, -3., 10.5, local) ||
      !tracker.observeAndMap(4000003.01, 1., 10.5, local))
    qFatal("Cannot track bounds");
  auto info = tracker.info();
  info.displayScale = 8.;
  for (const auto *locale : {"en_US", "zh_CN", "ja_JP", "de_DE"}) {
    QLocale::setDefault(QLocale(QString::fromLatin1(locale)));
    const auto prefix = dir.filePath(QString::fromLatin1(locale));
    writeNew(prefix + ".csv", gsw::scale_observations::csv(report, kind, context, digest));

    gsw::SceneCoordinateInfo restored;
    const auto encoded = gsw::sceneCoordinateInfoToJson(info);
    const auto decoded = QJsonDocument::fromJson(QJsonDocument(encoded).toJson()).object();
    if (!gsw::sceneCoordinateInfoFromJson(decoded, restored) ||
        gsw::sceneCoordinateInfoToJson(restored) != encoded)
      qFatal("Coordinate metadata changed after serialization");
    for (const auto *suffix : {".bounds.csv", ".bounds.json"}) {
      const auto dest = prefix + suffix;
      if (QFile::exists(dest) || !gsw::writeSceneCoordinateReport(
              dest, QStringLiteral("測量,工程 \"A\".ply"), restored, 10.5, "modelBase"))
        qFatal("Cannot save coordinate report");
    }
  }
}
