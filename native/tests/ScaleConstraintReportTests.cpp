#include "SceneCoordinates.h"
#include <QFile>
#include <QFileInfo>
#include <filesystem>
#include <QMap>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QtTest>

class ScaleConstraintReportTests final : public QObject {
  Q_OBJECT
private slots:
  void sourceAliasesCannotReplaceTheModel();
  void coordinateCsvPreservesConstraintAndIndependentCheckEvidence();
  void preservesDistinctSurveyCoordinates();
};

void ScaleConstraintReportTests::sourceAliasesCannotReplaceTheModel() {
  QTemporaryDir dir;
  QVERIFY(dir.isValid());
  const QString source = dir.filePath(QStringLiteral("模型と点群.ply"));
  const QByteArray original("ply\nformat ascii 1.0\nelement vertex 0\nend_header\n");
  QFile model(source);
  QVERIFY(model.open(QIODevice::WriteOnly));
  QCOMPARE(model.write(original), original.size());
  model.close();
  gsw::SceneCoordinateInfo info;
  info.valid = true;
  info.globalMaximum = {1., 2., 3.};
  auto reject = [&](const QString &path) {
    QString error;
    QVERIFY(!gsw::writeSceneCoordinateReport(path, source, info, 0., "source", &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(model.open(QIODevice::ReadOnly));
    QCOMPARE(model.readAll(), original);
    model.close();
    QVERIFY(std::filesystem::equivalent(QFileInfo(source).filesystemFilePath(),
                                        QFileInfo(path).filesystemFilePath()));
  };
  reject(source);
  const QString upper = dir.filePath(QStringLiteral("模型と点群.PLY"));
  if (QFileInfo::exists(upper)) reject(upper);
#ifdef Q_OS_UNIX
  const QString link = dir.filePath(QStringLiteral("座標.json"));
  QVERIFY(QFile::link(source, link));
  reject(link);
#endif
  const QString hard = dir.filePath(QStringLiteral("測量.csv"));
  std::error_code ec;
  std::filesystem::create_hard_link(QFileInfo(source).filesystemFilePath(),
                                    QFileInfo(hard).filesystemFilePath(), ec);
  if (!ec) reject(hard);
  const QString report = dir.filePath(QStringLiteral("独立報告.json"));
  QVERIFY(gsw::writeSceneCoordinateReport(report, source, info, 0., "source"));
  QVERIFY(gsw::writeSceneCoordinateReport(report, source, info, 2., "source"));
  QFile saved(report);
  QVERIFY(saved.open(QIODevice::ReadOnly));
  QCOMPARE(QJsonDocument::fromJson(saved.readAll()).object().value("referencePlaneElevation").toDouble(), 2.);
  QVERIFY(model.open(QIODevice::ReadOnly));
  QCOMPARE(model.readAll(), original);
}

void ScaleConstraintReportTests::coordinateCsvPreservesConstraintAndIndependentCheckEvidence() {
  QTemporaryDir dir;
  QVERIFY(dir.isValid());
  gsw::SceneCoordinateInfo info;
  info.valid = true;
  info.globalMinimum = {1., 2., 3.};
  info.globalMaximum = {4., 6., 8.};
  info.metersPerCoordinate = .25;
  info.scaleStatus = QStringLiteral("constraint_derived");
  info.sourceUnit = QStringLiteral("source_units");
  info.dataIdentity = QString(64, QLatin1Char('a'));
  const QJsonObject solution{{"schema", "gsw.scale_solution/1"},
      {"solution_sha256", QString(64, QLatin1Char('b'))},
      {"fit", QJsonObject{{"max_residual_m", 0.},
          {"scope", "scale_and_reference_constraint_agreement"}}},
      {"independent_checks", QJsonObject{{"status", "fail"},
          {"max_residual_m", .032}, {"scope", "selected_reference_observations"}}},
      {"model_geometry_accuracy", "not_measured"}};
  info.provenance = QJsonObject{{"scale", QJsonObject{
      {"derivation", QJsonObject{{"solution", solution},
          {"source_note", "reference, with \"quotes\" and 日本語"}}}}}};
  const QString destination = dir.filePath(QStringLiteral("coordinates.csv"));
  QString error;
  QVERIFY2(gsw::writeSceneCoordinateReport(destination, QStringLiteral("source.ply"),
      info, 0., QStringLiteral("source"), &error), qPrintable(error));
  QFile file(destination);
  QVERIFY(file.open(QIODevice::ReadOnly));
  const QByteArray bytes = file.readAll();
  QByteArray cell;
  const QByteArray prefix("provenance_json,,,,");
  for (const auto &line : bytes.split('\n')) {
    if (line.startsWith(prefix)) cell = line.mid(prefix.size()).trimmed();
  }
  QVERIFY2(!cell.isEmpty(), "CSV must preserve provenance, not just a scale label");
  QVERIFY(cell.endsWith(','));
  cell.chop(1);
  QVERIFY(cell.startsWith('"') && cell.endsWith('"'));
  cell = cell.mid(1, cell.size() - 2);
  cell.replace("\"\"", "\"");
  QJsonParseError parseError;
  const QJsonObject restored = QJsonDocument::fromJson(cell, &parseError).object();
  QCOMPARE(parseError.error, QJsonParseError::NoError);
  QCOMPARE(restored, info.provenance);
  const auto check = restored.value("scale").toObject().value("derivation").toObject()
      .value("solution").toObject().value("independent_checks").toObject();
  QCOMPARE(check.value("status").toString(), QStringLiteral("fail"));
  QCOMPARE(check.value("max_residual_m").toDouble(), .032);
  QVERIFY(bytes.contains("model_geometry_accuracy"));
  QVERIFY(!bytes.contains("model_geometry_accuracy,,,,0"));
}

void ScaleConstraintReportTests::preservesDistinctSurveyCoordinates() {
  QTemporaryDir dir;
  QVERIFY(dir.isValid());
  gsw::SceneCoordinateMetadata meta;
  meta.unit = gsw::SceneLengthUnit::Metres;
  meta.unitDeclared = true;
  meta.sourceUsesFloat64 = true;
  gsw::SceneCoordinateTracker tracker(meta);
  constexpr double low = 1000000000.0, high = 1000000000.001;
  QVector3D local;
  QVERIFY(tracker.observeAndMap(low, 1, 2, local));
  QVERIFY(tracker.observeAndMap(high, 1, 2, local));
  const auto &c = tracker.info();
  QVERIFY(c.automaticDisplayShift);
  QVERIFY(local.x() > 0);
  QVERIFY(gsw::formatSceneCoordinate(low, c) != gsw::formatSceneCoordinate(high, c));
  QVERIFY(gsw::formatSceneVector(c.globalMinimum, c) !=
          gsw::formatSceneVector(c.globalMaximum, c));
  const auto path = dir.filePath(QStringLiteral("bounds.csv"));
  QVERIFY(gsw::writeSceneCoordinateReport(path, "source.ply", c, high, "modelBase"));
  QFile file(path);
  QVERIFY(file.open(QIODevice::ReadOnly));
  QMap<QByteArray, QList<QByteArray>> rows;
  for (const auto &line : file.readAll().split('\n')) {
    const auto cells = line.split(',');
    rows.insert(cells.first(), cells);
  }
  // A relative fuzzy comparison would hide the original millimetre loss.
  QVERIFY(rows.value("minimum").value(1).toDouble() == low);
  QVERIFY(rows.value("maximum").value(1).toDouble() == high);
  QVERIFY(rows.value("center").value(1).toDouble() == c.globalCenter().x);
  QVERIFY(rows.value("size").value(1).toDouble() == high - low);
  QVERIFY(rows.value("reference_plane").value(4).toDouble() == high);
}

QTEST_GUILESS_MAIN(ScaleConstraintReportTests)
#include "ScaleConstraintReportTests.moc"
