#include "QualityComparisonSmokeTest.h"
#include "QualityComparisonDialog.h"
#include "AppLanguage.h"
#include "AppTheme.h"
#include "BackendLocator.h"
#include "../tests/UiFormVisualProbe.h"

#include <QApplication>
#include <QCheckBox>
#include <QCryptographicHash>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMouseEvent>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QStyle>
#include <QStyleOptionHeader>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QWindow>
#include <cstdio>
#include <functional>

namespace gsw {
namespace {
bool waitFor(const std::function<bool()> &condition) {
  QElapsedTimer elapsed;
  elapsed.start();
  while (!condition() && elapsed.elapsed() < 15000) {
    QEventLoop loop;
    QTimer::singleShot(10, &loop, &QEventLoop::quit);
    loop.exec();
  }
  return condition();
}
bool writeJson(const QString &path, const QJsonObject &report) {
  QFile file(path);
  return file.open(QIODevice::WriteOnly) && file.write(QJsonDocument(report).toJson()) > 0;
}
QByteArray digest(const QString &path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) return {};
  return QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256);
}
QJsonObject measured(const double psnr, const QString &split = QStringLiteral("held_out")) {
  return {{"version", 1}, {"identity", QJsonObject{
      {"dataset_id", "synthetic-dataset"}, {"viewset_id", "held-out-views"},
      {"resolution_id", "3804x2142"}, {"mask_id", "none"},
      {"metric_protocol_id", "synthetic-protocol-no-physical-unit-claim"}}},
      {"split", split}, {"metrics", QJsonObject{{"psnr", psnr}, {"ssim", .92}, {"lpips", .12}}},
      {"settings", QJsonObject{{"iterations", psnr == 30. ? 30000 : 15000}}}};
}
QString untranslatedStatusToken(const QString &language) {
  if (language == QStringLiteral("zh_CN")) return QString::fromUtf8("未验证");
  if (language == QStringLiteral("ja_JP")) return QString::fromUtf8("未検証");
  return QStringLiteral("Unverified");
}

// Use the live header's label rectangle, not a nominal character count or
// the width of the entire section (which includes padding and the sort mark).
bool labelsFit(const QTableWidget &table) {
  const auto *header = table.horizontalHeader();
  for (int column = 0; column < table.columnCount(); ++column) {
    const auto *item = table.horizontalHeaderItem(column);
    if (!item || item->text().isEmpty()) return false;
    QStyleOptionHeader option;
    option.initFrom(header);
    option.orientation = Qt::Horizontal;
    option.section = column;
    option.text = item->text();
    option.rect = QRect(0, 0, table.columnWidth(column), header->height());
    if (header->isSortIndicatorShown() && header->sortIndicatorSection() == column)
      option.sortIndicator = QStyleOptionHeader::SortDown;
    const auto label = header->style()->subElementRect(QStyle::SE_HeaderLabel, &option, header);
    const int ink = header->fontMetrics().horizontalAdvance(option.text);
    if (label.width() < ink || table.columnWidth(column) < header->sectionSizeHint(column)) {
      qWarning() << "QUALITY_HEADER_CLIP" << table.objectName() << column << option.text
                 << "available/ink/section" << label.width() << ink << table.columnWidth(column);
      return false;
    }
  }
  return true;
}

bool dragFirstSection(QTableWidget &table, const int delta) {
  auto *header = table.horizontalHeader();
  auto *target = header->viewport();
  table.horizontalScrollBar()->setValue(0);
  const int before = header->sectionSize(0);
  const QPoint start(header->sectionViewportPosition(0) + before - 1, target->height() / 2);
  const QPoint end = start + QPoint(delta, 0);
  if (!target->rect().contains(start) || !target->rect().contains(end)) return false;
  const auto send = [&](QEvent::Type type, QPoint pos, Qt::MouseButton button, Qt::MouseButtons buttons) {
    QMouseEvent event(type, pos, target->mapToGlobal(pos), button, buttons, Qt::NoModifier);
    QApplication::sendEvent(target, &event);
  };
  send(QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton);
  send(QEvent::MouseMove, end, Qt::NoButton, Qt::LeftButton);
  send(QEvent::MouseButtonRelease, end, Qt::LeftButton, Qt::NoButton);
  tests::settleUiForm(40);
  return header->sectionSize(0) == before + delta;
}
} // namespace

