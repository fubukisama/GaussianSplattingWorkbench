#include "CameraMarkerSettings.h"
#include <QSettings>
#include <algorithm>

namespace gsw {
namespace { constexpr auto key = "view/cameraMarkerReferencePixels"; }
CameraMarkerSettings &CameraMarkerSettings::instance() {
  static CameraMarkerSettings settings;
  return settings;
}
CameraMarkerSettings::CameraMarkerSettings() {
  bool ok = false;
  const int saved = QSettings().value(QLatin1String(key), standard).toInt(&ok);
  if (ok && saved >= minimum && saved <= maximum) mSize = saved;
}
void CameraMarkerSettings::setSize(int pixels) {
  pixels = std::clamp(pixels, minimum, maximum);
  if (pixels == mSize) return;
  mSize = pixels;
  QSettings().setValue(QLatin1String(key), pixels);
  emit sizeChanged(pixels);
}
} // namespace gsw
