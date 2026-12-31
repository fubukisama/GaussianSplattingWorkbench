#include "QualityMeasurementSmokeTest.h"
#include "QualityMeasurementDialog.h"
#include "RecoveryStore.h"
#include "QualityComparisonDialog.h"
#include "AppLanguage.h"
#include "BackendLocator.h"
#include "../tests/UiFormVisualProbe.h"

#include <QApplication>
#include <QCryptographicHash>
#include <QColor>
#include <QDir>
#include <QElapsedTimer>
#include <QEvent>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QFontMetrics>
#include <QHeaderView>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPointer>
#include <QPixmap>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QStringList>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QWindow>
#include <cmath>
#include <cstdio>
#include <functional>

namespace gsw {
namespace {
bool waitFor(const std::function<bool()> &condition) {
  QElapsedTimer timer;
  timer.start();
  while (!condition() && timer.elapsed() < 20000) {
    QEventLoop loop;
    QTimer::singleShot(10, &loop, &QEventLoop::quit);
    loop.exec();
    // This smoke runs synchronously in an outer event-loop callback. Nested
    // loops do not dispatch deleteLater() posted at that outer loop level.
    // Deliver its deferred deletes here, as the real application's return to
    // the owning loop would, without changing the production dialog lifetime.
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
  }
  return condition();
}
QByteArray digest(const QString &path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) return {};
  return QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256);
}
bool writeJson(const QString &path, const QJsonObject &object) {
  QFile file(path);
  return file.open(QIODevice::WriteOnly | QIODevice::NewOnly) &&
      file.write(QJsonDocument(object).toJson()) > 0;
}

// Measure the exposed table, including its outer scroll page, without resizing
// any section to obtain a pass. Selection can make header labels bold.
bool readableColumns(QScrollArea &page, QTableWidget &table, const QStringList &titles, bool narrow) {
  auto *header = table.horizontalHeader();
  auto *bar = table.horizontalScrollBar();
  if (!header->isVisible() || table.rowCount() != 1 || header->count() != titles.size()) return false;
  const int pageX = page.horizontalScrollBar()->value();
  const int pageY = page.verticalScrollBar()->value();
  const int savedX = bar->value();
  const int savedY = table.verticalScrollBar()->value();
  // Reveal the whole table, not just the current cell's input-method rectangle.
  page.verticalScrollBar()->setValue(table.mapTo(page.widget(), table.rect().center()).y()
                                      - page.viewport()->height() / 2);
  bar->setValue(bar->minimum());
  QApplication::processEvents();
  QFont label = header->font();
  label.setBold(true);
  const QFontMetrics ink(label);
  const QRect pageRect = page.viewport()->rect();
  const QRect barRect(bar->mapTo(page.viewport(), QPoint()), bar->size());
  const bool scrollable = bar->isVisible() && bar->maximum() > bar->minimum() &&
      barRect.isValid() && pageRect.contains(barRect);
  bool ok = !narrow || scrollable;
  for (int column = 0; column < header->count(); ++column) {
    const auto index = table.model()->index(0, column);
    table.scrollTo(index, QAbstractItemView::EnsureVisible);
    QApplication::processEvents();
    const QString title = table.model()->headerData(column, Qt::Horizontal).toString();
    const QRect section(header->sectionViewportPosition(column), 0,
                        header->sectionSize(column), header->viewport()->height());
    const QRect onPage(header->viewport()->mapTo(page.viewport(), section.topLeft()), section.size());
    const QRect cell = table.visualRect(index).intersected(table.viewport()->rect());
    const QRect cellOnPage(table.viewport()->mapTo(page.viewport(), cell.topLeft()), cell.size());
    const int required = qMax(header->sectionSizeHint(column), ink.horizontalAdvance(title) + 8);
    const bool fits = title == titles.at(column) && section.width() >= required &&
        section.height() >= ink.height() && header->viewport()->rect().contains(section) &&
        pageRect.contains(onPage) && pageRect.contains(cellOnPage) && cell.width() >= section.width() - 1 &&
        cell.height() >= table.fontMetrics().height();
    std::fprintf(stderr, "QUALITY_COLUMNS %s %s narrow=%d col=%d x=%d w=%d need=%d viewport=%d scroll=%d/%d fit=%d\n",
        qPrintable(table.objectName()), qPrintable(AppLanguage::current()), narrow, column, section.x(),
        section.width(), required, table.viewport()->width(), bar->value(), bar->maximum(), fits);
    ok = fits && ok;
  }
  ok = ok && (!narrow || bar->value() > bar->minimum());
  bar->setValue(savedX);
  table.verticalScrollBar()->setValue(savedY);
  page.horizontalScrollBar()->setValue(pageX);
  page.verticalScrollBar()->setValue(pageY);
  return ok;
}
} // namespace

