#include "IconUiSmokeTest.h"

#include "AdaptiveDockSmoke.h"
#include "AdaptiveViewportSmoke.h"
#include "AppLanguage.h"
#include "AppTheme.h"
#include "MainWindow.h"
#include "NativeViewport.h"
#include "TransformGizmo.h"
#include "UiSurfaceEvidence.h"
#include "WorkbenchIcons.h"

#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QImage>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QScreen>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QToolTip>
#include <QtMath>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <utility>

namespace gsw {
namespace {
void settle(const int milliseconds = 60) {
  QEventLoop loop;
  QTimer::singleShot(milliseconds, &loop, &QEventLoop::quit);
  loop.exec(QEventLoop::ExcludeUserInputEvents);
}

void click(QWidget &widget, const QPointF &position) {
  const QPointF global = widget.mapToGlobal(position.toPoint());
  QMouseEvent move(QEvent::MouseMove, position, global, Qt::NoButton,
                    Qt::NoButton, Qt::NoModifier);
  QApplication::sendEvent(&widget, &move);
  QMouseEvent press(QEvent::MouseButtonPress, position, global, Qt::LeftButton,
                     Qt::LeftButton, Qt::NoModifier);
  QApplication::sendEvent(&widget, &press);
  QMouseEvent release(QEvent::MouseButtonRelease, position, global,
                       Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
  QApplication::sendEvent(&widget, &release);
  QToolTip::hideText();
  settle();
}

QAction *scaleCommand(MainWindow &window, const int percentage) {
  auto *display = window.findChild<QMenu *>(QStringLiteral("displaySettingsMenu"));
  if (!display) return nullptr;
  for (auto *action : display->findChildren<QAction *>()) {
    if (action->isCheckable() && action->data().typeId() == QMetaType::Int &&
        action->data().toInt() == percentage) return action;
  }
  return nullptr;
}

bool writeFixture(const QString &path) {
  QFile file(path);
  if (!file.open(QIODevice::WriteOnly)) return false;
  QByteArray data = "ply\nformat ascii 1.0\nelement vertex 8\nproperty float x\n"
      "property float y\nproperty float z\nproperty uchar red\nproperty uchar green\n"
      "property uchar blue\nelement face 6\nproperty list uchar int vertex_indices\nend_header\n";
  for (int vertex = 0; vertex < 8; ++vertex) {
    data += QStringLiteral("%1 %2 %3 210 80 180\n")
        .arg(vertex & 1 ? 0.5 : -0.5).arg(vertex & 2 ? 0.5 : -0.5)
        .arg(vertex & 4 ? 0.5 : -0.5).toUtf8();
  }
  data += "4 0 1 3 2\n4 4 6 7 5\n4 0 4 5 1\n4 2 3 7 6\n4 0 2 6 4\n4 1 5 7 3\n";
  return file.write(data) == data.size();
}

QByteArray fileHash(const QString &path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) return {};
  return QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256);
}

qreal luminance(const QColor &color) {
  const auto linear = [](qreal value) {
    return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
  };
  return 0.2126 * linear(color.redF()) + 0.7152 * linear(color.greenF()) +
         0.0722 * linear(color.blueF());
}

bool hasVisibleInk(const QImage &image, const QColor &background) {
  qreal coverage = 0;
  qreal red = 0, green = 0, blue = 0;
  for (int y = 0; y < image.height(); ++y) {
    for (int x = 0; x < image.width(); ++x) {
      const QColor color = image.pixelColor(x, y);
      if (color.alpha() < 64) continue;
      const qreal weight = color.alphaF();
      coverage += weight;
      red += color.redF() * weight; green += color.greenF() * weight;
      blue += color.blueF() * weight;
    }
  }
  // At 90%, a 1.5 px horizontal stroke can lie halfway between two raster
  // rows. Count alpha coverage rather than demanding an opaque center row.
  if (coverage < 6.0) return false;
  const QColor ink = QColor::fromRgbF(red / coverage, green / coverage,
                                      blue / coverage);
  const qreal first = luminance(ink), second = luminance(background);
  return (std::max(first, second) + 0.05) / (std::min(first, second) + 0.05) >= 3.0;
}

QRect physicalRect(const QRectF &logical, const NativeViewport &viewport,
                    const QImage &frame) {
  const qreal xScale = frame.width() / static_cast<qreal>(viewport.width());
  const qreal yScale = frame.height() / static_cast<qreal>(viewport.height());
  return QRect(QPoint(qFloor(logical.left() * xScale), qFloor(logical.top() * yScale)),
                QPoint(qCeil(logical.right() * xScale), qCeil(logical.bottom() * yScale)))
      .intersected(frame.rect());
}

bool selectedToolIsVisible(const QImage &button) {
  int bluePixels = 0, whitePixels = 0;
  for (int y = 0; y < button.height(); ++y) {
    for (int x = 0; x < button.width(); ++x) {
      const auto color = button.pixelColor(x, y);
      if (color.blue() > 130 && color.blue() > color.red() * 1.4 &&
          color.blue() > color.green() * 1.25) ++bluePixels;
      if (color.red() > 220 && color.green() > 220 && color.blue() > 220) ++whitePixels;
    }
  }
  return bluePixels > button.width() * button.height() / 4 && whitePixels >= 6;
}

// Inspect the actual ink, not just sizeHint: a style can paint its indicator
// on top of the label even if the button itself is wide enough.
QImage paintedButton(const QImage &row, QToolButton *button) {
  if (!button || !button->isVisible()) return {};
  const auto r = button->geometry();
  const auto dpr = row.devicePixelRatio();
  const QRect pixels(qRound(r.x()*dpr), qRound(r.y()*dpr), qRound(r.width()*dpr), qRound(r.height()*dpr));
  return row.rect().contains(pixels) ? row.copy(pixels) : QImage{};
}

bool separatedIndicator(const QImage &image) {
  if (image.isNull()) return false;
  const int inset = qCeil(2 * image.devicePixelRatio());
  QRect arrow;
  int gap = 0;
  for (int x = image.width() - inset - 1; x >= inset; --x) {
    const QColor background = image.pixelColor(x, inset);
    QRect column;
    for (int y = inset; y < image.height() - inset; ++y) {
      const QColor c = image.pixelColor(x, y);
      if (std::max({qAbs(c.red() - background.red()), qAbs(c.green() - background.green()),
                    qAbs(c.blue() - background.blue())}) > 25)
        column |= QRect(x, y, 1, 1);
    }
    if (column.isEmpty()) {
      if (!arrow.isEmpty()) ++gap;
    } else if (gap) {
      return gap >= inset && arrow.width() >= 2 * inset && arrow.height() >= inset &&
             arrow.height() < image.height() / 2 &&
             qAbs(arrow.center().y() - image.rect().center().y()) <= image.height() / 8;
    } else {
      arrow |= column;
    }
  }
  return false;
}

// Extra hosted captures exercise both edges of the responsive breakpoint.
// The normal smoke tests above/below still use the unmodified window size.
bool captureRenderMenus(MainWindow &window, const QDir &out, const QString &id) {
  auto *bar = window.findChild<QToolBar *>(QStringLiteral("renderToolbar"));
  auto *photo = window.findChild<QToolButton *>(QStringLiteral("calibratedPhotoToolbarButton"));
  auto *sh = window.findChild<QToolButton *>(QStringLiteral("shDisplayButton"));
  auto *choices = window.findChild<QMenu *>(QStringLiteral("shDisplayMenu"));
  if (!bar || !photo || !sh || !choices) return false;
  const int minimum = window.minimumWidth(), maximum = window.maximumWidth(), width = window.width();
  const auto fit = [&](int w) { window.setFixedWidth(w); settle(45); };
  // Inspect the same composited pixels that are retained. Grabbing a
  // transparent child again can repaint it without the toolbar background.
  const auto capture = [&](const char *state) -> QImage {
    auto shot = bar->grab().toImage();
    if (!shot.save(out.filePath(id + QStringLiteral("-menu-") + QLatin1String(state) + QStringLiteral(".png"))))
      return {};
    return shot;
  };
  const auto naturalWidth = [&] {
    int total = 0;
    for (auto *peer : window.findChildren<QToolBar *>(QString(), Qt::FindDirectChildrenOnly))
      if (peer->isVisible() && peer->y() == bar->y()) total += peer->sizeHint().width();
    return total;
  };
  const int roomy = naturalWidth() + 260;
  fit(roomy);
  const auto row = capture("row");
  const bool photoOk = separatedIndicator(paintedButton(row, photo)) && photo->width() >= photo->height() + 10;
  const bool shOk = separatedIndicator(paintedButton(row, sh));
  const bool full = photo->toolButtonStyle() == Qt::ToolButtonTextBesideIcon &&
      !photo->text().isEmpty() && photo->width() >= photo->sizeHint().width() &&
      sh->width() >= sh->sizeHint().width();
  bool popup = false;
  QTimer close;
  QObject::connect(&close, &QTimer::timeout, choices, [&] {
    if (choices->isVisible()) { popup = true; choices->close(); }
  });
  close.start(20);
  if (sh->isVisible()) click(*sh, sh->rect().center());
  close.stop();
  fit(naturalWidth() - 16);
  const auto compactShot = capture("compact");
  const bool compact = photo->toolButtonStyle() == Qt::ToolButtonIconOnly &&
      photo->width() >= photo->height() + 10 && separatedIndicator(paintedButton(compactShot, photo));
  fit(qMax(340, bar->sizeHint().width() / 2));
  auto *more = bar->findChild<QToolButton *>(QStringLiteral("qt_toolbar_ext_button"));
  const auto moreInk = paintedButton(capture("overflow"), more);
  int marks = 0;
  for (int y = 1; y < moreInk.height()-1; ++y)
    for (int x = 1; x < moreInk.width()-1; ++x)
      if (qAbs(qGray(moreInk.pixel(x,y)) - qGray(moreInk.pixel(x,1))) > 40) ++marks;
  const bool overflow = !photo->isVisible() && more && more->isVisible() && more->isEnabled() && marks >= 6;
  fit(roomy);
  const bool restored = photo->isVisible() && photo->toolButtonStyle() == Qt::ToolButtonTextBesideIcon &&
                        photo->width() >= photo->sizeHint().width();
  window.setMaximumWidth(maximum);
  window.setMinimumWidth(minimum);
  window.resize(width, window.height());
  settle(45);
  std::fprintf(stderr, "RENDER_MENU %s photo=%d sh=%d full=%d compact=%d overflow=%d restored=%d popup=%d\n",
               qPrintable(id), photoOk, shOk, full, compact, overflow, restored, popup);
  return photoOk && shOk && full && compact && overflow && restored && popup;
}
// Exercise the real extension (a popup or an expanding toolbar depending on
// available height), not just the QAction behind it. Restore the view toggle.
bool useOverflow(QToolBar *bar, QAction *toggle) {
  auto *more = bar->findChild<QToolButton *>(QStringLiteral("qt_toolbar_ext_button"));
  auto *target = bar->widgetForAction(toggle);
  if (!more || !more->isVisible() || !more->isEnabled() || !target ||
      target->isVisible() || !toggle->isEnabled()) return false;
  const bool before = toggle->isChecked();
  bool clicked = false;
  QTimer find;
  QElapsedTimer timeout;
  timeout.start();
  QObject::connect(&find, &QTimer::timeout, bar, [&] {
    auto *popup = more->menu();
    if (timeout.elapsed() > 1500) {
      find.stop();
      if (popup && popup->isVisible()) popup->close();
    } else if (popup && popup->isVisible() && !popup->actionGeometry(toggle).isEmpty()) {
      find.stop();
      clicked = true;
      click(*popup, popup->actionGeometry(toggle).center());
      if (popup->isVisible()) popup->close();
    } else if (target->isVisible() && bar->rect().contains(target->geometry())) {
      find.stop();
      clicked = true;
      click(*target, target->rect().center());
    }
  });
  find.start(25);
  click(*more, more->rect().center());
  while (find.isActive()) settle(20);
  const bool toggled = toggle->isChecked() != before;
  if (more->isChecked() && !more->menu()) click(*more, more->rect().center());
  if (toggled) toggle->trigger();
  return clicked && toggled && toggle->isChecked() == before;
}

bool checkAdaptiveRow(MainWindow &window, const QDir &out, const QString &id) {
  auto *render = window.findChild<QToolBar *>(QStringLiteral("renderToolbar"));
  auto *select = window.findChild<QToolBar *>(QStringLiteral("selectionToolbar"));
  auto *edit = window.findChild<QToolBar *>(QStringLiteral("editToolbar"));
  auto *label = select ? select->findChild<QLabel *>(QStringLiteral("mutedLabel")) : nullptr;
  auto *radius = select ? select->findChild<QSpinBox *>(QStringLiteral("brushRadiusSpin")) : nullptr;
  auto *track = window.findChild<QAction *>(QStringLiteral("observationTrackballAction"));
  auto *photo = window.findChild<QToolButton *>(QStringLiteral("calibratedPhotoToolbarButton"));
  if (!render || !select || !edit || !label || !radius || !track || !photo) return false;
  const int oldMin = window.minimumWidth(), oldMax = window.maximumWidth(), oldWidth = window.width();
  const auto fit = [&](int w) { window.setFixedWidth(w); settle(45); };
  const auto capture = [&](const QString &key) {
    const QRect row = render->geometry().united(select->geometry()).united(edit->geometry());
    return window.grab(row).save(out.filePath(id + key + QStringLiteral(".png")));
  };
  const auto paired = [&] {
    return label->isVisible() == radius->isVisible() &&
        (!label->isVisible() || (label->width() >= label->fontMetrics().horizontalAdvance(label->text())
          && radius->width() >= radius->minimumWidth()));
  };
  const int value = radius->value();
  // Probe the gap where a caption alone used to fit before the spin box.
  const auto width = [&] { return render->sizeHint().width() + select->sizeHint().width() + edit->sizeHint().width(); };
  fit(width() + 900);
  const int full = width();
  const bool wide = paired() && label->isVisible() && photo->isVisible() &&
      photo->toolButtonStyle() == Qt::ToolButtonTextBesideIcon && capture(QStringLiteral("-wide"));
  bool group = true;
  for (int w : {full - 120, full - 240, full - 310, 1600, 1280, 1050, 940}) {
    fit(w);
    if (!paired()) {
      qCritical() << "ADAPTIVE_ROW unpaired radius" << id << w;
      group = false;
    }
  }
  const bool narrow = capture(QStringLiteral("-narrow"));
  fit(render->minimumSizeHint().width() + select->minimumSizeHint().width() +
      edit->minimumSizeHint().width() + 24);
  const bool overflow = capture(QStringLiteral("-more")) && useOverflow(select, track);
  fit(full + 260);
  // The native expanding toolbar can still be animating after the click.
  QElapsedTimer animation;
  animation.start();
  while ((!label->isVisible() || !radius->isVisible() ||
          photo->toolButtonStyle() != Qt::ToolButtonTextBesideIcon) && animation.elapsed() < 800)
    settle(20);
  const bool restored = paired() && label->isVisible() && radius->value() == value &&
      photo->toolButtonStyle() == Qt::ToolButtonTextBesideIcon && capture(QStringLiteral("-restored"));
  qInfo() << "ADAPTIVE_ROW restore" << id << "window" << window.width()
          << "render" << render->width() << "selection" << select->width()
          << "preferred" << select->sizeHint().width() << "limit" << select->maximumWidth()
          << "label" << label->isVisible() << "radius" << radius->isVisible()
          << "photo" << photo->toolButtonStyle();
  window.setMaximumWidth(oldMax);
  window.setMinimumWidth(oldMin);
  window.resize(oldWidth, window.height());
  settle();
  qInfo() << "ADAPTIVE_ROW" << id << "wide" << wide << "pair" << group << "overflow click"
          << overflow << "restored" << restored;
  return wide && group && narrow && overflow && restored;
}
} // namespace

