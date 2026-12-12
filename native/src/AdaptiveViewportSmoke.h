#pragma once

#include "NativeViewport.h"

#include <QApplication>
#include <QDebug>
#include <QDir>
#include <QEventLoop>
#include <QFontMetricsF>
#include <QImage>
#include <QLabel>
#include <QLayout>
#include <QMouseEvent>
#include <QPixmap>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>

#include <array>

namespace gsw {

// Run on the disposable, selected cube in the hosted real-window smoke only.
// The short GL framebuffer alone misses the overlaid status and details widgets.
inline bool checkAdaptiveViewport(NativeViewport *viewport, const QDir &out, const QString &id) {
  if (!viewport || !viewport->isVisible() || !viewport->modelSelected() ||
      viewport->editToolsLocked() || viewport->modelTransformActive()) return false;
  auto *status = viewport->findChild<QLabel *>(QStringLiteral("viewportStatusLabel"));
  auto *details = viewport->findChild<QToolButton *>(QStringLiteral("viewportDetailsButton"));
  if (!status || !details) return false;

  const QSize minimum = viewport->minimumSize(), maximum = viewport->maximumSize();
  const auto mode = viewport->modelGizmoMode();
  const auto local = viewport->modelGizmoUsesLocalOrientation();
  const auto translation = viewport->modelTranslation();
  const auto rotation = viewport->modelRotation();
  const auto scale = viewport->modelScale();
  const auto target = viewport->viewTarget();
  const auto distance = viewport->viewDistance();
  const auto angles = viewport->viewOrbitAngles();
  const bool orthographic = viewport->orthographicProjection();
  const auto settleLayout = [&] {
    if (auto *layout = viewport->window()->layout()) layout->activate();
    QEventLoop loop;
    QTimer::singleShot(45, &loop, &QEventLoop::quit);
    loop.exec(QEventLoop::ExcludeUserInputEvents);
  };
  const auto clickTarget = [&](const QRectF &button) {
    const QPointF point = button.center().toPoint();
    if (!viewport->rect().contains(point.toPoint()) || viewport->childAt(point.toPoint()))
      return false;
    const QPointF global = viewport->mapToGlobal(point);
    QMouseEvent move(QEvent::MouseMove, point, global, Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QMouseEvent press(QEvent::MouseButtonPress, point, global, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QMouseEvent release(QEvent::MouseButtonRelease, point, global, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(viewport, &move);
    QApplication::sendEvent(viewport, &press);
    QApplication::sendEvent(viewport, &release);
    QToolTip::hideText();
    return true;
  };

  bool passed = true;
  viewport->setFixedHeight(180);
  for (bool narrow : {false, true}) {
    // The 376 x 360 reference at DPR 2 was only 188 x 180 logical pixels.
    if (narrow) viewport->setFixedWidth(188);
    settleLayout();
    const auto size = viewport->size();
    const QRectF canvas(QPointF(), size);
    const auto check = [&](bool condition, const char *what) {
      if (!condition) {
        qCritical() << "ADAPTIVE_VIEWPORT FAIL" << id << size << what;
        passed = false;
      }
    };
    check(viewport->isVisible() && size.height() == 180 &&
          (narrow ? size.width() == 188 : size.width() >= 188), "actual short viewport");
    const qreal fontHeight = QFontMetricsF(viewport->font()).height();
    const auto rail = transformToolStripLayout(size, fontHeight);
    // Only axis endpoints rotate with the view, not these six outer bounds.
    const auto nav = navigationGizmoLayout(QMatrix4x4(), size, fontHeight);
    const auto hint = viewport->selectionHintBounds();
    // Reserve at least the first two compact caption lines independently of
    // the placement algorithm. A badge may not use this space as a fallback.
    const QRectF heading(0, 0, nav.rotateBounds.left() - 2, 37);
    const std::array<QRectF, 11> surfaces{
        heading, hint, rail.background, nav.rotateBounds, nav.projectionLabel,
        nav.zoomButton, nav.panButton, nav.cameraButton, nav.projectionButton,
        details->geometry(), status->geometry()};
    bool separated = true;
    for (std::size_t i = 0; i < surfaces.size(); ++i) {
      const auto &bounds = surfaces[i];
      check(!bounds.isEmpty() && canvas.contains(bounds), "overlay present and inside viewport");
      for (std::size_t j = 0; j < i; ++j) {
        if (bounds.intersects(surfaces[j])) {
          qCritical() << "ADAPTIVE_VIEWPORT overlap" << id << i << bounds << j << surfaces[j];
          separated = false;
        }
      }
    }
    check(separated, "caption, hint, rail, navigation, details and status are disjoint");
    const auto performance = viewport->viewportPerformanceText();
    const auto shown = status->text();
    check(details->isVisible() && details->isEnabled() && status->isVisible() &&
          !shown.isEmpty() && !performance.isEmpty() &&
          (!performance.contains(QStringLiteral(" FPS")) || shown.contains(QStringLiteral(" FPS"))) &&
          QFontMetrics(status->font()).horizontalAdvance(shown) <= status->width(),
          "readable status and complete measured FPS");
    qInfo() << "ADAPTIVE_VIEWPORT" << id << size << "header" << heading << "hint" << hint
            << "rail" << rail.background << "navigation" << nav.rotateBounds << nav.projectionLabel
            << nav.zoomButton << nav.panButton << nav.cameraButton << nav.projectionButton
            << "details" << details->geometry() << "status" << status->geometry() << shown;

    // QWidget::grab captures the status children but may redirect the GL
    // painter away from the framebuffer. Retain both independent raw sources.
    const QImage image = viewport->grabFramebuffer();
    const auto suffix = narrow ? QStringLiteral("-188.png") : QStringLiteral("-short.png");
    check(!image.isNull() && image.save(out.filePath(id + QStringLiteral("-viewport") + suffix)),
          "save GL viewport with overlays");
    check(viewport->grab().save(out.filePath(id + QStringLiteral("-controls") + suffix)),
          "save viewport status children");
    // A rectangle without painted content is not evidence. Sample contrasting
    // edges inside each region, avoiding the outer border and theme assumptions.
    const auto hasInk = [&](const QRectF &logical) {
      if (image.isNull() || logical.isEmpty()) return false;
      const qreal dpr = image.width() / qreal(viewport->width());
      const auto r = logical.adjusted(3, 2, -3, -2);
      const auto pixels = QRectF(r.topLeft() * dpr, r.size() * dpr).toAlignedRect().intersected(image.rect());
      int edges = 0;
      const int step = qMax(1, qRound(2 * dpr));
      for (int y = pixels.top(); y <= pixels.bottom(); ++y) {
        for (int x = pixels.left() + step; x <= pixels.right(); ++x) {
          if (qAbs(qGray(image.pixel(x, y)) - qGray(image.pixel(x - step, y))) >= 55 &&
              ++edges >= 8) return true;
        }
      }
      return false;
    };
    check(hasInk(heading) && hasInk(hint), "drawn heading and selection hint");
    check(hasInk(nav.rotateBounds) && hasInk(nav.projectionButton), "drawn navigation controls");

    const std::array<QRectF, 5> buttons{rail.buttons[0], rail.buttons[1], rail.buttons[2],
                                       rail.buttons[3], rail.orientationButton};
    for (std::size_t i = 0; i < buttons.size(); ++i) {
      const auto &button = buttons[i];
      check(rail.background.contains(button) && button.width() >= 32 && button.height() >= 32 &&
            hasInk(button), "painted 32px minimum edit target");
      for (std::size_t j = 0; j < i; ++j)
        check(!button.intersects(buttons[j]), "distinct edit targets");
    }
    // Do not send ambiguous clicks on the failing baseline: a covered
    // projection button can activate a transform, or vice versa.
    if (separated && !rail.background.isEmpty()) {
      constexpr std::array tools{TransformGizmoMode::Move, TransformGizmoMode::Rotate,
                                 TransformGizmoMode::Scale, TransformGizmoMode::Transform};
      for (std::size_t i : {1u, 2u, 3u, 0u})
        check(clickTarget(buttons[i]) && viewport->modelGizmoMode() == tools[i],
              "actual edit mode click");
      const bool before = viewport->modelGizmoUsesLocalOrientation();
      check(clickTarget(buttons[4]) && viewport->modelGizmoUsesLocalOrientation() != before,
            "actual orientation click");
      check(clickTarget(buttons[4]) && viewport->modelGizmoUsesLocalOrientation() == before,
            "restore orientation");
      check(clickTarget(nav.projectionButton) && viewport->orthographicProjection() != orthographic,
            "actual projection click");
      check(clickTarget(nav.projectionButton) && viewport->orthographicProjection() == orthographic,
            "restore projection");
      viewport->setModelGizmoMode(mode);
    }
    const auto after = viewport->viewOrbitAngles();
    check(viewport->modelSelected() && !viewport->modelTransformActive() &&
          viewport->modelGizmoMode() == mode && viewport->modelGizmoUsesLocalOrientation() == local &&
          viewport->modelTranslation() == translation && viewport->modelRotation() == rotation &&
          viewport->modelScale() == scale && viewport->viewTarget() == target &&
          viewport->viewDistance() == distance && viewport->orthographicProjection() == orthographic &&
          after.yawDegrees == angles.yawDegrees && after.pitchDegrees == angles.pitchDegrees &&
          after.rollDegrees == angles.rollDegrees, "short layout preserves model and camera");
  }
  // A splitter may shrink the actual viewport further than the regular
  // two-line layout. The details child must not intercept the last target.
  for (int height : {138, 100}) {
    viewport->setFixedSize(188, height);
    settleLayout();
    const auto size = viewport->size();
    const auto fontHeight = QFontMetricsF(viewport->font()).height();
    const auto rail = transformToolStripLayout(size, fontHeight);
    const auto nav = navigationGizmoLayout(QMatrix4x4{}, size, fontHeight);
    const auto orientation = rail.orientationButton;
    bool clear = size == QSize(188, height) && viewport->isVisible() &&
        details->isVisible() && status->isVisible() && !status->text().isEmpty() &&
        QRectF(QPointF(), size).contains(rail.background) && rail.background.contains(orientation) &&
        orientation.width() >= 32 && orientation.height() >= 32;
    for (const auto &part : {nav.rotateBounds, nav.projectionLabel, nav.zoomButton,
                             nav.panButton, nav.cameraButton, nav.projectionButton,
                             QRectF(details->geometry()), QRectF(status->geometry())})
      if (rail.background.intersects(part)) clear = false;
    const auto suffix = QStringLiteral("-188x%1.png").arg(height);
    const bool pixels = viewport->grabFramebuffer().save(out.filePath(id + QStringLiteral("-viewport") + suffix)) &&
                        viewport->grab().save(out.filePath(id + QStringLiteral("-controls") + suffix));
    qInfo() << "ADAPTIVE_VIEWPORT collapsed" << id << size << "orientation" << orientation
            << "rail" << rail.background << "details" << details->geometry() << "status" << status->geometry();
    if (!clear || !pixels) {
      qCritical() << "ADAPTIVE_VIEWPORT FAIL" << id << size << "covered or missing compact controls";
      passed = false;
      continue;
    }
    const bool move = clickTarget(rail.buttons[0]) && viewport->modelGizmoMode() == TransformGizmoMode::Move;
    const bool before = viewport->modelGizmoUsesLocalOrientation();
    const bool toggled = move && clickTarget(orientation) && viewport->modelGizmoUsesLocalOrientation() != before;
    const bool restored = toggled && clickTarget(orientation) && viewport->modelGizmoUsesLocalOrientation() == before;
    viewport->setModelGizmoMode(mode);
    if (!restored || !viewport->modelSelected() || viewport->modelTransformActive() ||
        viewport->modelTranslation() != translation || viewport->modelRotation() != rotation ||
        viewport->modelScale() != scale || viewport->modelGizmoUsesLocalOrientation() != local) {
      qCritical() << "ADAPTIVE_VIEWPORT FAIL" << id << size << "compact orientation click and restore";
      passed = false;
    }
  }
  viewport->setMinimumSize(minimum);
  viewport->setMaximumSize(maximum);
  settleLayout();
  return passed;
}

} // namespace gsw
