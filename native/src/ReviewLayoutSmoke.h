// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "AppLanguage.h"
#include "AppTheme.h"
#include "NativeViewport.h"
#include "ReconstructionReviewDialog.h"
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPlainTextEdit>
#include <QScrollArea>
#include <QScrollBar>
#include <QTableView>
#include <QToolButton>
#include <cstdio>
#include <algorithm>

namespace gsw::reviewsmoke {

// Check the actual scroll viewport, not just QTableView::isVisible(): the
// outer scroll area may clip a table that has plenty of space internally.
inline int visibleRows(QTableView &table, QWidget &outer) {
  const auto *body = table.viewport();
  const QRect page = body->rect().intersected(QRect(body->mapFrom(&outer, QPoint()), outer.size()));
  int rows = 0;
  for (int i = 0; i < table.model()->rowCount(); ++i) {
    const auto cell = table.visualRect(table.model()->index(i, 0));
    if (cell.isValid() && page.contains(cell) && cell.height() >= table.fontMetrics().height()) ++rows;
  }
  return rows;
}

// Scroll each section into view, preserving real padding and selection ink.
// No column is resized to produce the evidence.
inline bool inspectHeaders(QTableView &table, const QString &evidence = {}) {
  auto *header = table.horizontalHeader();
  auto *bar = table.horizontalScrollBar();
  const int original = bar->value();
  bool fit = header->count() == 6 && header->isVisible();
  QFont font = header->font();
  font.setBold(true);
  const QFontMetrics metrics(font);
  QImage strip;
  if (!evidence.isEmpty()) {
    strip = QImage(header->length(), header->viewport()->height(), QImage::Format_RGB32);
    strip.fill(Qt::transparent);
  }
  for (int i = 0; i < header->count(); ++i) {
    const auto title = table.model()->headerData(i, Qt::Horizontal).toString();
    const int width = header->sectionSize(i);
    const int required = std::max(header->sectionSizeHint(i), metrics.horizontalAdvance(title) + 8);
    if (title.isEmpty() || width < required || header->height() < metrics.height()) fit = false;
    if (strip.isNull()) continue;
    table.scrollTo(table.model()->index(0, i), QAbstractItemView::EnsureVisible);
    QApplication::processEvents();
    const QRect cell(header->sectionViewportPosition(i), 0, width, strip.height());
    if (!header->viewport()->rect().contains(cell)) fit = false;
    QPainter painter(&strip);
    painter.drawPixmap(header->sectionPosition(i), 0, header->viewport()->grab(cell));
  }
  bar->setValue(original);
  return evidence.isEmpty() ? fit : strip.save(evidence) && fit;
}

inline bool exercise(ReconstructionReviewDialog &dialog, QTableView &table, NativeViewport &view,
                     QComboBox &filter, QComboBox &groups, const QString &directory) {
  auto *outer = dialog.findChild<QScrollArea *>();
  auto *summary = dialog.findChild<QLabel *>(QStringLiteral("reviewSummary"));
  auto *search = dialog.findChild<QLineEdit *>(QStringLiteral("reviewSearch"));
  auto *toggle = dialog.findChild<QToolButton *>(QStringLiteral("reviewDiagnosticsToggle"));
  auto *diagnostics = dialog.findChild<QPlainTextEdit *>(QStringLiteral("reviewDiagnostics"));
  if (!outer || !summary || !search || !QDir().mkpath(directory)) return false;
  const auto report = dialog.report();
  const auto group = groups.currentData();
  const auto target = view.viewTarget();
  // Both registered files share the same basename but not the same ID.
  search->setText(QStringLiteral("frame0.png"));
  table.setCurrentIndex(table.model()->index(1, 0));
  table.selectRow(1);
  const auto currentId = [&] {
    return table.currentIndex().siblingAtColumn(0).data(Qt::UserRole).toJsonObject().value(QStringLiteral("id"));
  };
  const auto id = currentId();
  const auto preserved = [&] {
    return !dialog.busy() && dialog.report() == report && view.viewTarget() == target &&
        table.model()->rowCount() == 2 && table.currentIndex().row() == 1 && id.isString() && currentId() == id &&
        groups.currentData() == group && filter.currentData() == QStringLiteral("registered") &&
        search->text() == QStringLiteral("frame0.png");
  };
  const auto settle = [&] {
    QApplication::processEvents();
    QApplication::processEvents();
  };
  const auto space = [&] {
    for (const auto type : {QEvent::KeyPress, QEvent::KeyRelease}) {
      QKeyEvent event(type, Qt::Key_Space, Qt::NoModifier, QStringLiteral(" "));
      QApplication::sendEvent(toggle, &event);
    }
    settle();
  };
  const bool located = !dialog.busy() && summary->text().contains(QLatin1Char('9')) &&
      summary->text().contains(QLatin1Char('7'));
  bool good = located && preserved();
  for (const auto theme : {UiTheme::Light, UiTheme::Dark}) {
    AppTheme::applyTheme(*qApp, theme, false);
    for (const auto &locale : AppLanguage::supported()) {
      if (!AppLanguage::apply(locale, false)) return false;
      for (const int percent : {90, 100, 110, 125, 150}) {
        const auto tag = QStringLiteral("%1-%2-%3").arg(locale,
            theme == UiTheme::Light ? QStringLiteral("light") : QStringLiteral("dark")).arg(percent);
        const auto prefix = QDir(directory).filePath(tag);
        const auto capture = [&](int width, const QString &name) {
          dialog.resize(width, 740);
          settle();
          return dialog.size() == QSize(width, 740) && dialog.grab().save(prefix + name);
        };
        AppTheme::apply(*qApp, percent, false);
        if (!capture(1080, QStringLiteral("-wide.png"))) return false;
        const bool wide = inspectHeaders(table);
        if (!capture(560, QStringLiteral("-narrow.png"))) return false;
        const int rows = visibleRows(table, *outer->viewport());
        const bool narrow = inspectHeaders(table, prefix + QStringLiteral("-headers.png"));
        bool keys = false;
        if (toggle && diagnostics) {
          toggle->setFocus(Qt::TabFocusReason);
          space();
          keys = toggle->isChecked() && diagnostics->isVisible() && preserved() &&
              diagnostics->isReadOnly() && diagnostics->toPlainText().contains(QStringLiteral("too_few_views")) &&
              diagnostics->toPlainText().contains(QDir::toNativeSeparators(report.value(QStringLiteral("dataset")).toString()));
          if (percent == 150 && !dialog.grab().save(prefix + QStringLiteral("-expanded.png"))) return false;
          space();
          keys = keys && !toggle->isChecked() && !diagnostics->isVisible() && preserved();
        }
        const bool manual = percent == 150 && theme == UiTheme::Dark && locale == AppLanguage::supported().last();
        const int userWidth = table.columnWidth(0) + 19;
        if (manual) table.setColumnWidth(0, userWidth);
        if (!capture(1080, QStringLiteral("-restored.png"))) return false;
        const bool restored = (!manual || table.columnWidth(0) == userWidth) && inspectHeaders(table) && preserved();
        std::fprintf(stderr, "REVIEW_LAYOUT %s wideHeaders=%d narrowHeaders=%d rows=%d keys=%d restored=%d located=%d\n",
                     qPrintable(tag), wide, narrow, rows, keys, restored, located);
        good &= wide && narrow && rows == 2 && keys && restored;
      }
    }
  }
  std::fprintf(stderr, "REVIEW_LAYOUT %s\n", good ? "PASS" : "FAIL");
  return good;
}
} // namespace gsw::reviewsmoke