bool runIconUiSmokeTest(MainWindow &window) {
  bool passed = true;
  const auto check = [&](const bool condition, const char *message) {
    if (!condition) { qCritical() << "ICON_UI FAIL:" << message; passed = false; }
  };
  // This command is only valid in the application's isolated smoke-test launch.
  // Never borrow an interactive project or its preferences for visual QA.
  const QString isolatedSettings = qApp->property("gswSmokeSettingsDirectory").toString();
  auto *viewport = window.findChild<NativeViewport *>();
  check(QFileInfo(isolatedSettings).isDir(), "settings are isolated before the real window is constructed");
  check(viewport && viewport->scenePath().isEmpty() && viewport->sceneObjectCount() <= 1,
        "test owns an initially empty viewport");
  if (!QFileInfo(isolatedSettings).isDir() || !viewport || !viewport->scenePath().isEmpty() ||
      viewport->sceneObjectCount() > 1) return false;
  QString output = qEnvironmentVariable("GSW_SMOKE_OUTPUT_DIR");
  if (output.isEmpty()) output = QDir(QCoreApplication::applicationDirPath())
      .filePath(QStringLiteral("test-output/icon-ui"));
  check(QDir().mkpath(output), "snapshot directory is writable");
  if (!passed) return false;
  QTemporaryDir temporary(QDir(output).filePath(QStringLiteral("fixtures-XXXXXX")));
  const QString path = QDir(temporary.path()).filePath(QStringLiteral("icon-ui-cube.ply"));
  if (!temporary.isValid() || !writeFixture(path)) return false;
  const QByteArray originalHash = fileHash(path);
  const auto originalTheme = AppTheme::currentThemeMode();
  const int originalScale = qApp->property("gswUiScalePercent").toInt();
  const bool automaticScale = qApp->property("gswAutomaticUiScale").toBool();
  const bool originalLock = viewport->editToolsLocked();
  const bool adaptive = qEnvironmentVariableIsSet("GSW_ADAPTIVE_LAYOUT_EVIDENCE");
  if (adaptive) {
    if (!window.importSceneFile(path)) return false;
  } else {
    viewport->setScene(path, 0);
  }
  QElapsedTimer load; load.start();
  while (!viewport->meshRenderingAvailable() && load.elapsed() < 15000) settle(20);
  check(viewport->meshRenderingAvailable(), "disposable cube reaches the real mesh renderer");
  if (!passed) return false;
  viewport->setRenderMode(NativeViewport::RenderMode::Mesh);
  viewport->setEditToolsLocked(false);
  viewport->setShowObservationTrackball(false);
  viewport->setModelTransform(QVector3D(0.15F, 0.10F, 0.20F),
      QQuaternion::fromEulerAngles(10.0F, 20.0F, 5.0F), QVector3D(1.1F, 0.95F, 1.2F));
  viewport->selectModel();
  viewport->resetCamera();
  const auto translation = viewport->modelTranslation();
  const auto rotation = viewport->modelRotation();
  const auto modelScale = viewport->modelScale();
  const auto unchanged = [&] {
    return viewport->modelTranslation() == translation && viewport->modelRotation() == rotation &&
           viewport->modelScale() == modelScale && viewport->scenePath() == path &&
           !viewport->modelTransformActive() && fileHash(path) == originalHash;
  };
  auto *light = window.findChild<QAction *>(QStringLiteral("lightThemeAction"));
  auto *dark = window.findChild<QAction *>(QStringLiteral("darkThemeAction"));
  check(light && dark, "real appearance commands are available");
  if (!light || !dark) return false;
  const QString locale = AppLanguage::current();
  if (adaptive) {
    window.showNormal();
    window.resize(1600, 900);
    settle();
    for (auto *theme : {light, dark}) {
      theme->trigger();
      for (int pct : {90, 100, 110, 125, 150}) {
        auto *scale = scaleCommand(window, pct);
        if (!scale) return false;
        scale->trigger();
        settle();
        const QString id = locale + QLatin1Char('-') + theme->data().toString() + QLatin1Char('-') + QString::number(pct);
        const QDir out(output);
        const bool shot = window.grab().save(out.filePath(id + QStringLiteral("-shell.png")));
        const bool docks = checkAdaptiveDocks(window, out, id);
        const bool row = checkAdaptiveRow(window, out, id);
        viewport->selectModel();
        settle();
        const bool frame = checkAdaptiveViewport(viewport, out, id);
        std::fprintf(stderr, "LAYOUT_CELL %s toolbar=%d docks=%d viewport=%d\n", qPrintable(id), row, docks, frame);
        check(shot && row && docks && frame && unchanged(), "adaptive workspace and unchanged model");
        // Forcing a 188px-wide central widget for the GL probe also forces
        // both docks to grow. Don't pass that artificial layout to the next cell.
        auto *reset = window.findChild<QAction *>(QStringLiteral("resetLayoutAction"));
        if (!reset) return false;
        reset->trigger();
        settle();
      }
    }
    return passed;
  }
  const std::array<QIcon::Mode, 4> iconModes = {
      QIcon::Normal, QIcon::Disabled, QIcon::Normal, QIcon::Selected};
  const std::array<QIcon::State, 4> iconStates = {
      QIcon::Off, QIcon::Off, QIcon::On, QIcon::Off};
  const int iconCount = static_cast<int>(WorkbenchIconId::Count);
  for (auto *theme : {light, dark}) {
    theme->trigger();
    for (const int percentage : {90, 100, 150}) {
      auto *scale = scaleCommand(window, percentage);
      check(scale != nullptr, "real manual scale command is available");
      if (!scale) continue;
      scale->trigger(); settle();
      check(qApp->property("gswUiScalePercent").toInt() == percentage,
            "the actual application font and toolbar scale changed");
      check(window.isVisible() && !window.isMinimized() && viewport->isVisible(),
            "real window and viewport remain visible during framebuffer acceptance");
      if (!window.isVisible() || window.isMinimized() || !viewport->isVisible()) return false;
      const QString prefix = locale + QLatin1Char('-') + theme->data().toString() +
                             QLatin1Char('-') + QString::number(percentage);
      qInfo().noquote() << "ICON_UI scenario:" << prefix;
      auto *photo = window.findChild<QToolButton *>(QStringLiteral("calibratedPhotoToolbarButton"));
      check(photo && (!photo->isVisible() ||
            (photo->width() >= photo->height() + 10 && photo->width() >= photo->sizeHint().width())),
            "render menu reserves a distinct photo dropdown target");
      const int edge = AppTheme::scaled(20, percentage);
      const int cell = edge + AppTheme::scaled(14, percentage);
      const int rows = (iconCount + 11) / 12;
      QImage atlas(12 * cell, rows * cell * 4, QImage::Format_ARGB32);
      atlas.fill(window.palette().color(QPalette::Window));
      QPainter atlasPainter(&atlas);
      for (int state = 0; state < 4; ++state) {
        for (int index = 0; index < iconCount; ++index) {
          const auto id = static_cast<WorkbenchIconId>(index);
          const auto icon = workbenchIcon(id, window.palette());
          const auto glyph = icon.pixmap(QSize(edge, edge), iconModes[state], iconStates[state]).toImage();
          check(!icon.isNull() && !glyph.isNull() &&
                hasVisibleInk(glyph, window.palette().color(QPalette::Window)),
                "every shared icon renders visible Normal, Disabled, On and Selected ink");
          const QPixmap highDpi = icon.pixmap(QSize(20, 20), 2.0,
                                               iconModes[state], iconStates[state]);
          check(highDpi.size() == QSize(40, 40) &&
                std::abs(highDpi.devicePixelRatio() - 2.0) < 0.01 &&
                hasVisibleInk(highDpi.toImage(), window.palette().color(QPalette::Window)),
                "DPR 2 requests yield physical 40 px / logical 20 px icons with visible ink");
          atlasPainter.drawImage(QPoint((index % 12) * cell + (cell - edge) / 2,
              (state * rows + index / 12) * cell + (cell - edge) / 2), glyph);
        }
      }
      atlasPainter.end();
      check(atlas.save(QDir(output).filePath(prefix + QStringLiteral("-icon-atlas.png"))),
            "all icon states are captured for review");

      int toolbarIcons = 0;
      for (auto *toolbar : window.findChildren<QToolBar *>()) {
        if (!toolbar->isVisibleTo(&window)) continue;
        check(toolbar->iconSize() == QSize(edge, edge), "real toolbar icon size follows UI scale");
        for (auto *button : toolbar->findChildren<QToolButton *>()) {
          if (!button->isVisibleTo(&window) || !button->defaultAction()) continue;
          auto *action = button->defaultAction();
          if (!action->property("gswWorkbenchIconId").isValid()) continue;
          ++toolbarIcons;
          check(!button->icon().isNull(), "visible toolbar action has its shared vector glyph");
          check(button->height() >= AppTheme::scaled(28, percentage),
                "actual toolbar keeps usable click targets at every scale");
        }
        check(toolbar->grab().save(QDir(output).filePath(prefix + QLatin1Char('-') +
            toolbar->objectName() + QStringLiteral(".png"))), "actual toolbar snapshot is saved");
      }
      check(toolbarIcons >= 12, "several workbench toolbars are visibly exercised");
      for (const auto &entry : {std::pair{"pointRenderAction", NativeViewport::RenderMode::Points},
                                std::pair{"meshRenderAction", NativeViewport::RenderMode::Mesh}}) {
        auto *action = window.findChild<QAction *>(QLatin1String(entry.first));
        QToolButton *button = nullptr;
        for (auto *candidate : window.findChildren<QToolButton *>())
          if (candidate->defaultAction() == action && candidate->isVisibleTo(&window)) { button = candidate; break; }
        check(action && action->isEnabled() && button, "actual render-mode toolbar button is clickable");
        if (action && action->isEnabled() && button) {
          click(*button, button->rect().center());
          check(action->isChecked() && viewport->renderMode() == entry.second,
                "clicking the real icon button changes the public render mode");
        }
      }
      auto rail = transformToolStripLayout(viewport->size(), QFontMetricsF(viewport->font()).height());
      const std::array<TransformGizmoMode, 4> tools = {TransformGizmoMode::Move,
          TransformGizmoMode::Rotate, TransformGizmoMode::Scale, TransformGizmoMode::Transform};
      for (int index = 0; index < 4; ++index) {
        click(*viewport, rail.buttons[index].center());
        check(viewport->modelGizmoMode() == tools[index] && viewport->modelSelected(),
              "clicking each drawn edit tool selects its public gizmo mode");
        check(unchanged(), "changing a toolbar tool preserves source data and existing model transforms");
        const QImage frame = viewport->grabFramebuffer();
        check(selectedToolIsVisible(frame.copy(physicalRect(rail.buttons[index], *viewport, frame))),
              "selected tool has a visible blue surface and light glyph in the real framebuffer");
      }
      const bool lockedLocal = viewport->modelGizmoUsesLocalOrientation();
      click(*viewport, rail.orientationButton.center());
      check(viewport->modelGizmoOrientationLocked() && viewport->modelGizmoUsesLocalOrientation() == lockedLocal,
            "locked coordinate icon cannot change combined-tool orientation");
      click(*viewport, rail.buttons[0].center());
      const bool local = viewport->modelGizmoUsesLocalOrientation();
      click(*viewport, rail.orientationButton.center());
      check(viewport->modelGizmoUsesLocalOrientation() != local,
            "coordinate icon toggles Global and Local for the move tool");
      click(*viewport, rail.orientationButton.center());
      check(viewport->modelGizmoUsesLocalOrientation() == local && unchanged(),
            "coordinate toggle returns without altering model or source");
      const QImage frame = viewport->grabFramebuffer();
      check(!frame.isNull(), "actual OpenGL framebuffer is available");
      check(frame.save(QDir(output).filePath(prefix + QStringLiteral("-viewport.png"))),
            "actual viewport snapshot is saved");
      check(frame.copy(physicalRect(rail.background, *viewport, frame)).save(
          QDir(output).filePath(prefix + QStringLiteral("-edit-rail.png"))),
          "actual edit rail snapshot is saved");
      check(window.grab().save(QDir(output).filePath(prefix + QStringLiteral("-window.png"))),
            "full real application snapshot is saved");
      if (percentage == 100 && !qEnvironmentVariableIsEmpty("GSW_UI_SURFACE_EVIDENCE")) {
        // The QWidget screenshot above is not a native-window receipt. Hold
        // this real theme at a settled scale for the independent observer;
        // it still applies the native exposure/occlusion and digest checks.
        const auto previous = window.property("gswUiEvidenceState");
        window.setProperty("gswUiEvidenceState", QStringLiteral("icon-shell-ready"));
        QElapsedTimer deadline;
        deadline.start();
        while (deadline.elapsed() < 2000 && !hasRecordedUiShell(window)) settle(25);
        check(hasRecordedUiShell(window), "actual visible native shell captured at the current theme and DPR");
        window.setProperty("gswUiEvidenceState", previous);
      }
    }
  }
  if (auto *scale = scaleCommand(window, 150)) scale->trigger();
  const int originalMinimumHeight = viewport->minimumHeight();
  const int originalMaximumHeight = viewport->maximumHeight();
  viewport->setFixedHeight(180);
  settle();
  const auto shortRail = transformToolStripLayout(viewport->size(),
      QFontMetricsF(viewport->font()).height());
  const QRectF shortCanvas(QPointF(), viewport->size());
  check(shortCanvas.contains(shortRail.background) &&
        shortCanvas.contains(shortRail.orientationButton),
        "short viewport keeps its complete edit rail and coordinate control visible at 150 percent");
  const std::array<TransformGizmoMode, 4> shortTools = {TransformGizmoMode::Move,
      TransformGizmoMode::Rotate, TransformGizmoMode::Scale, TransformGizmoMode::Transform};
  for (int index = 0; index < 4; ++index) {
    check(shortCanvas.contains(shortRail.buttons[index]),
          "short viewport contains every drawn edit-tool click target");
    click(*viewport, shortRail.buttons[index].center());
    check(viewport->modelGizmoMode() == shortTools[index] && unchanged(),
          "every short-viewport tool remains clickable without altering the model");
  }
  click(*viewport, shortRail.buttons[0].center());
  const bool shortLocal = viewport->modelGizmoUsesLocalOrientation();
  click(*viewport, shortRail.orientationButton.center());
  check(viewport->modelGizmoUsesLocalOrientation() != shortLocal && unchanged(),
        "short-viewport coordinate control remains clickable");
  click(*viewport, shortRail.orientationButton.center());
  const QImage shortFrame = viewport->grabFramebuffer();
  check(shortFrame.save(QDir(output).filePath(locale + QStringLiteral("-dark-150-short-viewport.png"))) &&
        shortFrame.copy(physicalRect(shortRail.background, *viewport, shortFrame)).save(
            QDir(output).filePath(locale + QStringLiteral("-dark-150-short-rail.png"))),
        "short-viewport framebuffer and edit-rail evidence are saved");
  viewport->setMinimumHeight(originalMinimumHeight);
  viewport->setMaximumHeight(originalMaximumHeight);
  settle();
  if (qEnvironmentVariableIsSet("GSW_RENDER_TOOLBAR_EVIDENCE")) {
    for (auto *theme : {light, dark}) {
      theme->trigger();
      for (int pct : {90, 100, 110, 125, 150}) {
        auto *action = scaleCommand(window, pct);
        if (!action) return false;
        action->trigger();
        settle();
        const auto id = locale + QLatin1Char('-') + theme->data().toString() +
                        QLatin1Char('-') + QString::number(pct);
        check(captureRenderMenus(window, QDir(output), id), "render menu spacing, popup and responsive widths");
      }
    }
  }
  viewport->setEditToolsLocked(originalLock);
  if (automaticScale) {
    if (auto *automatic = window.findChild<QAction *>(QStringLiteral("autoUiScaleAction"))) automatic->trigger();
  } else if (auto *scale = scaleCommand(window, originalScale)) scale->trigger();
  if (auto *theme = window.findChild<QAction *>(originalTheme == UiThemeMode::Automatic
          ? QStringLiteral("automaticThemeAction") : originalTheme == UiThemeMode::Light
          ? QStringLiteral("lightThemeAction") : QStringLiteral("darkThemeAction"))) theme->trigger();
  check(fileHash(path) == originalHash, "test fixture source is unchanged after the complete matrix");
  qInfo().noquote() << "ICON_UI smoke:" << locale << (passed ? "PASS" : "FAIL");
  return passed;
}
} // namespace gsw
