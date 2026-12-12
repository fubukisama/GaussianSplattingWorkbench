#pragma once

#include "MainWindow.h"

#include <QAction>
#include <QApplication>
#include <QDebug>
#include <QDir>
#include <QDockWidget>
#include <QEvent>
#include <QEventLoop>
#include <QFontMetrics>
#include <QHeaderView>
#include <QLabel>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QScrollArea>
#include <QScrollBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextDocument>
#include <QTreeWidget>

namespace gsw {

// Uses the imported fixture and the normal, visible window in isolated settings.
// Sample the live defaults *before* any splitter edits or layout reset.
inline bool checkAdaptiveDocks(MainWindow &window, const QDir &out, const QString &id) {
  auto *left = window.findChild<QDockWidget *>(QStringLiteral("projectDock"));
  auto *right = window.findChild<QDockWidget *>(QStringLiteral("inspectorDock"));
  auto *bottom = window.findChild<QDockWidget *>(QStringLiteral("taskDock"));
  auto *tree = window.findChild<QTreeWidget *>(QStringLiteral("projectTree"));
  auto *panel = window.findChild<QWidget *>(QStringLiteral("inspectorPanel"));
  auto *scroll = right ? qobject_cast<QScrollArea *>(right->widget()) : nullptr;
  auto *tabs = bottom ? qobject_cast<QTabWidget *>(bottom->widget()) : nullptr;
  auto *table = window.findChild<QTableWidget *>(QStringLiteral("taskRecords"));
  auto *console = window.findChild<QPlainTextEdit *>(QStringLiteral("taskConsole"));
  auto *monitor = window.findChild<QScrollArea *>(QStringLiteral("trainingMonitorScroll"));
  auto *title = monitor ? monitor->findChild<QLabel *>(QStringLiteral("trainingTaskTitle")) : nullptr;
  auto *progress = monitor ? monitor->findChild<QProgressBar *>() : nullptr;
  auto *reset = window.findChild<QAction *>(QStringLiteral("resetLayoutAction"));
  auto *view = window.centralWidget();
  if (!left || !right || !bottom || !tree || !panel || !scroll || !tabs || tabs->count() != 3 ||
      !table || !console || !title || !progress || !reset || !view || !window.isVisible()) {
    qCritical() << "ADAPTIVE_DOCK missing workbench controls" << id;
    return false;
  }
  bool ok = true;
  const auto check = [&](bool pass, const char *reason) {
    if (!pass) {
      qCritical() << "ADAPTIVE_DOCK FAIL" << id << window.size() << reason;
      ok = false;
    }
  };
  const auto flush = [] {
    QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
    QApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
  };
  const auto capture = [&](QWidget *widget, const QString &name) {
    check(widget->grab().save(out.filePath(id + QStringLiteral("-dock-") + name +
                                          QStringLiteral(".png"))), "write evidence");
  };
  const int initialTab = tabs->currentIndex();
  const QSize initial = window.size();
  const auto inspect = [&](bool compact) {
    tabs->setCurrentIndex(0);
    flush();
    check(left->isVisible() && right->isVisible() && bottom->isVisible() &&
          view->width() * 100 >= window.width() * 36 && view->height() * 100 >= window.height() * 26,
          "visible sidebars leave a usable viewport");
    check(scroll->horizontalScrollBar()->maximum() == 0 && panel->width() <= scroll->viewport()->width(),
          "inspector fits without horizontal scrolling");
    bool sceneFile = false;
    for (const auto *label : panel->findChildren<QLabel *>()) {
      const auto fm = label->fontMetrics();
      const int neededHeight = label->wordWrap() ? label->heightForWidth(label->width()) : fm.height();
      if (label->height() < neededHeight ||
          (!label->wordWrap() && label->width() < fm.horizontalAdvance(label->text()))) {
        qWarning() << label->objectName() << label->geometry() << "needed height" << neededHeight;
        check(false, "inspector label clipped");
      }
      if (label->property("gswValueRole").toString() == QStringLiteral("sceneFile")) {
        sceneFile = label->wordWrap() && !label->toolTip().isEmpty() &&
                    label->text() == label->toolTip() && label->height() >= fm.height() * 2;
      }
    }
    check(sceneFile, "full source path wraps and remains available");
    auto *root = tree->topLevelItem(0);
    bool foundModel = false;
    for (int i = 0; root && i < root->childCount(); ++i) {
      auto *section = root->child(i);
      const int need = tree->fontMetrics().horizontalAdvance(section->text(0)) +
                       tree->iconSize().width() + 6;
      check(tree->columnWidth(0) - 2 * tree->indentation() >= need,
            "project section caption fits next to icon");
      for (int j = 0; j < section->childCount(); ++j) {
        auto *item = section->child(j);
        if (item->data(0, Qt::UserRole + 2).toString().isEmpty()) continue;
        foundModel = section->isExpanded() && !item->text(0).isEmpty() &&
                     !item->toolTip(0).isEmpty() && !item->toolTip(1).isEmpty() &&
                     tree->columnWidth(1) >= tree->iconSize().width();
      }
    }
    check(foundModel && tree->horizontalScrollBar()->maximum() == 0, "model and visibility cell");
    const int rows = table->viewport()->height();
    check(table->isVisible() && table->horizontalHeader()->isVisible() &&
          rows >= table->verticalHeader()->defaultSectionSize(), "task header plus one complete row");
    if (!compact) {
      capture(left, QStringLiteral("project"));
      capture(bottom, QStringLiteral("tasks"));
    }
    capture(right, compact ? QStringLiteral("narrow") : QStringLiteral("inspector"));
    tabs->setCurrentIndex(1);
    flush();
    const auto shown = [&](const QWidget *part) {
      return part->isVisible() && monitor->viewport()->rect().contains(
          QRect(part->mapTo(monitor->viewport(), QPoint()), part->size()));
    };
    check(shown(title) && shown(progress), "monitor title and progress visible together");
    if (!compact) capture(bottom, QStringLiteral("monitor"));
    tabs->setCurrentIndex(2);
    flush();
    check(console->isVisible() && console->document()->blockCount() >= 2 &&
          console->viewport()->height() >= console->fontMetrics().lineSpacing() * 2,
          "log viewport shows at least two real lines");
    if (!compact) capture(bottom, QStringLiteral("log"));
    qInfo() << "ADAPTIVE_DOCK" << id << window.size() << "center" << view->size()
            << "sides" << left->width() << right->width() << "inspector overflow"
            << scroll->horizontalScrollBar()->maximum() << "task/header-body" << bottom->height()
            << rows << "log body" << console->viewport()->height();
    tabs->setCurrentIndex(initialTab);
    flush();
  };
  inspect(false);
  window.resize(940, 620);
  flush();
  check(window.width() < initial.width() && window.height() < initial.height(),
        "window actually shrinks");
  inspect(true);
  window.resize(initial);
  flush();
  check(window.size() == initial, "restore window after shrink");

  // Use the same public splitter sizing path as a saved or customized layout.
  const int side = right->width() + 34;
  const int tray = bottom->height() + 32;
  window.resizeDocks({right}, {side}, Qt::Horizontal);
  window.resizeDocks({bottom}, {tray}, Qt::Vertical);
  flush();
  const auto checkManual = [&] {
    qInfo() << "ADAPTIVE_DOCK manual" << id << window.size() << "expected" << side << tray
            << "actual" << right->width() << bottom->height();
    check(qAbs(right->width() - side) <= 2 && qAbs(bottom->height() - tray) <= 2,
          "manual side and task sizes survive a normal window resize");
  };
  checkManual();
  window.resize(initial - QSize(48, 32));
  flush();
  checkManual();
  window.resize(initial);
  flush();
  checkManual();
  reset->trigger();
  flush();
  return ok;
}

} // namespace gsw
