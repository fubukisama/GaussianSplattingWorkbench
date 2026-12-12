#pragma once

#include <QSizeF>

#include <algorithm>

namespace gsw {

// Logical pixels. The standalone tool and navigation geometry libraries do
// not depend on one another, but must reserve the same corner and edge bands.
struct ViewportHudLayout {
  bool compact;
  bool tight;
  qreal headingBottom;
  qreal footerTop;
  qreal navigationMargin;
  qreal radius;
  qreal button;
  qreal gap;
  qreal labelHeight;
  qreal labelGap;
  qreal labelWidth;
  bool sideLabel = false;
};

inline ViewportHudLayout viewportHudLayout(const QSizeF &size, qreal fontHeight) {
  const bool compact = size.height() < 250;
  const bool tight = compact && size.width() < 420;
  // Recover space from the outside margins before shrinking the navigation
  // controls. A compact footer holds the 32 px details target and two gaps.
  const qreal margin = std::min(std::clamp(fontHeight * 0.65, 10.0, 18.0),
                                std::max(4.0, size.height() * 0.04));
  const qreal radius = std::clamp(fontHeight * 2.65, 44.0, 68.0);
  const qreal button = std::clamp(fontHeight * 1.7, 28.0, 44.0);
  const qreal gap = std::clamp(fontHeight * 0.25, 4.0, 8.0);
  const qreal labelHeight = std::clamp(fontHeight * 1.25, 20.0, 30.0);
  const qreal labelGap = std::clamp(fontHeight * 0.20, 3.0, 6.0);
  const qreal stack = 2 * radius + labelHeight + labelGap + 4 * (button + gap);
  const qreal height = std::max(1.0, size.height() - 2 * margin);
  const qreal width = std::max(1.0, size.width() - 2 * margin);
  const qreal footerTop = size.height() - (compact ? 38 : 62);
  // If there is room for just one row of five targets under the compass,
  // place the projection caption beside it, not in the path of that row.
  // Keep the four navigation targets on the right, with their own gutter.
  const qreal diameter = std::min(2 * radius, footerTop - 32 - margin - 2);
  if (tight && diameter >= 20 && size.height() < 126 && size.width() >= 5 * 32 + margin + 18) {
    const qreal pitch = (height - diameter) / 4;
    return {compact, tight, 22, footerTop, margin, diameter / 2, pitch - 2, 2, 16, 4, 36, true};
  }
  const qreal fit = std::min({1.0, height / stack, width / (2 * radius)});
  const qreal labelWidth = std::min(width, std::max(radius * 1.35, fontHeight * 3.0) * fit);
  return {compact, tight, tight ? 40.0 : 24.0 + 2 * fontHeight,
          footerTop, margin,
          radius * fit, button * fit, gap * fit, labelHeight * fit, labelGap * fit, labelWidth};
}

} // namespace gsw