bool runQualityComparisonSmokeTest() {
  bool passed = true;
  const bool visualForms = !qEnvironmentVariable("GSW_UI_SURFACE_EVIDENCE").isEmpty();
  const QString originalLanguage = AppLanguage::current();
  const QLocale originalLocale;
  struct RestoreLanguage {
    QString language;
    QLocale locale;
    ~RestoreLanguage() { AppLanguage::apply(language, false); QLocale::setDefault(locale); }
  } restore{originalLanguage, originalLocale};
  const auto check = [&](const bool condition, const char *message) {
    std::fprintf(stderr, "Quality comparison %s: %s\n", condition ? "PASS" : "FAIL", message);
    std::fflush(stderr);
    passed = passed && condition;
    return condition;
  };
  const QString root = BackendLocator::findRepositoryRoot(QCoreApplication::applicationDirPath(),
      qEnvironmentVariable("GSW_BACKEND_ROOT"));
  QString python = qEnvironmentVariable("GSW_QUALITY_TEST_PYTHON");
  if (python.isEmpty()) python = BackendLocator::findGaussianPython(root);
  QTemporaryDir fixture;
  if (!check(!root.isEmpty() && !python.isEmpty() && fixture.isValid(),
      "real source, Python and disposable workspace are available")) return false;
  const QString baseline = QDir(fixture.path()).filePath(QStringLiteral("baseline.json"));
  const QString candidate = QDir(fixture.path()).filePath(QStringLiteral("candidate.json"));
  QJsonObject reference = measured(30.);
  QJsonObject proposed = measured(29.9);
  if (!check(writeJson(baseline, reference) && writeJson(candidate, proposed),
      "test-owned baseline and candidate reports are written")) return false;
  QualityComparisonDialog dialog(python, root, fixture.path(), QProcessEnvironment::systemEnvironment());
  dialog.setReportPaths(baseline, candidate);
  dialog.show(); // Ordinary smoke does not activate; the opt-in native matrix owns activation on CI.
  if (!check(waitFor([&] { return dialog.windowHandle() && dialog.windowHandle()->isExposed(); }),
      "the actual test-owned quality dialog is exposed")) return false;
  auto *compare = dialog.findChild<QPushButton *>(QStringLiteral("qualityCompareButton"));
  auto *cancel = dialog.findChild<QPushButton *>(QStringLiteral("qualityCancelButton"));
  auto *save = dialog.findChild<QPushButton *>(QStringLiteral("qualitySaveButton"));
  auto *summary = dialog.findChild<QLabel *>(QStringLiteral("qualityComparisonSummary"));
  auto *psnrLimit = dialog.findChild<QLineEdit *>(QStringLiteral("quality_psnr_max_regression"));
  auto *psnrToggle = dialog.findChild<QCheckBox *>(QStringLiteral("quality_psnr_max_regression_enabled"));
  auto *limits = dialog.findChild<QTableWidget *>(QStringLiteral("qualityContractTable"));
  auto *results = dialog.findChild<QTableWidget *>(QStringLiteral("qualityMetricResults"));
  auto *changes = dialog.findChild<QTableWidget *>(QStringLiteral("qualitySettingsChanges"));
  auto *body = dialog.findChild<QScrollArea *>();
  if (!check(limits && results && changes && body && psnrToggle,
      "three comparison tables and the PSNR toggle in the scrolling dialog")) return false;
  if (!check(compare && cancel && save && summary && psnrLimit,
      "comparison, cancellation, quality summary and editable tolerance are public controls")) return false;
  check(!save->isEnabled(), "a comparison report cannot be saved before any valid result exists");
  const auto run = [&]() {
    const QByteArray baselineHash = digest(baseline), candidateHash = digest(candidate);
    compare->click();
    const bool finished = waitFor([&] { return !dialog.isRunning(); });
    return check(finished && digest(baseline) == baselineHash && digest(candidate) == candidateHash,
        "the real CLI finishes without modifying either supplied measurement report");
  };
  run();
  check(dialog.comparisonReport().value(QStringLiteral("status")) == QStringLiteral("unverified"),
      "no user thresholds means unverified, never an implicit quality pass");
  QJsonObject contract{{"version", 1}, {"required_domains", QJsonArray{"image"}},
      {"metrics", QJsonObject{{"psnr", QJsonObject{{"max_regression", .2}}}}}};
  dialog.setContract(contract);
  run();
  check(dialog.comparisonReport().value(QStringLiteral("status")) == QStringLiteral("pass") &&
      !dialog.comparisonReport().value(QStringLiteral("settings_changes")).toArray().isEmpty(),
      "explicit tolerances can pass while the actual settings changes remain visible");
  const QString exportPath = QDir(fixture.path()).filePath(QStringLiteral("comparison.json"));
  const QByteArray originalBaseline = digest(baseline), originalCandidate = digest(candidate);
  check(save->isEnabled() && dialog.saveComparisonReport(exportPath),
      "the actual report can be saved to an explicitly selected fresh file");
  QFile exported(exportPath);
  QJsonObject saved;
  if (exported.open(QIODevice::ReadOnly)) {
    saved = QJsonDocument::fromJson(exported.readAll()).object();
    exported.close();
  }
  check(saved.value(QStringLiteral("version")) == 1 &&
      saved.value(QStringLiteral("comparison")).toObject() == dialog.comparisonReport() &&
      saved.value(QStringLiteral("contract")).toObject() == dialog.contract(),
      "saved JSON retains the exact verdict, settings changes and selected thresholds");
  const QByteArray exportedHash = digest(exportPath);
  check(!dialog.saveComparisonReport(exportPath) && !dialog.saveComparisonReport(baseline) &&
      digest(exportPath) == exportedHash && digest(baseline) == originalBaseline && digest(candidate) == originalCandidate,
      "saving refuses an existing file or input report without changing any original bytes");
  if (visualForms) {
    check(!dialog.isRunning() && !dialog.comparisonReport().isEmpty() &&
        digest(baseline).size() == 32 && digest(candidate).size() == 32 && digest(exportPath).size() == 32,
        "native matrix begins with a completed real comparison and readable input and saved-report bytes");
    const auto snapshot = [&]() {
      return QJsonObject{{"contract", dialog.contract()}, {"comparisonReport", dialog.comparisonReport()},
          {"isRunning", dialog.isRunning()},
          {"baselineSha256", QString::fromLatin1(digest(baseline).toHex())},
          {"candidateSha256", QString::fromLatin1(digest(candidate).toHex())},
          {"savedReportSha256", QString::fromLatin1(digest(exportPath).toHex())}};
    };
    check(tests::captureUiFormMatrix(visualForms, dialog, QStringLiteral("quality-comparison-completed"),
        QSize(1000, 760), QSize(680, 620), snapshot, [&] {
          return labelsFit(*limits) && labelsFit(*results) && labelsFit(*changes);
        }),
        "native three-language light/dark wide/narrow evidence preserves actual comparison results, thresholds and report bytes");
  }
  // Independent of the optional screenshot collector: a real exposed window,
  // a completed comparison and a checked, editable PSNR tolerance.
  const auto reportBeforeLayout = dialog.comparisonReport();
  const auto contractBeforeLayout = dialog.contract();
  const auto previousSize = dialog.size();
  const auto previousTheme = AppTheme::currentThemeMode();
  const int previousScale = qApp->property("gswUiScalePercent").toInt();
  auto *header = results->horizontalHeader();
  const auto view = [&](const QString &locale, UiTheme theme, int scale, int width) {
    check(AppLanguage::apply(locale, false), "change language on the same comparison");
    AppTheme::applyTheme(*qApp, theme, false);
    AppTheme::apply(*qApp, scale, false);
    dialog.resize(width, 620);
    tests::settleUiForm(80);
    check(dialog.windowHandle() && dialog.windowHandle()->isExposed() && dialog.width() == width &&
          AppLanguage::current() == locale && AppTheme::currentTheme() == theme &&
          qApp->property("gswUiScalePercent").toInt() == scale &&
          body->horizontalScrollBar()->maximum() == 0,
          "the table, not the dialog body, absorbs excess width");
    check(labelsFit(*limits) && labelsFit(*results) && labelsFit(*changes),
          "localized comparison headers fit their actual text areas");
    limits->horizontalScrollBar()->setValue(0);
    limits->verticalScrollBar()->setValue(0);
    body->ensureWidgetVisible(limits, 0, 0);
    tests::settleUiForm(30);
    const QRect field(psnrLimit->mapTo(limits->viewport(), QPoint()), psnrLimit->size());
    const QRect inBody(psnrLimit->mapTo(body->viewport(), QPoint()), psnrLimit->size());
    const QRect toggle(psnrToggle->mapTo(limits->viewport(), QPoint()), psnrToggle->size());
    const QRect cell = limits->visualRect(limits->model()->index(0, 1));
    check(psnrToggle->isEnabled() && psnrToggle->isChecked() && cell.contains(toggle) &&
          !toggle.intersects(field) && limits->viewport()->childAt(toggle.center()) == psnrToggle,
          "the PSNR checkbox remains clickable beside its value");
    check(psnrLimit->isEnabled() && !psnrLimit->isReadOnly() &&
          field.width() >= psnrLimit->minimumWidth() && field.height() >= psnrLimit->minimumSizeHint().height() &&
          cell.contains(field) &&
          limits->viewport()->rect().contains(field) && body->viewport()->rect().contains(inBody) &&
          body->viewport()->childAt(inBody.center()) == psnrLimit,
          "the enabled PSNR editor remains fully reachable within the tolerance cell");
    check(dialog.contract() == contractBeforeLayout && dialog.comparisonReport() == reportBeforeLayout &&
          !dialog.isRunning(), "reflow preserves all tolerances and the actual comparison");
    qInfo() << "QUALITY_COLUMNS" << locale << scale << width << "table/scroll"
            << results->viewport()->width() << results->horizontalScrollBar()->maximum()
            << "manual candidate" << results->columnWidth(0);
  };
  header->setSortIndicator(5, Qt::AscendingOrder);
  header->setSortIndicatorShown(true);
  view(QStringLiteral("en_US"), UiTheme::Light, 100, 680);
  body->ensureWidgetVisible(results, 0, 0);
  auto *horizontal = results->horizontalScrollBar();
  horizontal->setValue(horizontal->maximum());
  tests::settleUiForm(40);
  const int last = results->columnCount() - 1;
  const int lastLeft = header->sectionViewportPosition(last);
  check(horizontal->isVisible() && horizontal->maximum() > 0 && lastLeft >= 0 &&
        lastLeft + header->sectionSize(last) <= header->viewport()->width(),
        "narrow results scroll all the way to the final reason column");
  check(dragFirstSection(*results, 64), "drag the metric column divider on the real header");
  const int draggedWidth = results->columnWidth(0);
  view(QStringLiteral("ja_JP"), UiTheme::Dark, 150, 1000);
  view(QStringLiteral("zh_CN"), UiTheme::Light, 100, 680);
  // A temporary text floor must not overwrite the user's preferred width,
  // even on the column which previously consumed the spare room.
  body->ensureWidgetVisible(changes, 0, 0);
  tests::settleUiForm(40);
  const auto *pathHeader = changes->horizontalHeader();
  const int pathWidth = qMax(pathHeader->sectionSizeHint(0), pathHeader->fontMetrics().horizontalAdvance(
      changes->model()->headerData(0, Qt::Horizontal).toString())) + 36;
  check(pathWidth < changes->columnWidth(0) &&
        dragFirstSection(*changes, pathWidth - changes->columnWidth(0)),
        "the user can shrink the flexible settings path column");
  view(QStringLiteral("en_US"), UiTheme::Dark, 150, 1000);
  check(changes->columnWidth(0) > pathWidth,
        "the enlarged English title temporarily takes priority over the smaller user width");
  view(QStringLiteral("zh_CN"), UiTheme::Light, 100, 680);
  check(changes->columnWidth(0) == pathWidth,
        "the user's narrower width returns when the title fits again");
  view(QStringLiteral("en_US"), UiTheme::Dark, 100, 1000);
  view(QStringLiteral("en_US"), UiTheme::Light, 100, 680);
  check(results->columnWidth(0) == draggedWidth && digest(baseline) == originalBaseline &&
        digest(candidate) == originalCandidate && digest(exportPath) == exportedHash,
        "manual column width and all original files survive narrow/wide, locale, scale and theme changes");
  header->setSortIndicatorShown(false);
  AppLanguage::apply(originalLanguage, false);
  AppTheme::applyThemeMode(*qApp, previousTheme, false);
  AppTheme::apply(*qApp, previousScale > 0 ? previousScale : 100, false);
  dialog.resize(previousSize);
  tests::settleUiForm(40);
  psnrLimit->setText(QStringLiteral("0.05"));
  check(dialog.comparisonReport().isEmpty(),
      "editing a threshold invalidates the previous verdict before recomparison");
  check(!save->isEnabled(), "changing a threshold disables export until the next completed comparison");
  run();
  check(dialog.comparisonReport().value(QStringLiteral("status")) == QStringLiteral("regressed"),
      "editing the actual tolerance control changes the machine verdict");
  tests::settleUiForm(40);
  check(results->columnWidth(0) == draggedWidth && labelsFit(*results),
        "a fresh comparison preserves the manually enlarged column");
  QJsonObject geometryContract = contract;
  geometryContract["required_domains"] = QJsonArray{"image", "geometry"};
  dialog.setContract(geometryContract);
  run();
  check(dialog.comparisonReport().value(QStringLiteral("status")) == QStringLiteral("unverified") &&
      dialog.comparisonReport().value(QStringLiteral("domains")).toObject()
          .value(QStringLiteral("geometry")).toObject().value(QStringLiteral("status")) == QStringLiteral("unverified"),
      "requiring unmeasured geometry does not invent a geometry-quality pass");
  geometryContract["metrics"] = QJsonObject{{"psnr", QJsonObject{{"max_regression", .2}}},
      {"depth_rmse", QJsonObject{{"absolute_max", .02}}}};
  dialog.setContract(geometryContract);
  run();
  check(dialog.comparisonReport().value(QStringLiteral("metrics")).toObject()
      .value(QStringLiteral("depth_rmse")).toObject().value(QStringLiteral("status")) == QStringLiteral("unverified"),
      "an explicitly required but missing geometry measurement remains visibly unverified");
  reference = measured(30., QStringLiteral("training_fit"));
  proposed = measured(29.9, QStringLiteral("training_fit"));
  writeJson(baseline, reference);
  writeJson(candidate, proposed);
  dialog.setContract(contract);
  run();
  check(dialog.comparisonReport().value(QStringLiteral("status")) == QStringLiteral("unverified") &&
      !dialog.comparisonReport().value(QStringLiteral("independent_validation")).toBool(),
      "training-fit results cannot become independent validation");
  const QJsonObject retainedReport = dialog.comparisonReport();
  const QJsonObject retainedContract = dialog.contract();
  for (const QString &language : AppLanguage::supported()) {
    AppLanguage::apply(language, false);
    check(dialog.comparisonReport() == retainedReport && dialog.contract() == retainedContract &&
        summary->text().contains(untranslatedStatusToken(language)),
        "language changes translate the verdict and preserve input thresholds and machine report");
  }
  reference = measured(30.);
  proposed = measured(29.9);
  auto identity = proposed.value(QStringLiteral("identity")).toObject();
  identity["mask_id"] = QStringLiteral("different-mask");
  proposed["identity"] = identity;
  writeJson(baseline, reference);
  writeJson(candidate, proposed);
  run();
  check(dialog.comparisonReport().value(QStringLiteral("status")) == QStringLiteral("not_comparable"),
      "mismatched measurement inputs are not presented as a regression or pass");
  proposed = measured(29.9);
  writeJson(candidate, proposed);
  compare->click();
  check(dialog.isRunning(), "the real comparer starts asynchronously");
  cancel->click();
  check(waitFor([&] { return !dialog.isRunning(); }) && dialog.comparisonReport().isEmpty(),
      "cancel stops only the owned comparison helper and does not retain a stale pass");
  QFile invalid(candidate);
  if (invalid.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
    invalid.write("{\"version\":1,\"version\":1}");
    invalid.close();
  }
  run();
  check(dialog.comparisonReport().isEmpty(), "invalid duplicate-key JSON is not a quality result");
  const QString oversized = QDir(fixture.path()).filePath(QStringLiteral("oversized.json"));
  QFile oversizedFile(oversized);
  if (oversizedFile.open(QIODevice::WriteOnly)) {
    oversizedFile.resize(16 * 1024 * 1024 + 1);
    oversizedFile.close();
  }
  dialog.setReportPaths(baseline, oversized);
  compare->click();
  check(!dialog.isRunning() && dialog.comparisonReport().isEmpty(),
      "oversized input is rejected before a comparison process starts");
  dialog.setReportPaths(baseline, candidate);
  writeJson(candidate, proposed);
  compare->click();
  dialog.close();
  check(waitFor([&] { return !dialog.isRunning() && !dialog.isVisible(); }),
      "closing during comparison cancels its owned process before closing the dialog");
  AppLanguage::apply(originalLanguage, false);
  std::fprintf(stderr, "Quality comparison UI smoke: %s\n", passed ? "PASS" : "FAIL");
  return passed;
}
} // namespace gsw