bool runQualityMeasurementSmokeTest() {
  bool passed = true;
  const bool visualForms = !qEnvironmentVariable("GSW_UI_SURFACE_EVIDENCE").isEmpty();
  struct RestoreLanguage {
    QString language = AppLanguage::current();
    QLocale locale;
    ~RestoreLanguage() { AppLanguage::apply(language, false); QLocale::setDefault(locale); }
  } restore;
  const auto check = [&](const bool value, const char *message) {
    std::fprintf(stderr, "Quality measurement %s: %s\n", value ? "PASS" : "FAIL", message);
    std::fflush(stderr);
    passed = passed && value;
    return value;
  };
  const QString root = BackendLocator::findRepositoryRoot(QCoreApplication::applicationDirPath(),
      qEnvironmentVariable("GSW_BACKEND_ROOT"));
  QString python = qEnvironmentVariable("GSW_QUALITY_TEST_PYTHON");
  if (python.isEmpty()) python = BackendLocator::findGaussianPython(root);
  QTemporaryDir fixture;
  if (!check(!root.isEmpty() && !python.isEmpty() && fixture.isValid(),
      "real Python, producer source and an isolated workspace are available")) return false;
  const QString reference = QDir(fixture.path()).filePath(QStringLiteral("reference.png"));
  const QString render = QDir(fixture.path()).filePath(QStringLiteral("render.png"));
  const QString manifest = QDir(fixture.path()).filePath(QStringLiteral("pairs.json"));
  QImage image(16, 16, QImage::Format_RGB888);
  image.fill(QColor(127, 127, 127));
  const bool referenceSaved = image.save(reference, "PNG");
  image.fill(QColor(128, 128, 128));
  if (!check(referenceSaved && image.save(render, "PNG") && writeJson(manifest,
      {{"version", 1}, {"views", QJsonArray{QJsonObject{{"id", "fixture-view"},
          {"reference", "reference.png"}, {"render", "render.png"}}}}}),
      "real RGB PNG pairs and an explicit relative-path manifest are written")) return false;
  const QByteArray referenceHash = digest(reference), renderHash = digest(render), manifestHash = digest(manifest);
  QualityMeasurementDialog dialog(python, root, fixture.path(), QProcessEnvironment::systemEnvironment());
  dialog.setManifestPath(manifest);
  dialog.show(); // Ordinary smoke does not activate; the opt-in native matrix owns activation on CI.
  if (!check(waitFor([&] { return dialog.windowHandle() && dialog.windowHandle()->isExposed(); }),
      "the actual test-owned measurement dialog is exposed")) return false;
  auto *start = dialog.findChild<QPushButton *>(QStringLiteral("qualityMeasureStart"));
  auto *baseline = dialog.findChild<QPushButton *>(QStringLiteral("qualityUseAsBaseline"));
  auto *candidate = dialog.findChild<QPushButton *>(QStringLiteral("qualityUseAsCandidate"));
  auto *table = dialog.findChild<QTableWidget *>(QStringLiteral("qualityMeasuredViews"));
  if (!check(start && baseline && candidate && table,
      "measurement and explicit baseline/candidate selection are public controls")) return false;
  int selected = 0;
  QString selectedPath;
  bool selectedBaseline = true;
  QObject::connect(&dialog, &QualityMeasurementDialog::reportChosen, &dialog,
      [&](const QString &path, const bool asBaseline) { ++selected; selectedPath = path; selectedBaseline = asBaseline; });
  check(!baseline->isEnabled() && !candidate->isEnabled(), "no report can be selected before measurement");
  start->click();
  check(dialog.isRunning(), "the real CPU producer starts asynchronously");
  if (!check(waitFor([&] { return !dialog.isRunning(); }), "the actual image measurement helper completes")) return false;
  const auto report = dialog.measurementReport();
  const auto metrics = report.value(QStringLiteral("metrics")).toObject();
  check(std::abs(metrics.value(QStringLiteral("psnr")).toDouble() - 48.1308036087) < 0.000001 &&
      metrics.value(QStringLiteral("ssim")).toDouble() > .99 && table->rowCount() == 1,
      "one-byte RGB difference produces the independently known PSNR and a visible measured SSIM row");
  check(report.value(QStringLiteral("split")) == QStringLiteral("unverified") &&
      !report.value(QStringLiteral("evidence")).toObject().value(QStringLiteral("held_out_verified")).toBool(),
      "unproven view provenance never becomes independent validation");
  check(selected == 0 && QFileInfo(dialog.reportPath()).isFile(),
      "the fresh workspace report persists without automatically filling a comparison input");
  candidate->click();
  check(selected == 1 && !selectedBaseline && selectedPath == dialog.reportPath(),
      "only an explicit user candidate selection publishes the measured report path");
  baseline->click();
  check(selected == 2 && selectedBaseline, "the user can explicitly choose the same measurement as a baseline");
  const QString changedReport = dialog.reportPath();
  const QByteArray trustedReportHash = digest(changedReport);
  QFile changed(changedReport);
  if (!check(changed.open(QIODevice::ReadOnly), "the test can reopen its own adopted report")) return false;
  auto edited = changed.readAll();
  changed.close();
  if (!check(edited.endsWith('\n'), "the CPU report has a terminal newline")) return false;
  edited.back() = ' ';
  if (!check(QJsonDocument::fromJson(edited).object() == report &&
      changed.open(QIODevice::WriteOnly | QIODevice::Truncate) && changed.write(edited) == edited.size(),
      "the test changes only whitespace, keeping report length and JSON values intact")) return false;
  changed.close();
  const QByteArray changedHash = digest(changedReport);
  candidate->click();
  check(changedHash != trustedReportHash && selected == 3 && !selectedBaseline && selectedPath != changedReport &&
      QFileInfo(selectedPath).isFile() && digest(selectedPath) == trustedReportHash && digest(changedReport) == changedHash,
      "repeated adoption republishes a fresh trusted report instead of using or overwriting externally modified bytes");
  const QString deletedReport = dialog.reportPath();
  if (!check(QFile::remove(deletedReport), "the test can externally delete only its own adopted report")) return false;
  baseline->click();
  check(selected == 4 && selectedBaseline && selectedPath != deletedReport &&
      QFileInfo(selectedPath).isFile() && digest(selectedPath) == trustedReportHash,
      "repeated adoption never emits a deleted cached path and republishes the retained measurement freshly");
  const QJsonObject retainedReport = dialog.measurementReport();
  const int retainedSelectionCount = selected;
  const QString retainedPath = dialog.reportPath();
  const QByteArray retainedHash = digest(retainedPath);
  const auto capture = [&](QWidget &window, const QString &name) {
    const QString output = qEnvironmentVariable("GSW_SMOKE_OUTPUT_DIR");
    if (output.isEmpty()) return;
    QApplication::processEvents();
    const QString directory = QDir(output).filePath(QStringLiteral("quality-measurement"));
    check(QDir().mkpath(directory) && window.grab().save(QDir(directory).filePath(name + QStringLiteral(".png"))),
        "the remote acceptance captures the actual translated quality controls");
  };
  auto *summary = dialog.findChild<QLabel *>(QStringLiteral("qualityMeasurementSummary"));
  for (const QString &language : AppLanguage::supported()) {
    AppLanguage::apply(language, false);
    const QString title = language == QStringLiteral("zh_CN") ? QString::fromUtf8("图像质量实测")
        : language == QStringLiteral("ja_JP") ? QString::fromUtf8("画像品質の測定") : QString::fromUtf8("Image Quality Measurement");
    const QString noProof = language == QStringLiteral("zh_CN") ? QString::fromUtf8("独立验证：未提供")
        : language == QStringLiteral("ja_JP") ? QString::fromUtf8("独立検証：未提供") : QString::fromUtf8("Independent validation: not provided");
    check(dialog.windowTitle() == title && summary && summary->text().contains(noProof) &&
        dialog.measurementReport() == retainedReport && dialog.manifestPath() == manifest &&
        dialog.reportPath() == retainedPath && selected == retainedSelectionCount,
        "all three live languages retain measurements, the manifest and explicit selection without claiming validation");
    capture(dialog, language + QStringLiteral("-manifest"));
  }
  if (visualForms) {
    check(!dialog.isRunning() && !dialog.measurementReport().isEmpty() && digest(reference).size() == 32 &&
        digest(render).size() == 32 && digest(manifest).size() == 32 && digest(dialog.reportPath()).size() == 32,
        "native matrix begins with completed measured values and readable original and adopted-report bytes");
    const auto snapshot = [&]() {
      return QJsonObject{{"measurementReport", dialog.measurementReport()},
          {"manifestPath", dialog.manifestPath()}, {"reportPath", dialog.reportPath()},
          {"isRunning", dialog.isRunning()}, {"selectionCount", selected},
          {"selectedPath", selectedPath}, {"selectedAsBaseline", selectedBaseline},
          {"referenceSha256", QString::fromLatin1(digest(reference).toHex())},
          {"renderSha256", QString::fromLatin1(digest(render).toHex())},
          {"manifestSha256", QString::fromLatin1(digest(manifest).toHex())},
          {"adoptedReportSha256", QString::fromLatin1(digest(dialog.reportPath()).toHex())}};
    };
    check(tests::captureUiFormMatrix(visualForms, dialog, QStringLiteral("quality-measurement-completed"),
        QSize(1000, 760), QSize(680, 620), snapshot),
        "native three-language light/dark wide/narrow evidence preserves measurements, explicit adoption and all original bytes");
  }
  check(digest(reference) == referenceHash && digest(render) == renderHash && digest(manifest) == manifestHash,
      "measurement leaves all original image and manifest bytes unchanged");
  dialog.close();
  check(QFileInfo(retainedPath).isFile() && digest(retainedPath) == retainedHash &&
      QDir::fromNativeSeparators(retainedPath).contains(QStringLiteral("/.gsw/quality/measurements/")),
      "an explicitly selected immutable workspace report survives closing its measurement window");
  RecoveryStore recovery(fixture.path());
  QString recoveryError;
  const auto disposable = recovery.beginWorkspace(QStringLiteral("quality-measurement-storage"), &recoveryError);
  check(disposable.has_value() && recovery.discardWorkspace(*disposable, &recoveryError) &&
      QFileInfo(retainedPath).isFile() && digest(retainedPath) == retainedHash,
      "discarding a disposable project leaves adopted reports in the application storage base intact");

  QualityComparisonDialog comparison(python, root, fixture.path(), QProcessEnvironment::systemEnvironment());
  comparison.setReportPaths(QStringLiteral("original-baseline.json"), QStringLiteral("original-candidate.json"));
  comparison.show();
  auto *measureImages = comparison.findChild<QPushButton *>(QStringLiteral("qualityMeasureImagesButton"));
  auto *comparisonBaseline = comparison.findChild<QLineEdit *>(QStringLiteral("qualityBaselinePath"));
  auto *comparisonCandidate = comparison.findChild<QLineEdit *>(QStringLiteral("qualityCandidatePath"));
  if (!check(measureImages && comparisonBaseline && comparisonCandidate,
      "the comparison window exposes an explicit image-measurement action")) return false;
  measureImages->click();
  QPointer<QualityMeasurementDialog> child = comparison.findChild<QualityMeasurementDialog *>();
  if (!check(child && waitFor([&] { return child->isVisible(); }),
      "only invoking the public comparison action opens its measurement window")) return false;
  child->setManifestPath(manifest);
  child->findChild<QPushButton *>(QStringLiteral("qualityMeasureStart"))->click();
  if (!check(waitFor([&] { return !child->isRunning(); }) && !child->measurementReport().isEmpty(),
      "the comparison workflow executes the same real CPU producer")) return false;
  check(comparisonBaseline->text() == QStringLiteral("original-baseline.json") &&
      comparisonCandidate->text() == QStringLiteral("original-candidate.json"),
      "finishing measurement never silently replaces either comparison input");
  child->findChild<QPushButton *>(QStringLiteral("qualityUseAsCandidate"))->click();
  const QString publishedCandidate = child->reportPath();
  child->close();
  check(waitFor([&] { return child.isNull(); }),
      "closing the measurement child actually destroys its test-owned window");
  check(QFileInfo(publishedCandidate).isFile(),
      "the explicitly adopted candidate persists after measurement child deletion");
  check(comparisonBaseline->text() == QStringLiteral("original-baseline.json") &&
      QDir::fromNativeSeparators(comparisonCandidate->text()) == QDir::fromNativeSeparators(publishedCandidate),
      "explicit candidate adoption fills only the chosen comparison input");

  measureImages->click();
  child = comparison.findChild<QualityMeasurementDialog *>();
  if (!check(!child.isNull(), "a new explicit measurement can be started without reopening the parent")) return false;
  child->setManifestPath(manifest);
  child->findChild<QPushButton *>(QStringLiteral("qualityMeasureStart"))->click();
  check(child->isRunning(), "the actual helper can be cancelled while starting asynchronously");
  child->findChild<QPushButton *>(QStringLiteral("qualityMeasureCancel"))->click();
  check(waitFor([&] { return !child->isRunning(); }) && child->measurementReport().isEmpty() &&
      comparisonCandidate->text() == QDir::toNativeSeparators(publishedCandidate) && digest(retainedPath) == retainedHash,
      "cancelling discards only the new temporary measurement and preserves prior adopted reports and inputs");
  child->findChild<QPushButton *>(QStringLiteral("qualityMeasureStart"))->click();
  comparison.close();
  check(waitFor([&] { return !comparison.isVisible() && (!child || !child->isRunning()); }),
      "closing the parent while measuring cancels its owned CPU helper before closing");
  check(digest(reference) == referenceHash && digest(render) == renderHash && digest(manifest) == manifestHash,
      "cancellation, language changes and parent close preserve every original fixture byte");

  const QString referenceFolder = QDir(fixture.path()).filePath(QStringLiteral("references"));
  const QString renderFolder = QDir(fixture.path()).filePath(QStringLiteral("renders"));
  QDir().mkpath(QDir(referenceFolder).filePath(QStringLiteral("nested")));
  QDir().mkpath(renderFolder);
  image.fill(QColor(127, 127, 127));
  image.save(QDir(referenceFolder).filePath(QStringLiteral("view.png")), "PNG");
  image.save(QDir(referenceFolder).filePath(QStringLiteral("nested/not-a-top-level-pair.png")), "PNG");
  image.fill(QColor(128, 128, 128));
  image.save(QDir(renderFolder).filePath(QStringLiteral("view.png")), "PNG");
  QualityMeasurementDialog folders(python, root, fixture.path(), QProcessEnvironment::systemEnvironment());
  folders.setPairedFolders(referenceFolder, renderFolder);
  folders.show();
  auto *pairs = folders.findChild<QTableWidget *>(QStringLiteral("qualityImagePairs"));
  auto *folderStart = folders.findChild<QPushButton *>(QStringLiteral("qualityMeasureStart"));
  auto *refreshPairs = folders.findChild<QPushButton *>(QStringLiteral("qualityRefreshPairs"));
  if (!check(pairs && folderStart && refreshPairs && folderStart->isEnabled() && pairs->rowCount() == 1,
      "folder mode exposes the actual exact-name pair list without recursively including nested images")) return false;
  pairs->selectRow(0);
  folderStart->click();
  auto *progress = folders.findChild<QProgressBar *>(QStringLiteral("qualityMeasurementProgress"));
  check(folders.isRunning() && progress && progress->maximum() == 1 && progress->value() == 0,
      "the confirmed folder total is visible before the first image completes");
  check(waitFor([&] { return !folders.isRunning(); }) &&
      folders.measurementReport().value(QStringLiteral("evidence")).toObject()
          .value(QStringLiteral("views")).toArray().size() == 1,
      "folder selection generates an explicit manifest for the same real CPU measurement path");
  check(pairs->selectionModel()->isSelected(pairs->model()->index(0, 0)),
      "the selected image pair survives real helper progress and measurement completion");
  const auto folderReport = folders.measurementReport();
  auto *referenceField = folders.findChild<QLineEdit *>(QStringLiteral("qualityReferenceFolder"));
  auto *folderViews = folders.findChild<QTableWidget *>(QStringLiteral("qualityMeasuredViews"));
  auto *page = folders.findChild<QScrollArea *>();
  if (!check(page && folderViews && folderViews->rowCount() == 1 &&
      waitFor([&] { return folders.windowHandle() && folders.windowHandle()->isExposed(); }),
      "the real completed folder dialog exposes both measurement tables")) return false;
  folderViews->setCurrentCell(0, 2, QItemSelectionModel::ClearAndSelect);
  const QSize originalSize = folders.size();
  const auto retained = [&] {
    for (int column = 1; column < folderViews->columnCount(); ++column) {
      const auto *item = folderViews->item(0, column);
      if (!item || item->text().isEmpty() ||
          folderViews->columnWidth(column) < folderViews->fontMetrics().horizontalAdvance(item->text()) + 6)
        return false;
    }
    return !folders.isRunning() && folders.measurementReport() == folderReport &&
        pairs->selectionModel()->isRowSelected(0, QModelIndex()) &&
        folderViews->currentIndex() == folderViews->model()->index(0, 2) &&
        folderViews->selectionModel()->isSelected(folderViews->currentIndex()) &&
        folderViews->model()->index(0, 0).data().toString() == QStringLiteral("view.png") &&
        pairs->model()->index(0, 1).data(Qt::ToolTipRole).toString() ==
            QDir::toNativeSeparators(QDir(referenceFolder).filePath(QStringLiteral("view.png"))) &&
        pairs->model()->index(0, 2).data(Qt::ToolTipRole).toString() ==
            QDir::toNativeSeparators(QDir(renderFolder).filePath(QStringLiteral("view.png")));
  };
  for (const QString &language : AppLanguage::supported()) {
    check(AppLanguage::apply(language, false), "the selected measurement language is applied live");
    check(referenceField && referenceField->text() == referenceFolder && pairs->rowCount() == 1 &&
        folders.measurementReport() == folderReport && pairs->selectionModel()->isSelected(pairs->model()->index(0, 0)),
        "live language changes preserve folder choices, the exact pairing list and measured values");
    capture(folders, language + QStringLiteral("-folders"));
    const QStringList labels = QString::fromUtf8(language == QStringLiteral("zh_CN")
        ? "视图标识（原始标识）|参考图|渲染图|遮罩|图像尺寸|有效像素"
        : language == QStringLiteral("ja_JP")
            ? "ビュー ID（元の識別子）|参照画像|描画画像|マスク|画像寸法|有効画素"
            : "View ID (Original Identifier)|Reference Image|Rendered Image|Mask|Image Dimensions|Valid Pixels")
        .split(QLatin1Char('|'));
    const QStringList viewTitles{labels.at(0), labels.at(4), QStringLiteral("PSNR (dB)"),
                                 QStringLiteral("SSIM"), labels.at(5)};
    for (const bool narrow : {false, true}) {
      folders.resize(narrow ? 600 : 1000, 600);
      tests::settleUiForm();
      check(readableColumns(*page, *pairs, labels.mid(0, 4), narrow),
          "all four translated pairing headers fit and the mask column is reachable in a narrow table");
      check(readableColumns(*page, *folderViews, viewTitles, narrow),
          "all five translated result headers fit and valid pixels are reachable in a narrow table");
      check(retained(), "column navigation preserves full paths, selection, readable metrics and the report");
    }
    folders.resize(originalSize);
    tests::settleUiForm();
  }
  // Change non-flexible sections via the same public header API as a resize.
  // A language refresh may recreate the items, but must not discard the user's widths.
  const int renderWidth = pairs->columnWidth(2) + 48;
  const int psnrWidth = folderViews->columnWidth(2) + 48;
  check(pairs->horizontalHeader()->sectionResizeMode(2) == QHeaderView::Interactive &&
      folderViews->horizontalHeader()->sectionResizeMode(2) == QHeaderView::Interactive,
      "rendered image and PSNR columns allow manual adjustment");
  pairs->horizontalHeader()->resizeSection(2, renderWidth);
  folderViews->horizontalHeader()->resizeSection(2, psnrWidth);
  const auto widthsRetained = [&] {
    return pairs->columnWidth(2) == renderWidth && folderViews->columnWidth(2) == psnrWidth && retained();
  };
  folders.resize(600, 600);
  tests::settleUiForm();
  check(widthsRetained(), "narrowing the dialog keeps the chosen rendered-image and PSNR widths");
  const auto previousLanguage = AppLanguage::current();
  for (auto *grid : {pairs, folderViews}) grid->horizontalScrollBar()->setValue(1);
  check(AppLanguage::apply(QStringLiteral("en_US"), false), "change language after manual sizing");
  tests::settleUiForm();
  check(widthsRetained() && pairs->horizontalScrollBar()->value() == 1 &&
      folderViews->horizontalScrollBar()->value() == 1,
      "language change preserves both horizontal positions, manual widths and the measured result");
  check(AppLanguage::apply(previousLanguage, false), "restore the measurement language");
  folders.resize(originalSize);
  tests::settleUiForm();
  check(widthsRetained(), "restoring the dialog keeps manual widths without changing the reviewed pairs");
  const QString maskFolder = QDir(fixture.path()).filePath(QStringLiteral("masks"));
  QDir().mkpath(maskFolder);
  folders.setPairedFolders(referenceFolder, renderFolder, maskFolder);
  check(!folderStart->isEnabled(), "choosing a mask folder requires a matching mask for every reference");
  QImage mask(16, 16, QImage::Format_Grayscale8);
  mask.fill(255);
  mask.save(QDir(maskFolder).filePath(QStringLiteral("view.png")), "PNG");
  folders.setPairedFolders(referenceFolder, renderFolder, maskFolder);
  folderStart->click();
  const bool maskCompleted = waitFor([&] { return !folders.isRunning(); });
  const auto maskViews = folders.measurementReport().value(QStringLiteral("evidence")).toObject()
      .value(QStringLiteral("views")).toArray();
  check(maskCompleted && maskViews.size() == 1 && maskViews.first().toObject()
          .value(QStringLiteral("valid_pixels")).toInt() == 256,
      "an explicitly selected exact-name grayscale mask reaches the real pixel measurement path");
  const QString missing = QDir(referenceFolder).filePath(QStringLiteral("missing.png"));
  image.save(missing, "PNG");
  folders.setPairedFolders(referenceFolder, renderFolder);
  check(!folderStart->isEnabled() && folders.measurementReport().isEmpty(),
      "an unmatched reference disables measurement rather than silently using a partial subset");
  folders.startMeasurement();
  check(!folders.isRunning() && folders.measurementReport().isEmpty(),
      "the public start seam also refuses incomplete folder pairing");
  QFile::remove(missing); // This test owns only this fresh fixture file.
  refreshPairs->click();
  check(folderStart->isEnabled() && pairs->rowCount() == 1,
      "explicit refresh recovers complete pairing after files are repaired without changing folder text");
  const QString second = QDir(referenceFolder).filePath(QStringLiteral("second.png"));
  const QString secondRender = QDir(renderFolder).filePath(QStringLiteral("second.png"));
  if (!check(image.save(second, "PNG") && image.save(secondRender, "PNG"),
      "a second complete pair appears after the folder preview")) return false;
  folderStart->click();
  check(!folders.isRunning() && folders.measurementReport().isEmpty() && !folderStart->isEnabled(),
      "a pair added after preview cannot join the measurement without review");
  refreshPairs->click();
  check(pairs->rowCount() == 2 && folderStart->isEnabled(), "refresh includes both reviewed pairs");
  const QString renamed = QDir(referenceFolder).filePath(QStringLiteral("renamed.png"));
  if (!check(QFile::rename(second, renamed) && QFile::rename(secondRender,
      QDir(renderFolder).filePath(QStringLiteral("renamed.png"))), "rename a whole test pair")) return false;
  folderStart->click();
  check(!folders.isRunning() && folders.measurementReport().isEmpty() && !folderStart->isEnabled(),
      "an equal pair count cannot hide a change in view IDs");
  refreshPairs->click();
  if (!check(QFile::rename(renamed, QDir(fixture.path()).filePath(QStringLiteral("moved.png"))),
      "move a reviewed reference outside the test folder")) return false;
  folderStart->click();
  check(!folders.isRunning() && folders.measurementReport().isEmpty() && !folderStart->isEnabled(),
      "missing references cannot silently reduce the measured set");
  refreshPairs->click();
  folderStart->click();
  check(waitFor([&] { return !folders.isRunning(); }) &&
      folders.measurementReport().value(QStringLiteral("evidence")).toObject()
          .value(QStringLiteral("aggregate")).toObject().value(QStringLiteral("views")) == 1,
      "after explicit refresh only the newly reviewed set is measured");
  folders.close();
  std::fprintf(stderr, "Quality measurement UI smoke: %s\n", passed ? "PASS" : "FAIL");
  return passed;
}
} // namespace gsw
