#pragma once

#include <QObject>

namespace gsw {

// A presentation preference shared by the main, training and review viewports.
// Reference pixels set the size in a rig overview, not a fixed on-screen size
// at every distance. The actual projected card is still in model units.
class CameraMarkerSettings final : public QObject {
  Q_OBJECT
public:
  static constexpr int minimum = 5, standard = 50, maximum = 500;
  static CameraMarkerSettings &instance();
  int size() const { return mSize; }
  float scale() const { return float(mSize) / standard; }
  void setSize(int pixels);
signals:
  void sizeChanged(int pixels);
private:
  CameraMarkerSettings();
  int mSize = standard;
};
} // namespace gsw
