#include <QCoreApplication>
#include "NativeViewport.h"
#include "AdaptiveLayout.h"
#include "CameraMarkerSettings.h"
#include "../third_party/blender-navigation/BlenderViewNavigation.h"
#include "../third_party/blender-grid/BlenderGridShaders.h"
#include "../third_party/lichtfeld-streaming/UploadDrainBudget.h"
#include "AppLanguage.h"
#include "AppTheme.h"
#include <QScopedValueRollback>
#include <QScopeGuard>
#include <QSignalBlocker>

#include "ModelInteraction.h"
#include "RenderFrameDiagnostics.h"
#include "TransformGizmoRenderer.h"
#include "TransformOverlayKey.h"
#include "NavigationGizmo.h"
#include "ScreenSpaceSelection.h"
#include "SceneTransformComparison.h"
#include "ViewportCamera.h"
#include "ViewportPresentation.h"
#include "BlenderNavigationPresentation.h"
#include "NavigationOverlayKey.h"
#include "WorkbenchIcons.h"

#include <QApplication>
#include <QDebug>
#include <QDateTime>
#include <QEnterEvent>
#include <QEvent>
#include <QFileInfo>
#include <QFile>
#include <QFontMetrics>
#include <QFontMetricsF>
#include <QFutureWatcher>
#include <QFileSystemWatcher>
#include <QHash>
#include <QHideEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLineF>
#include <QMouseEvent>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLShaderProgram>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QRadialGradient>
#include <QSizePolicy>
#include <QShowEvent>
#include <QTimer>
#include <QToolTip>
#include <QToolButton>
#include <QVector2D>
#include <QVector4D>
#include <QRegion>
#include <QWheelEvent>
#include <QtConcurrent>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <limits>
#include <new>
#include <utility>
#include <vector>

namespace gsw {

namespace {
constexpr float kPi = 3.14159265358979323846F;
constexpr int kLiveRefreshDelayMs = 1;
constexpr int kProcessingRefreshIntervalMs = 33;

QVector3D boundsCenter(const QVector<QVector3D> &corners) {
  if (corners.isEmpty()) return {};
  QVector3D low = corners.first(), high = low;
  for (const auto &corner : corners) {
    for (int axis = 0; axis < 3; ++axis) {
      low[axis] = std::min(low[axis], corner[axis]);
      high[axis] = std::max(high[axis], corner[axis]);
    }
  }
  return (low + high) * 0.5F;
}

float displayedBoundsRadius(const QVector<QVector3D> &corners, const QVector3D &center) {
  float radius = 0.0F;
  for (const auto &corner : corners)
    radius = std::max(radius, (corner - center).length());
  return std::max(radius, 1.0e-4F);
}

// For navigationProjection(), clip W is the positive axial distance. Recover
// the sampled pixel's ray (including lens shift and skew), not the point centre.
// Inverting the rounded projection * view near depth 1 loses this precision.
std::optional<QVector3D> perspectivePickPosition(
    const QMatrix4x4 &projection, const QMatrix4x4 &view, const QSize &size,
    double x, double y, double distance) {
  if (!(distance > 0.0) || !std::isfinite(distance) || projection(3, 2) != -1.0F ||
      projection(3, 3) != 0.0F || projection(0, 0) == 0.0F || projection(1, 1) == 0.0F)
    return std::nullopt;
  const double u = 2.0 * x / size.width() - 1.0;
  const double v = 2.0 * y / size.height() - 1.0;
  const double eyeY = distance * (v + projection(1, 2)) / projection(1, 1);
  const double eyeX = (distance * (u + projection(0, 2)) - projection(0, 1) * eyeY)
                      / projection(0, 0);
  // navigationView() is a rigid lookAt. Undo translation before applying R^T.
  QVector3D result;
  for (int i = 0; i < 3; ++i) {
    result[i] = float(view(0, i) * (eyeX - view(0, 3)) +
                      view(1, i) * (eyeY - view(1, 3)) +
                      view(2, i) * (-distance - view(2, 3)));
    if (!std::isfinite(result[i])) return std::nullopt;
  }
  return result;
}

// Observe the winning GL_FLOAT readback only. No extra pick or camera update.
void logNavigationPick(const QMatrix4x4 &projection, bool orthographic,
                       bool hit, float depth, int pixelDistanceSquared) {
  static const bool enabled = qEnvironmentVariableIntValue("GSW_NAVIGATION_PICK_DIAGNOSTICS") == 1;
  if (!enabled) return;
  QJsonObject row{{"scope", "navigation_only"}, {"hit", hit},
                  {"projection", orthographic ? "orthographic" : "perspective"}};
  if (hit) {
    row["pixelDistanceSquared"] = pixelDistanceSquared;
    row["depthReadback"] = double(depth);
    const double p = projection(2, 2);
    if (!orthographic && projection(3, 2) == -1.0F && projection(3, 3) == 0.0F &&
        std::isfinite(p) && p < -1.0 && std::isfinite(projection(2, 3)) &&
        projection(2, 3) < 0.0F && depth >= 0.0F && depth < 1.0F) {
      // With P fixed, axial distance is proportional to 1 / (1 - p - 2d).
      // Adjacent readbacks model sensitivity, never a measurement error bound.
      const auto denominator = [p](double d) { return 1.0 - p - 2.0 * d; };
      row["axialDistanceOverNear"] = (1.0 - p) / denominator(depth);
      const auto relativeStep = [&](float other) {
        return 2.0 * std::abs(double(other) - depth) / denominator(other);
      };
      QJsonObject steps;
      if (depth > 0.0F) steps["toward"] = relativeStep(std::nextafter(depth, 0.0F));
      const float next = std::nextafter(depth, 1.0F);
      if (next < 1.0F) steps["away"] = relativeStep(next);
      row["floatNeighborRelativeAxialStep"] = steps;
    }
  }
  qInfo().noquote() << "GSW_NAVIGATION_PICK" << QJsonDocument(row).toJson(QJsonDocument::Compact);
}

bool meshPagingQaEnabled() {
  static const bool enabled = qEnvironmentVariableIntValue("GSW_MESH_PAGING_QA_DIAGNOSTICS") != 0;
  return enabled;
}

enum class MeshPagingQaEvent { Read, Enqueue, Upload, Reject, Evict };

// Explicit QA-only observations: do not affect admission, selection or retries.
// Bound both retained counters and output (first 64 events, then once a second).
void logMeshPagingQa(const MeshPagingQaEvent event, const MeshCacheIndex &cache,
                     const QSet<int> &desired, const int nodeId,
                     const qint64 bytes, const qint64 residentBytes,
                     const qint64 budgetBytes, const char *reason = "") {
  struct SourceCounters {
    QHash<int, std::array<quint64, 5>> nodes;
    std::array<quint64, 5> totals{};
  };
  static QHash<QString, SourceCounters> sources;
  static QElapsedTimer outputClock;
  static quint64 events = 0;
  if (!sources.contains(cache.sourcePath) && sources.size() >= 16) return;
  auto &source = sources[cache.sourcePath];
  if (!source.nodes.contains(nodeId) && source.nodes.size() >= 4096) return;
  auto &counts = source.nodes[nodeId];
  const auto eventIndex = static_cast<std::size_t>(event);
  ++counts[eventIndex];
  ++source.totals[eventIndex];
  ++events;
  if (events > 64 && outputClock.isValid() && outputClock.elapsed() < 1000) return;
  outputClock.start();
  bool fallback = false;
  qint64 desiredBytes = 0;
  for (const int wanted : desired) {
    if (wanted < 0 || wanted >= cache.nodes.size()) continue;
    desiredBytes += cache.nodes.at(wanted).byteCount();
    int ancestor = cache.nodes.at(wanted).parent;
    while (ancestor >= 0 && ancestor < cache.nodes.size()) {
      if (ancestor == nodeId) fallback = true;
      ancestor = cache.nodes.at(ancestor).parent;
    }
  }
  constexpr std::array<const char *, 5> names = {"read", "enqueue", "upload", "reject", "evict"};
  qInfo() << "MESH_PAGING_QA:" << cache.sourcePath << names[eventIndex]
          << "node" << nodeId << (desired.contains(nodeId) ? "desired" : fallback ? "fallback" : "obsolete")
          << "reason" << reason << "bytes/resident/budget/desired" << bytes << residentBytes << budgetBytes << desiredBytes
          << "desired count" << desired.size() << "node read/enqueue/upload/reject/evict"
          << counts[0] << counts[1] << counts[2] << counts[3] << counts[4]
          << "source read/enqueue/upload/reject/evict" << source.totals[0] << source.totals[1]
          << source.totals[2] << source.totals[3] << source.totals[4];
}

// Presentation colours only. Model RGB, material textures, Gaussian attributes
// and compositing equations are deliberately independent of the UI theme.
struct ViewportColors final {
  QColor backdrop{12, 15, 17};
  QColor card{17, 19, 21};
  QColor text{232, 235, 236};
  QColor muted{181, 189, 193};
  QColor accent{102, 193, 168};
  QColor processCard{17, 23, 26};
  QColor processText{120, 208, 186};
  QColor processDetail{181, 193, 200};
  QColor progress{89, 169, 153};
  QColor modeCard{49, 93, 88};
  QColor modeText{238, 246, 244};
  QColor hintCard{38, 31, 23};
  QColor hintText{255, 203, 122};
  QColor highlight{255, 224, 118};
  QColor toolCard{35, 39, 44};
  QColor toolBorder{68, 73, 81};
  QColor toolHover{57, 63, 71};
  QColor toolActive{43, 104, 192};
  QColor toolIcon{238, 241, 243};
  QColor disabledText{157, 164, 169};
  QColor handleEdge{228, 232, 234};
  QColor handleFill{48, 53, 57};
  QColor viewRing{225, 229, 232};
};

bool lightViewport() { return AppTheme::currentTheme() == UiTheme::Light; }

ViewportColors viewportColors() {
  ViewportColors colors;
  const auto theme = AppTheme::currentTheme();
  // Application action roles are shared with widget chrome. XYZ axes,
  // selection warnings and the actual scene backdrop remain independent.
  colors.accent = AppTheme::color(theme, UiColorRole::ActionInk);
  colors.processText = AppTheme::color(theme, UiColorRole::ActionInk);
  colors.progress = AppTheme::color(theme, UiColorRole::Action);
  colors.modeCard = AppTheme::color(theme, UiColorRole::Action);
  colors.modeText = AppTheme::color(theme, UiColorRole::OnAction);
  colors.toolActive = AppTheme::color(theme, UiColorRole::Action);
  if (!lightViewport()) return colors;
  colors.backdrop = QColor(255, 255, 255);
  colors.card = QColor(255, 255, 255);
  colors.text = QColor(25, 28, 32);
  colors.muted = QColor(65, 72, 80);
  colors.processCard = QColor(247, 248, 250);
  colors.processDetail = QColor(65, 72, 80);
  colors.hintCard = QColor(255, 255, 255);
  colors.hintText = QColor(36, 39, 43);
  colors.highlight = QColor(168, 108, 14);
  colors.toolCard = QColor(245, 246, 248);
  colors.toolBorder = QColor(199, 205, 214);
  colors.toolHover = QColor(225, 229, 235);
  colors.toolIcon = QColor(27, 31, 36);
  colors.disabledText = QColor(113, 121, 131);
  colors.handleEdge = QColor(38, 43, 50);
  colors.handleFill = QColor(255, 255, 255);
  colors.viewRing = QColor(48, 55, 64);
  return colors;
}

QColor translucent(QColor color, const int alpha) {
  color.setAlpha(alpha);
  return color;
}

QColor overlaySurface(QColor color, const int nightAlpha) {
  // Neutral day cards are opaque so dense scans cannot reduce text contrast.
  // Selection fills and the observation sphere still use translucency.
  return lightViewport() ? color : translucent(color, nightAlpha);
}

QPen overlayBorder() {
  return lightViewport() ? QPen(QColor(174, 181, 190), 1.0) : QPen(Qt::NoPen);
}

QColor themeInk(const QColor &night, const QColor &day) {
  return lightViewport() ? day : night;
}

void drawViewportCaption(QPainter &painter, const QRect &bounds,
                         const int alignment, const QString &text,
                         const QColor &ink) {
  painter.save();
  painter.setPen(lightViewport() ? QColor(255, 255, 255, 220)
                                : QColor(0, 0, 0, 230));
  painter.drawText(bounds.translated(1, 1), alignment, text);
  painter.setPen(ink);
  painter.drawText(bounds, alignment, text);
  painter.restore();
}

QFont viewportCaptionFont(QFont font, const bool tight) {
  if (font.pointSizeF() > 0.0)
    font.setPointSizeF(std::max(8.0, font.pointSizeF() - 1.0));
  else if (font.pixelSize() > 0)
    font.setPixelSize(std::max(11, font.pixelSize() - 1));
  // Two lines, a one-pixel gap and shadow must fit above the wrapped rail.
  if (tight && QFontMetrics(font).height() > 16) {
    font.setPixelSize(13);
    while (font.pixelSize() > 11 && QFontMetrics(font).height() > 16)
      font.setPixelSize(font.pixelSize() - 1);
  }
  return font;
}

QVector4D viewportClearColor() {
  // Preserve the original night clear value exactly, not its 8-bit rounding.
  if (!lightViewport()) return QVector4D(0.047F, 0.051F, 0.055F, 1.0F);
  const QColor backdrop = viewportColors().backdrop;
  return QVector4D(backdrop.redF(), backdrop.greenF(), backdrop.blueF(), 1.0F);
}

struct ReferenceGridFrame final {
  QVector3D normal;
  QVector3D axisU;
  QVector3D axisV;
  QVector3D axisUColor;
  QVector3D axisVColor;
};

ReferenceGridFrame referenceGridFrame(const ReferenceGridPlane plane) {
  const auto axisInk = [](int axis) {
    const QColor color = blenderAxisColor(axis, lightViewport());
    return QVector3D(color.redF(), color.greenF(), color.blueF());
  };
  const QVector3D xColor = axisInk(0);
  const QVector3D yColor = axisInk(1);
  const QVector3D zColor = axisInk(2);
  switch (plane) {
  case ReferenceGridPlane::XY:
    return {QVector3D(0.0F, 0.0F, 1.0F),
            QVector3D(1.0F, 0.0F, 0.0F),
            QVector3D(0.0F, 1.0F, 0.0F), xColor, yColor};
  case ReferenceGridPlane::XZ:
    return {QVector3D(0.0F, 1.0F, 0.0F),
            QVector3D(1.0F, 0.0F, 0.0F),
            QVector3D(0.0F, 0.0F, 1.0F), xColor, zColor};
  case ReferenceGridPlane::YZ:
    return {QVector3D(1.0F, 0.0F, 0.0F),
            QVector3D(0.0F, 1.0F, 0.0F),
            QVector3D(0.0F, 0.0F, 1.0F), yColor, zColor};
  }
  return {};
}

float radians(const float degrees) { return degrees * kPi / 180.0F; }

QColor mixColor(const QColor &background, const QColor &foreground,
                const qreal foregroundAmount) {
  const qreal amount = std::clamp(foregroundAmount, 0.0, 1.0);
  return QColor::fromRgbF(
      background.redF() * (1.0 - amount) + foreground.redF() * amount,
      background.greenF() * (1.0 - amount) + foreground.greenF() * amount,
      background.blueF() * (1.0 - amount) + foreground.blueF() * amount,
      background.alphaF() * (1.0 - amount) + foreground.alphaF() * amount);
}

QColor navigationAxisColor(const int axisIndex) {
  return blenderAxisColor(axisIndex, lightViewport());
}


QString navigationAxisLabel(const NavigationAxis axis) {
  switch (axis) {
  case NavigationAxis::PositiveX:
    return QStringLiteral("X");
  case NavigationAxis::NegativeX:
    return QStringLiteral("-X");
  case NavigationAxis::PositiveY:
    return QStringLiteral("Y");
  case NavigationAxis::NegativeY:
    return QStringLiteral("-Y");
  case NavigationAxis::PositiveZ:
    return QStringLiteral("Z");
  case NavigationAxis::NegativeZ:
    return QStringLiteral("-Z");
  case NavigationAxis::None:
    return {};
  }
  return {};
}

struct NavigationCubeFaceProjection final {
  QPolygonF polygon;
  qreal depth = 0.0;
  int axisIndex = 0;
};

std::vector<NavigationCubeFaceProjection>
projectNavigationCube(const QMatrix4x4 &viewMatrix, const QRectF &bounds) {
  std::array<QPointF, 8> projectedCorners;
  qreal maximumProjectedExtent = 0.0;
  for (int index = 0; index < 8; ++index) {
    const QVector3D corner((index & 1) != 0 ? 1.0F : -1.0F,
                           (index & 2) != 0 ? 1.0F : -1.0F,
                           (index & 4) != 0 ? 1.0F : -1.0F);
    const QVector3D viewCorner =
        (viewMatrix * QVector4D(corner, 0.0F)).toVector3D();
    projectedCorners[static_cast<std::size_t>(index)] =
        QPointF(viewCorner.x(), -viewCorner.y());
    maximumProjectedExtent =
        std::max({maximumProjectedExtent,
                  std::abs(static_cast<qreal>(viewCorner.x())),
                  std::abs(static_cast<qreal>(viewCorner.y()))});
  }

  if (maximumProjectedExtent < 1.0e-4) {
    return {};
  }
  const qreal fitExtent =
      std::max(1.0, std::min(bounds.width(), bounds.height()) * 0.5 - 1.0);
  const qreal scale = fitExtent / maximumProjectedExtent;
  for (QPointF &corner : projectedCorners) {
    corner = bounds.center() + corner * scale;
  }

  static constexpr std::array<std::array<int, 4>, 6> faceCorners = {{
      {{0, 4, 6, 2}},
      {{1, 3, 7, 5}},
      {{0, 1, 5, 4}},
      {{2, 6, 7, 3}},
      {{0, 2, 3, 1}},
      {{4, 5, 7, 6}},
  }};

  std::vector<NavigationCubeFaceProjection> faces;
  faces.reserve(3);
  for (int faceIndex = 0; faceIndex < 6; ++faceIndex) {
    const int axisIndex = faceIndex / 2;
    const float sign = (faceIndex % 2) == 0 ? -1.0F : 1.0F;
    QVector3D normal;
    if (axisIndex == 0) {
      normal.setX(sign);
    } else if (axisIndex == 1) {
      normal.setY(sign);
    } else {
      normal.setZ(sign);
    }
    const qreal depth = static_cast<qreal>(
        (viewMatrix * QVector4D(normal, 0.0F)).toVector3D().z());
    if (depth <= 1.0e-4) {
      continue;
    }

    NavigationCubeFaceProjection face;
    face.depth = depth;
    face.axisIndex = axisIndex;
    for (const int cornerIndex :
         faceCorners[static_cast<std::size_t>(faceIndex)]) {
      face.polygon <<
          projectedCorners[static_cast<std::size_t>(cornerIndex)];
    }
    faces.push_back(std::move(face));
  }
  std::sort(faces.begin(), faces.end(),
            [](const NavigationCubeFaceProjection &left,
               const NavigationCubeFaceProjection &right) {
              return left.depth < right.depth;
            });
  return faces;
}

float shortestEquivalentAngle(const float current, float target) {
  while (target - current > 180.0F) {
    target -= 360.0F;
  }
  while (target - current < -180.0F) {
    target += 360.0F;
  }
  return target;
}

QString modeLabel(const NativeViewport::InteractionMode mode) {
  switch (mode) {
  case NativeViewport::InteractionMode::Inspect:
    return QCoreApplication::translate("Workbench", "查看");
  case NativeViewport::InteractionMode::Move:
    return QCoreApplication::translate("Workbench", "移动模型");
  case NativeViewport::InteractionMode::Rotate:
    return QCoreApplication::translate("Workbench", "旋转模型");
  case NativeViewport::InteractionMode::Scale:
    return QCoreApplication::translate("Workbench", "缩放模型");
  case NativeViewport::InteractionMode::Select:
    return QCoreApplication::translate("Workbench", "选择");
  case NativeViewport::InteractionMode::Rectangle:
    return QCoreApplication::translate("Workbench", "框选");
  case NativeViewport::InteractionMode::Lasso:
    return QCoreApplication::translate("Workbench", "套索");
  case NativeViewport::InteractionMode::Brush:
    return QCoreApplication::translate("Workbench", "笔刷");
  case NativeViewport::InteractionMode::Crop:
    return QCoreApplication::translate("Workbench", "裁剪");
  }
  return {};
}

bool isTrimInteractionMode(const NativeViewport::InteractionMode mode) {
  switch (mode) {
  case NativeViewport::InteractionMode::Move:
  case NativeViewport::InteractionMode::Rotate:
  case NativeViewport::InteractionMode::Scale:
  case NativeViewport::InteractionMode::Select:
  case NativeViewport::InteractionMode::Rectangle:
  case NativeViewport::InteractionMode::Lasso:
  case NativeViewport::InteractionMode::Brush:
  case NativeViewport::InteractionMode::Crop:
    return true;
  case NativeViewport::InteractionMode::Inspect:
    return false;
  }
  return false;
}

Qt::CursorShape defaultInteractionCursor(
    const NativeViewport::InteractionMode mode) {
  if (mode == NativeViewport::InteractionMode::Move) {
    return Qt::SizeAllCursor;
  }
  if (mode == NativeViewport::InteractionMode::Rotate) {
    return Qt::CrossCursor;
  }
  if (mode == NativeViewport::InteractionMode::Scale) {
    return Qt::SizeFDiagCursor;
  }
  return mode == NativeViewport::InteractionMode::Rectangle ||
                 mode == NativeViewport::InteractionMode::Lasso ||
                 mode == NativeViewport::InteractionMode::Brush
             ? Qt::CrossCursor
             : Qt::ArrowCursor;
}

QString formatCount(const qint64 count) {
  if (count >= 1000000) {
    return QStringLiteral("%1 M").arg(static_cast<double>(count) / 1000000.0, 0,
                                      'f', 2);
  }
  if (count >= 1000) {
    return QStringLiteral("%1 K").arg(static_cast<double>(count) / 1000.0, 0,
                                      'f', 1);
  }
  return QString::number(count);
}

} // namespace

// The shader and VAO belong to the GL context, not to an individual photo.
// Toggling images must release the scene-dependent resources, not compile
// the identical program again.
struct NativeViewport::PhotoCompositor {
  QOpenGLShaderProgram compositor;
  QOpenGLShaderProgram estimateDepth;
  QOpenGLShaderProgram exteriorMask;
  QOpenGLShaderProgram resolve;
  QOpenGLVertexArrayObject vertices;
  bool linked = false;
  bool prepareResolve();
  bool resolveAttempted = false;

  static constexpr int gridSide = 40;
  static constexpr int gridCount = 6 * gridSide * gridSide;
  enum class GridPass { Mask, Matches, Direct };
  QOpenGLBuffer gridIndices{QOpenGLBuffer::IndexBuffer};
  QOpenGLVertexArrayObject gridVertices;
  bool gridAttempted = false;
  bool gridReady = false;
  void prepareGrid(QOpenGLExtraFunctions &gl);
  void drawGrid(QOpenGLExtraFunctions &gl, GridPass pass, bool surfel);

  // Only the existing orbit smoke executable can request the readback or fault.
  const int gridProbe = qEnvironmentVariableIsSet("GSW_PHOTO_GRID_QA") &&
      QCoreApplication::arguments().contains(QStringLiteral("--smoke-test-photo-orbit"))
      ? qEnvironmentVariableIntValue("GSW_PHOTO_GRID_QA") : 0;
  bool lostGridVao = false;
  unsigned reportedGridPasses = 0;
};

struct NativeViewport::PhotoOverlayGpu {
  struct DepthLayers {
    std::unique_ptr<QOpenGLFramebufferObject> surface;
    std::unique_ptr<QOpenGLFramebufferObject> weakSeed;
    std::unique_ptr<QOpenGLFramebufferObject> weakSupport;
    bool weakReady = false;
  };
  struct CoverageLayer {
    QString id;
    int generation;
    RenderMode mode;
    QMatrix4x4 placement;
    QVector3D translation;
    QQuaternion rotation;
    QVector3D scale;
    quint64 gaussianUploads;
    qsizetype renderedPoints, meshIndices, uploadedPoints, uploadedTriangles, deletedPoints;
    bool suspended;
    bool operator==(const CoverageLayer &) const = default;
  };
  struct CoverageFrame {
    QMatrix4x4 clipToCapture;
    QMatrix4x4 clipToWorld;
    QSize raster;
    qint64 imageKey;
    QString sourceId;
    QList<CoverageLayer> layers;
    bool sameOpticalCenter;
    bool surfaceFit;
    bool opaqueCover;
    float contextDepth;
    bool operator==(const CoverageFrame &) const = default;
  };
  GLuint photo = 0;
  bool filledAlpha = false;
  qint64 imageKey = 0;
  qint64 imageBytes = 0;
  DepthLayers capture;
  DepthLayers viewport;
  std::unique_ptr<QOpenGLFramebufferObject> exterior;
  std::unique_ptr<QOpenGLFramebufferObject> displayDepth;
  // Reuse the allocation only. Visibility and photo colours are frame-local.
  std::unique_ptr<QOpenGLFramebufferObject> matches;
  std::weak_ptr<SceneState> cachedScene;
  QMatrix4x4 cachedCaptureTransform;
  std::optional<QMatrix4x4> cachedViewportTransform;
  qsizetype cachedPointCount = 0;
  quint64 cachedOrderUploads = 0;
  quint64 cachedAttributeUploads = 0;
  int cachedGeneration = -1;
  GLuint coverageQuery = 0;
  std::optional<CoverageFrame> queryingCoverage, measuredCoverage;
  bool covered = false;
  bool coveragePollScheduled = false;
  int remainingCoveragePolls = 0;
};

NativeViewport::NativeViewport(QWidget *parent) : QOpenGLWidget(parent) {
  mResources = std::make_shared<ResourceBudgetController>();
  mResourceClock.start();
  mResourceBudgetTimer = new QTimer(this);
  // On Windows a coarse timer relies on low-priority WM_TIMER dispatch and can
  // starve behind continuous viewport updates. Keep the one-second interval,
  // but deliver resource observations independently of that idle-message path.
  mResourceBudgetTimer->setTimerType(Qt::PreciseTimer);
  mResourceBudgetTimer->setInterval(1000);
  connect(mResourceBudgetTimer, &QTimer::timeout, this,
          &NativeViewport::refreshResourceBudgets);
  mResourceBudgetTimer->start();
  setObjectName(QStringLiteral("nativeViewport"));
  setFocusPolicy(Qt::StrongFocus);
  setMouseTracking(true);
  setMinimumSize(0, 0);
  setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
  connect(&CameraMarkerSettings::instance(), &CameraMarkerSettings::sizeChanged, this, [this] {
    mCameraCardPress = -1;
    update();
  });
  AppLanguage::onChanged(this, [this]() {
    if (mNavigationHover.part != NavigationGizmoPart::None)
      updateNavigationGizmoHover(mPointerPosition);
    auto states = mSceneStates;
    if (!states.contains(mScene)) states.append(mScene);
    for (const auto &state : states) {
      if (!state->resourceLoading) {
        if (state->pointEditPreviewUnavailable)
          state->mSceneLoadMessage = QCoreApplication::translate(
              "Workbench", "当前预览无法应用已保存的删点，将保留工程中的删点记录。");
        else if (state->resourceUploadDeferred && !state->mSceneLoadMessage.isEmpty())
          state->mSceneLoadMessage = QCoreApplication::translate(
              "Workbench", "Insufficient GPU memory budget to show this model.");
        else if (state->resourceNeedsReload)
          state->mSceneLoadMessage = QCoreApplication::translate(
              "Workbench", "Insufficient memory for the mesh preview and texture.");
      }
    }
    // Presentation changes must not masquerade as a coordinate/data update:
    // owners use those signals to apply workspace TRS and rebuild the tree.
    // Presentation owners read the translated error via cameraTrajectoryError().
    update();
  });
  resetModelTransformHistory();

  mViewSnapTimer = new QTimer(this);
  mViewSnapTimer->setObjectName(QStringLiteral("viewSnapTimer"));
  mViewSnapTimer->setTimerType(Qt::PreciseTimer);
  mViewSnapTimer->setInterval(16);
  connect(mViewSnapTimer, &QTimer::timeout, this, [this]() {
    // Start time belongs to the user's request, not to a deferred global
    // animation-driver initialization. Delayed GUI dispatch catches up to
    // real elapsed time without extending the original 220-ms transition.
    const auto elapsed = mViewSnapClock.elapsed();
    const auto angles = cameraSnapAngles(mSnapStartAngles, mSnapTargetAngles, elapsed);
    mYawDegrees = angles.yawDegrees;
    mPitchDegrees = angles.pitchDegrees;
    mRollDegrees = angles.rollDegrees;
    if (elapsed >= cameraSnapDurationMilliseconds) mViewSnapTimer->stop();
    update();
  });
  mTrainingGpuPreviewTimer = new QTimer(this);
  mTrainingGpuPreviewTimer->setObjectName(QStringLiteral("trainingPreviewPollTimer"));
  mTrainingGpuPreviewTimer->setTimerType(Qt::PreciseTimer);
  mTrainingGpuPreviewTimer->setInterval(kProcessingRefreshIntervalMs);
  connect(mTrainingGpuPreviewTimer, &QTimer::timeout, this,
          [this] {
            if (mProcessingPreviewVisible && isVisible() && !window()->isMinimized()) update();
          });
  mFrameRefreshTimer = new QTimer(this);
  mFrameRefreshTimer->setObjectName(QStringLiteral("viewportUploadRefreshTimer"));
  mFrameRefreshTimer->setTimerType(Qt::PreciseTimer);
  mFrameRefreshTimer->setInterval(0);
  connect(mFrameRefreshTimer, &QTimer::timeout, this,
          [this] {
            // The context may have been lost since this timer was armed.
            if (!isValid()) {
              mFrameRefreshTimer->stop();
              return;
            }
            if (isVisible() && !window()->isMinimized()) update();
          });
  mLiveFrameRefreshTimer = new QTimer(this);
  mLiveFrameRefreshTimer->setObjectName(QStringLiteral("viewportLiveFrameRefreshTimer"));
  mLiveFrameRefreshTimer->setSingleShot(true);
  mLiveFrameRefreshTimer->setTimerType(Qt::PreciseTimer);
  mLiveFrameRefreshTimer->setInterval(kLiveRefreshDelayMs);
  connect(mLiveFrameRefreshTimer, &QTimer::timeout, this, [this] {
    if (liveFrameRefreshAllowed()) update();
  });
  mPresentationIdleTimer = new QTimer(this);
  mPresentationIdleTimer->setObjectName(QStringLiteral("viewportPresentationIdleTimer"));
  mPresentationIdleTimer->setSingleShot(true);
  mPresentationIdleTimer->setInterval(350);
  connect(mPresentationIdleTimer, &QTimer::timeout, this, [this] {
    if (frameTimingBurstActive()) {
      mPresentationWaiting = true;
      // Recheck a stalled live frame, drag or worker without inventing a
      // presentation or starting a second refresh loop.
      mPresentationIdleTimer->start();
    } else {
      pausePresentationMetrics();
      return;
    }
    refreshViewportPresentation();
    emit viewportPresentationChanged();
  });
  mViewportStatusLabel = new QLabel(this);
  mViewportStatusLabel->setObjectName(QStringLiteral("viewportStatusLabel"));
  mViewportStatusLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
  mViewportStatusLabel->setTextFormat(Qt::PlainText);
  mViewportDetailsButton = new QToolButton(this);
  mViewportDetailsButton->setObjectName(QStringLiteral("viewportDetailsButton"));
  mViewportDetailsButton->setAutoRaise(true);
  AppLanguage::bind(mViewportDetailsButton, "toolTip", AppLanguage::source("视口详情"));
  AppLanguage::bind(mViewportDetailsButton, "accessibleName", AppLanguage::source("视口详情"));
  connect(mViewportDetailsButton, &QToolButton::clicked, this, &NativeViewport::viewportDetailsRequested);
  AppLanguage::onChanged(this, [this] { refreshViewportPresentation(); });
  connect(this, &QOpenGLWidget::frameSwapped, this, [this]() {
    // Qt emits frameSwapped for top-level composition, including unrelated
    // status-label repaints that reuse this widget's existing FBO. Count only
    // a newly rendered viewport image that has actually reached composition.
    if (mPresentedFrameSerial == mRenderedFrameSerial) return;
    mPresentedFrameSerial = mRenderedFrameSerial;
    if (mRenderDiagnostics) mRenderDiagnostics->presented(this, mPresentedFrameSerial);
    if (!presentationCanBeSampled()) {
      pausePresentationMetrics();
      return;
    }
    mFrameRateCounter.frameCompleted(FrameRateCounter::Clock::now());
    mPresentationIdle = false;
    mPresentationWaiting = false;
    mPresentationIdleTimer->start();
    emit frameMetricsChanged(mFrameRateCounter.framesPerSecond(),
                             mFrameRateCounter.averageFrameMilliseconds());
    refreshViewportPresentation();
    emit viewportPresentationChanged();
    // Like the SIBR viewer loop, request the next image after presentation.
    // Yield to Qt input and composition, and never add another cadence while
    // uploads or the live training mapping already drive the viewport.
    if (liveFrameRefreshAllowed())
      mLiveFrameRefreshTimer->start(mProcessingActive ? kProcessingRefreshIntervalMs : kLiveRefreshDelayMs);
  });
  const QString diagnosticsRoot = qEnvironmentVariable("GSW_RENDER_DIAGNOSTICS_DIR");
  if (!diagnosticsRoot.isEmpty())
    mRenderDiagnostics = std::make_unique<RenderFrameDiagnostics>(diagnosticsRoot);
  monitorRefreshWindow();
  refreshViewportPresentation();
}

NativeViewport::~NativeViewport() {
  ++*mCameraPhotoEpoch;
  ++*mCalibratedPhotoEpoch;
  disconnect(mPhotoContextDestruction);
  releaseCalibratedPhotoGl();
  disconnect(mLichtFeldContextDestruction);
  releaseLichtFeldTrainingProgram();
  if (context() != nullptr && context()->isValid()) {
    makeCurrent();
    mTrainingGpuPreview.release();
    releaseSceneBuffers();
    for (const auto &scene : mSceneStates) {
      if (scene == mScene) continue;
      QScopedValueRollback<std::shared_ptr<SceneState>> scope(mScene, scene);
      releaseSceneBuffers();
    }
    if (mProcessingScene && mProcessingScene != mScene &&
        !mSceneStates.contains(mProcessingScene)) {
      QScopedValueRollback<std::shared_ptr<SceneState>> scope(mScene, mProcessingScene);
      releaseSceneBuffers();
    }
    mDepthOverlayVertexArray.destroy();
    mGridVertexArray.destroy();
    mDepthOverlayBuffer.destroy();
    mRenderDiagnostics.reset();
    doneCurrent();
  }
}

ResourceBudgetPolicy NativeViewport::resourceBudgetPolicy() const {
  return mResources->policy();
}

void NativeViewport::setResourceBudgetPolicy(const ResourceBudgetPolicy &policy) {
  mResources->setPolicy(policy);
  for (const auto &state : mSceneStates) {
    state->resourceRetryAfterMs = 0;
    state->resourceResidentUploadFailed = false;
  }
  mScene->resourceRetryAfterMs = 0;
  mScene->resourceResidentUploadFailed = false;
  refreshResourceBudgets();
  update();
}

ResourceBudgetStatus NativeViewport::resourceBudgetStatus() const {
  auto status = mResources->status();
  status.loadingMeshCount = 0;
  auto states = mSceneStates;
  if (!states.contains(mScene)) states.append(mScene);
  for (const auto &state : states) {
    if (state->mHasMesh) {
      if (state->mMeshCache.isValid()) ++status.pagedMeshCount;
      else ++status.residentMeshCount;
    }
    if (state->resourceLoading) ++status.loadingMeshCount;
  }
  return status;
}

GaussianMemory NativeViewport::gaussianMemory() const {
  GaussianMemory usage;
  auto states = mSceneStates;
  if (!states.contains(mScene)) states.append(mScene);
  if (mProcessingScene && !states.contains(mProcessingScene)) states.append(mProcessingScene);
  for (const auto &state : std::as_const(states)) {
    // Old stores can outlive a clear or a change to a non-Gaussian source.
    state->gaussianGpu.accountStorage(usage, state->gaussianRequests,
                                     state->mPendingVertices, state->mSphericalHarmonics);
    state->depthSorter.accountStorage(usage);
    if (!state->mHasGaussianAttributes) continue; // XYZ/RGB pages have no splat payload
    usage.add(state->mHasSurfelAttributes ? usage.layers2D : usage.layers3D, 1);
    if (!state->visible) usage.add(usage.hidden, 1);
    if (state->mRenderMode == RenderMode::Gaussians && state->buffersInitialized &&
        state->mRenderedPointCount > 0)
      usage.add(state->indexedGaussians ? usage.indexed : usage.compatible, 1);
    if (state->gaussianGpu.shDegree() >= 0) usage.add(usage.shReady, 1);
    usage.add(usage.source, state->mSourceVertexCount);
    usage.add(usage.preview, state->mPreviewVertices.size());
    usage.add(usage.retained, state->mRenderedPointCount);
    usage.add(usage.shRecords, state->mSphericalHarmonics.sourceIndices.size());
    usage.capacity(usage.ledgerRam, state->mSourcePositions);
    usage.capacity(usage.ledgerRam, state->mPreviewVertices);
    usage.capacity(usage.ledgerRam, state->mPendingVertices);
    usage.capacity(usage.ledgerRam, state->mSphericalHarmonics.coefficients);
    usage.capacity(usage.ledgerRam, state->mSphericalHarmonics.sourceIndices);
    usage.add(usage.ledgerPointGpu, state->resourcePointGpuBytes);
    if (state->mPointUploadPending)
      usage.add(usage.pendingPointGpu, state->mPendingVertices.size(), sizeof(PointCloudVertex));
  }
  usage.add(usage.extraRam, usage.vertexRam);
  usage.add(usage.extraRam, usage.sortRam);
  return usage;
}

void NativeViewport::updateManagedResourceUsage() {
  qint64 ram = mProcessingReferenceImage.sizeInBytes() + mCalibratedPhotoRead.pixels.sizeInBytes();
  qint64 gpu = 0;
  if (mPhotoOverlayGpu) {
    const auto layerBytes = [](const auto &layers) -> qint64 {
      const auto bytes = [](const auto &fbo, qint64 stride) {
        return fbo ? qint64(fbo->width()) * fbo->height() * stride : 0;
      };
      return bytes(layers.surface, 8) + bytes(layers.weakSeed, 8) + bytes(layers.weakSupport, 2);
    };
    gpu += mPhotoOverlayGpu->imageBytes + layerBytes(mPhotoOverlayGpu->capture) +
           layerBytes(mPhotoOverlayGpu->viewport);
    if (const auto &mask = mPhotoOverlayGpu->exterior)
      gpu += qint64(mask->width()) * mask->height(); // R8, no depth or multisampling.
    if (const auto &depth = mPhotoOverlayGpu->displayDepth)
      gpu += qint64(depth->width()) * depth->height() * 8; // RG32F, display only.
    if (const auto &matches = mPhotoOverlayGpu->matches)
      gpu += qint64(matches->width()) * matches->height() * 4; // RGBA8, no depth.
  }
  auto states = mSceneStates;
  if (!states.contains(mScene)) states.append(mScene);
  if (mProcessingScene && !states.contains(mProcessingScene)) states.append(mProcessingScene);
  for (const auto &state : states) {
    ram += state->mSourcePositions.capacity() * qint64(sizeof(PointPosition)) +
           state->mPreviewVertices.capacity() * qint64(sizeof(PointCloudVertex)) +
           state->mPendingVertices.capacity() * qint64(sizeof(PointCloudVertex)) +
           state->mPendingMeshVertices.capacity() * qint64(sizeof(MeshVertex)) +
           state->mPendingMeshIndices.capacity() * qint64(sizeof(quint32)) +
           state->mPendingMeshTexture.sizeInBytes();
    for (const auto &page : state->mPendingMeshCachePages)
      ram += page.vertices.capacity() * qint64(sizeof(MeshVertex)) +
             page.indices.capacity() * qint64(sizeof(quint32));
    for (const auto &page : state->mPendingPointCachePages)
      ram += page.vertices.capacity() * qint64(sizeof(PointPreviewVertex));
    ram += state->mSphericalHarmonics.coefficients.capacity() * qint64(sizeof(float)) +
           state->mSphericalHarmonics.sourceIndices.capacity() * qint64(sizeof(quint32));
    gpu += state->resourcePointGpuBytes + state->resourceMeshGpuBytes +
           state->resourceTextureGpuBytes + state->mMeshCacheResidentBytes +
           state->mPointCacheResidentBytes;
  }
  mResources->setManagedUsage(ram, gpu);
}

void NativeViewport::refreshResourceBudgets() {
  if (meshPagingQaEnabled()) {
    static qint64 lastTickMs = -1000;
    static int observations = 0;
    const qint64 now = mResourceClock.elapsed();
    if (observations < 96 && now - lastTickMs >= 1000) {
      lastTickMs = now;
      ++observations;
      qInfo() << "MESH_BUDGET_TICK_QA:" << "elapsed ms" << now
              << "timer active/from timer" << (mResourceBudgetTimer && mResourceBudgetTimer->isActive())
              << (sender() == mResourceBudgetTimer) << "rebalancing/processing"
              << mResourceRebalancing << mProcessingActive
              << "context valid/current" << (context() && context()->isValid())
              << (context() && QOpenGLContext::currentContext() == context());
    }
  }
  updateManagedResourceUsage();
  SystemResourceSnapshot snapshot;
  const bool currentAlready = context() && QOpenGLContext::currentContext() == context();
  if (context() && context()->isValid()) {
    if (!currentAlready) makeCurrent();
    snapshot = SystemResourceProbe::probe(context());
    if (!currentAlready) doneCurrent();
  } else {
    snapshot = SystemResourceProbe::probe();
  }
  mResources->updateSnapshot(snapshot);
  const auto status = mResources->status();
  mMeshCacheGpuBudgetBytes = static_cast<qsizetype>(status.effectiveGpuBudgetBytes);
  mPointCacheGpuBudgetBytes = mMeshCacheGpuBudgetBytes;
  if (context() && context()->isValid()) {
    const bool alreadyCurrent = QOpenGLContext::currentContext() == context();
    if (!alreadyCurrent) makeCurrent();
    auto states = mSceneStates;
    if (!states.contains(mScene)) states.append(mScene);
    trimHiddenPageCaches(0);
    for (const auto &state : states) {
      QScopedValueRollback<std::shared_ptr<SceneState>> scope(mScene, state);
      evictMeshCacheUntilFits(0);
      evictPointCacheUntilFits(0);
      state->mMeshCacheFailedNodes.clear();
      state->mPointCacheFailedNodes.clear();
    }
    if (!alreadyCurrent) doneCurrent();
  }
  // Page caches are disposable. Trim them against this probe's target before
  // deciding whether an otherwise-fitting complete mesh needs a costly reload.
  rebalanceResourceResidency();
  emit resourceBudgetStatusChanged();
}

qsizetype NativeViewport::sharedPageGpuBudget() const {
  const auto status = mResources->status();
  qint64 cacheBytes = 0;
  qint64 owners = 0;
  auto states = mSceneStates;
  if (!states.contains(mScene)) states.append(mScene);
  for (const auto &state : states) {
    cacheBytes += state->mMeshCacheResidentBytes + state->mPointCacheResidentBytes;
    if (state->visible && (state->mMeshCache.isValid() || state->mPointCache.isValid())) ++owners;
  }
  const qint64 mandatory = std::max<qint64>(0, status.managedGpuBytes - cacheBytes);
  const qint64 pool = std::max<qint64>(0,
      // Use the target captured by the last hardware probe for this trim pass.
      // A freed page is not immediately credited to an old free-memory sample;
      // recomputing that conservative target after every deletion would keep
      // lowering it and evict the entire cache instead of only the shortfall.
      qint64(mMeshCacheGpuBudgetBytes) - mandatory - status.reservedGpuBytes);
  // Hidden pages stay warm while there is room, but cannot reduce a visible
  // layer's fair share. Actual allocations still pass the shared controller;
  // trimHiddenPageCaches physically releases lower-priority pages on demand.
  if (!mScene->visible)
    return mScene->mMeshCacheResidentBytes + mScene->mPointCacheResidentBytes;
  return static_cast<qsizetype>(pool / std::max<qint64>(1, owners));
}

void NativeViewport::trimHiddenPageCaches(const qsizetype requiredBytes) {
  if (!context() || !context()->isValid()) return;
  const bool alreadyCurrent = QOpenGLContext::currentContext() == context();
  if (!alreadyCurrent) makeCurrent();
  updateManagedResourceUsage();
  const auto observed = mResources->status();
  qint64 needed = std::max<qint64>(0, observed.managedGpuBytes + observed.reservedGpuBytes +
      std::max<qsizetype>(0, requiredBytes) - qint64(mMeshCacheGpuBudgetBytes));
  auto states = mSceneStates;
  if (!states.contains(mScene)) states.append(mScene);
  for (const auto &state : states) {
    if (needed <= 0) break;
    if (state->visible) continue;
    QScopedValueRollback<std::shared_ptr<SceneState>> scope(mScene, state);
    while (needed > 0 && !state->mFullResolutionPointGpuChunks.isEmpty()) {
      const auto oldest = std::min_element(state->mFullResolutionPointGpuChunks.cbegin(),
          state->mFullResolutionPointGpuChunks.cend(), [](const auto &a, const auto &b) {
            return a.lastUsedFrame < b.lastUsedFrame;
          });
      const auto chunk = state->mFullResolutionPointGpuChunks.takeAt(
          oldest - state->mFullResolutionPointGpuChunks.cbegin());
      if (chunk.buffer) glDeleteBuffers(1, &chunk.buffer);
      if (chunk.vertexArray) glDeleteVertexArrays(1, &chunk.vertexArray);
      state->mPointCacheResidentBytes -= chunk.byteCount;
      state->mUploadedFullResolutionPointCount -= chunk.pointCount;
      needed -= chunk.byteCount;
      updateManagedResourceUsage();
    }
    while (needed > 0 && !state->mFullResolutionMeshGpuChunks.isEmpty()) {
      const auto oldest = std::min_element(state->mFullResolutionMeshGpuChunks.cbegin(),
          state->mFullResolutionMeshGpuChunks.cend(), [](const auto &a, const auto &b) {
            return a.lastUsedFrame < b.lastUsedFrame;
          });
      const auto chunk = state->mFullResolutionMeshGpuChunks.takeAt(
          oldest - state->mFullResolutionMeshGpuChunks.cbegin());
      if (chunk.indexBuffer) glDeleteBuffers(1, &chunk.indexBuffer);
      if (chunk.vertexBuffer) glDeleteBuffers(1, &chunk.vertexBuffer);
      if (chunk.vertexArray) glDeleteVertexArrays(1, &chunk.vertexArray);
      state->mMeshCacheResidentBytes -= chunk.byteCount;
      state->mUploadedFullResolutionMeshTriangleCount -= chunk.indexCount / 3;
      needed -= chunk.byteCount;
      updateManagedResourceUsage();
    }
  }
  if (!alreadyCurrent) doneCurrent();
}

void NativeViewport::finishResourceUpload() {
  updateManagedResourceUsage();
  if (!mScene->resourceLoadReservation || mScene->mPointUploadPending ||
      mScene->mMeshUploadPending || mScene->mMeshTextureUploadPending) return;
  mScene->resourceLoadReservation.reset();
  emit resourceBudgetStatusChanged();
}

void NativeViewport::deferHiddenResourceUpload() {
  if (mScene->visible || mScene->resourceLoading || !mScene->resourceLoadReservation) return;
  // CPU results are now owned by SceneState and must become managed usage
  // before the loader's temporary peak reservation is relinquished. No GL
  // storage is allocated for an invisible source just to finish its lease.
  updateManagedResourceUsage();
  (void)mScene->resourceLoadReservation->tryResize(0, 0);
  mScene->resourceLoadReservation.reset();
  mScene->resourceUploadDeferred = mScene->mPointUploadPending || mScene->mMeshUploadPending ||
      mScene->mMeshTextureUploadPending;
}

bool NativeViewport::admitDeferredResourceUpload() {
  if (!mScene->resourceUploadDeferred) return true;
  if (!mScene->visible || mScene->resourceLoading) return false;
  qint64 pendingGpu = 0;
  const auto appendCost = [&](qsizetype count, qsizetype stride) {
    if (count < 0 || stride < 0 || (stride > 0 && count > std::numeric_limits<qint64>::max() / stride)) return false;
    const qint64 bytes = qint64(count) * qint64(stride);
    if (bytes > std::numeric_limits<qint64>::max() - pendingGpu) return false;
    pendingGpu += bytes;
    return true;
  };
  // This guards the native staging buffers accounted by this controller.
  // Gaussian attribute/CUDA allocations retain their existing independent
  // accounting; this is not a new global Gaussian VRAM-budget guarantee.
  bool valid = !mScene->mPointUploadPending || appendCost(mScene->mPendingVertices.size(), sizeof(PointCloudVertex));
  if (mScene->mMeshUploadPending)
    valid = valid && appendCost(mScene->mPendingMeshVertices.size(), sizeof(MeshVertex)) &&
        appendCost(mScene->mPendingMeshIndices.size(), sizeof(quint32));
  if (mScene->mMeshTextureUploadPending && !mScene->mPendingMeshTexture.isNull()) {
    const auto &image = mScene->mPendingMeshTexture;
    int width = image.width(), height = image.height();
    // uploadPendingMeshTexture generates the complete RGBA8 mip chain. Admit
    // every level, not just the base image; hardware downsizing only reduces
    // this conservative estimate of the original dimensions.
    do {
      valid = valid && appendCost(height, qint64(width) * 4);
      if (width == 1 && height == 1) break;
      width = std::max(1, width / 2);
      height = std::max(1, height / 2);
    } while (valid);
  }
  if (!valid) {
    mScene->mSceneLoadMessage = QCoreApplication::translate("Workbench", "Insufficient GPU memory budget to show this model.");
    return false;
  }
  if (mScene->mHasMesh && !mScene->mMeshCache.isValid()) {
    const qint64 residentGpu = mScene->resourcePointGpuBytes + mScene->resourceMeshGpuBytes + mScene->resourceTextureGpuBytes;
    pendingGpu = std::max(pendingGpu, std::max<qint64>(0, mScene->resourceResidentGpuBytes - residentGpu));
  }
  trimHiddenPageCaches(pendingGpu);
  updateManagedResourceUsage();
  auto reservation = mResources->createReservation();
  if (!reservation->tryResize(0, pendingGpu)) {
    mScene->mSceneLoadMessage = QCoreApplication::translate("Workbench", "Insufficient GPU memory budget to show this model.");
    if (mScene->mHasMesh && !mScene->mMeshCache.isValid()) {
      // The previously hidden complete mesh may no longer fit alongside the
      // visible collection. Use the existing admitted paged loader, not an
      // unchecked VBO allocation. Mesh sources have no point-crop edit model.
      mScene->resourceNeedsReload = true;
      mScene->resourceForcePagedRetry = true;
      mScene->resourceRetryAfterMs = mResourceClock.elapsed();
    }
    return false;
  }
  mScene->resourceLoadReservation = std::move(reservation);
  mScene->resourceUploadDeferred = false;
  mScene->resourceNeedsReload = false;
  mScene->resourceForcePagedRetry = false;
  mScene->mSceneLoadMessage.clear();
  emit resourceBudgetStatusChanged();
  return true;
}

void NativeViewport::discardResidentMeshStorage() {
  const bool alreadyCurrent = QOpenGLContext::currentContext() == context();
  if (!alreadyCurrent) makeCurrent();
  releaseSceneBuffers();
  if (!alreadyCurrent) doneCurrent();
  // QList's initializer-list assignment can retain the old capacity.
  // Release staging storage before the paged loader requests its RAM lease.
  mScene->mPreviewVertices = QVector<PointCloudVertex>{};
  mScene->mSourcePositions = QVector<PointPosition>{};
  mScene->mPendingVertices = QVector<PointCloudVertex>{};
  mScene->mPendingMeshVertices = QVector<MeshVertex>{};
  mScene->mPendingMeshIndices = QVector<quint32>{};
  mScene->mPendingMeshTexture = {};
  mScene->mRenderedPointCount = 0;
  mScene->mRenderedMeshIndexCount = 0;
  mScene->resourceLoadReservation.reset();
  mScene->resourceUploadDeferred = false;
  mScene->mPointUploadPending = false;
  mScene->mMeshUploadPending = false;
  mScene->mMeshTextureUploadPending = false;
  updateManagedResourceUsage();
}

void NativeViewport::rebalanceResourceResidency() {
  if (mResourceRebalancing || mProcessingActive || !context() || !context()->isValid()) return;
  QScopedValueRollback<bool> guard(mResourceRebalancing, true);
  auto states = mSceneStates;
  if (!states.contains(mScene)) states.append(mScene);
  const auto active = mScene;
  for (const auto &state : states) {
    // Hiding is not an instruction to reload or promote a background source.
    // Retain its existing representation until reveal or real visible demand.
    if (!state->visible) continue;
    const auto qaObservation = [this, &state](const char *stage,
                                             const ResourceReservation *lease = nullptr) {
      if (!meshPagingQaEnabled()) return;
      // Diagnostic only: at most one observation per source/stage each second.
      static QHash<QString, qint64> lastObservation;
      const QString key = state->mRequestedScenePath + QLatin1Char('\n') + QString::fromLatin1(stage);
      const qint64 now = mResourceClock.elapsed();
      if (!lastObservation.contains(key) && lastObservation.size() >= 128) return;
      if (lastObservation.contains(key) && now - lastObservation.value(key) < 1000) return;
      lastObservation.insert(key, now);
      const auto observed = mResources->status();
      const auto policy = mResources->policy();
      const qint64 replaceableGpu = state->resourcePointGpuBytes + state->resourceMeshGpuBytes +
          state->resourceTextureGpuBytes + state->mMeshCacheResidentBytes + state->mPointCacheResidentBytes;
      const qint64 otherGpu = std::max<qint64>(0, observed.managedGpuBytes - replaceableGpu);
      const qint64 remainingGpu = std::max<qint64>(0,
          observed.effectiveGpuBudgetBytes - otherGpu - observed.reservedGpuBytes);
      qInfo() << "MESH_RESIDENCY_QA:" << state->id << state->mRequestedScenePath << stage
              << "mesh/paged/loading/loadLease/reload/forcePaged/uploadFailed/storageSupported"
              << state->mHasMesh << state->mMeshCache.isValid() << state->resourceLoading
              << bool(state->resourceLoadReservation) << state->resourceNeedsReload << state->resourceForcePagedRetry
              << state->resourceResidentUploadFailed << state->resourceResidentStorageSupported
              << "retry remaining ms" << state->resourceRetryAfterMs - now
              << "estimate RAM/GPU" << state->resourceResidentRamPeakBytes << state->resourceResidentGpuBytes
              << "replaceable/other/remaining GPU" << replaceableGpu << otherGpu << remainingGpu
              << "managed RAM/GPU" << observed.managedRamBytes << observed.managedGpuBytes
              << "reserved RAM/GPU" << observed.reservedRamBytes << observed.reservedGpuBytes
              << "effective RAM/GPU/captured GPU" << observed.effectiveRamBudgetBytes
              << observed.effectiveGpuBudgetBytes << mMeshCacheGpuBudgetBytes
              << "policy mode/RAM MiB/GPU MiB" << int(policy.mode) << policy.ramLimitMiB << policy.gpuLimitMiB
              << "temporary lease refused" << (lease && lease->admissionWasRefused());
    };
    qaObservation("candidate");
    if (state == mProcessingScene && mProcessingPreviewPaused) continue;
    if (state->resourceNeedsReload && !state->resourceLoading &&
        state->resourceRetryAfterMs <= mResourceClock.elapsed() &&
        !state->mRequestedScenePath.isEmpty()) {
      QScopedValueRollback<std::shared_ptr<SceneState>> scope(mScene, state);
      QScopedValueRollback<bool> background(mRenderingInactiveScene, state != active);
      ++state->mSceneGeneration;
      state->resourceRetryAfterMs = mResourceClock.elapsed() + 10000;
      qaObservation("reload-needed");
      if (state->resourceForcePagedRetry) discardResidentMeshStorage();
      startSceneLoad(state->mRequestedScenePath, false, true, state->resourceForcePagedRetry);
      continue;
    }
    if (state->resourceUploadDeferred) {
      QScopedValueRollback<std::shared_ptr<SceneState>> scope(mScene, state);
      QScopedValueRollback<bool> background(mRenderingInactiveScene, state != active);
      if (admitDeferredResourceUpload()) update();
      continue;
    }
    if (!state->mHasMesh || state->resourceLoading || state->resourceLoadReservation ||
        state->mScenePath.isEmpty() || state->resourceRetryAfterMs > mResourceClock.elapsed()) continue;
    updateManagedResourceUsage();
    auto budget = mResources->status();
    // Compare GPU usage with the target captured before this trim pass. A freed
    // cache page is not immediately credited by an old hardware observation;
    // recomputing its shortfall here would subtract it twice and demote a mesh
    // even after the requested amount of disposable storage was released.
    const bool pressure = budget.managedGpuBytes > qint64(mMeshCacheGpuBudgetBytes) ||
                          budget.managedRamBytes > budget.effectiveRamBudgetBytes;
    QScopedValueRollback<std::shared_ptr<SceneState>> scope(mScene, state);
    QScopedValueRollback<bool> background(mRenderingInactiveScene, state != active);
    if (pressure && !state->mMeshCache.isValid()) {
      // Relinquish old storage before reserving a smaller representation. The
      // model identity, transform and navigation state stay intact.
      discardResidentMeshStorage();
      ++state->mSceneGeneration;
      state->resourceRetryAfterMs = mResourceClock.elapsed() + 5000;
      startSceneLoad(state->mScenePath, false, true, true);
    } else if (!pressure && !state->resourceResidentUploadFailed &&
               state->resourceResidentStorageSupported && state->mMeshCache.isValid() &&
               state->resourceResidentRamPeakBytes > 0 && state->resourceResidentGpuBytes > 0) {
      const qint64 replaceable = state->resourcePointGpuBytes + state->resourceMeshGpuBytes +
          state->resourceTextureGpuBytes + state->mMeshCacheResidentBytes + state->mPointCacheResidentBytes;
      trimHiddenPageCaches(std::max<qint64>(0, state->resourceResidentGpuBytes - replaceable));
      budget = mResources->status();
      auto reservation = mResources->createReservation();
      if (!reservation->tryResize(state->resourceResidentRamPeakBytes,
                                  state->resourceResidentGpuBytes)) {
        qaObservation("complete-admission-refused", reservation.get());
        // Promotion replaces this model's disposable page storage; requiring
        // both representations to coexist would let a full cache permanently
        // starve a resident mesh that fits the same total budget. Preflight the
        // final GPU cost, reserve the CPU peak, then physically release old GPU
        // storage before the normal atomic admission (never credit unfreed VRAM).
        const qint64 replaceableGpu = state->resourcePointGpuBytes +
            state->resourceMeshGpuBytes + state->resourceTextureGpuBytes +
            state->mMeshCacheResidentBytes + state->mPointCacheResidentBytes;
        const qint64 otherGpu = std::max<qint64>(0,
            budget.managedGpuBytes - replaceableGpu);
        const qint64 remainingGpu = std::max<qint64>(0,
            budget.effectiveGpuBudgetBytes - otherGpu - budget.reservedGpuBytes);
        if (state->resourceResidentGpuBytes > remainingGpu ||
            !reservation->tryResize(state->resourceResidentRamPeakBytes, 0)) {
          qaObservation("replacement-admission-refused", reservation.get());
          continue;
        }
        qaObservation("replacement-CPU-admitted", reservation.get());
        ++state->mSceneGeneration;
        state->resourceLoading = true;
        state->mPendingMeshCachePages.clear();
        state->mPendingPointCachePages.clear();
        state->resourceMeshPageReservations.clear();
        state->resourcePointPageReservations.clear();
        state->mMeshCacheReadsInFlight.clear();
        state->mPointCacheReadsInFlight.clear();
        ++state->mPointCacheReadEpoch;
        discardResidentMeshStorage();
        refreshResourceBudgets();
        // If external pressure changed during replacement, the loader can
        // safely choose paging with this CPU lease instead of overcommitting.
        (void)reservation->tryResize(state->resourceResidentRamPeakBytes,
                                     state->resourceResidentGpuBytes);
        qaObservation("replacement-after-release", reservation.get());
      } else {
        qaObservation("complete-admitted", reservation.get());
        ++state->mSceneGeneration;
      }
      state->resourceRetryAfterMs = mResourceClock.elapsed() + 5000;
      qaObservation("promotion-load", reservation.get());
      startSceneLoad(state->mScenePath, false, true, false, std::move(reservation));
    }
  }
}

void NativeViewport::releaseSceneBuffers() {
  mScene->gaussianGpu.release();
  mScene->gaussianRequests = {};
  mScene->depthSorter = GaussianDepthSorter{}; // compatibility path owns separate scratch
  mScene->indexedGaussians = false;
  mScene->sortDirectionValid = false;
  releaseFullResolutionPointCloud();
  releaseFullResolutionMesh();
  releaseMeshTexture();
  mScene->mGaussianVertexArray.destroy();
  mScene->mMeshVertexArray.destroy();
  mScene->mPointVertexArray.destroy();
  mScene->mMeshIndexBuffer.destroy();
  mScene->mMeshVertexBuffer.destroy();
  mScene->mPointBuffer.destroy();
  mScene->resourcePointGpuBytes = 0;
  mScene->resourceMeshGpuBytes = 0;
  mScene->buffersInitialized = false;
}

const NativeViewport::SceneState &NativeViewport::coordinateReferenceScene() const {
  // The collection's persisted order, not the selection, owns its reference.
  // Task observations are an isolated layer and retain their own frame.
  if (mScene == mProcessingScene || mSceneStates.isEmpty()) return *mScene;
  return *mSceneStates.first();
}

SceneCoordinateInfo NativeViewport::sceneReferenceCoordinates() const {
  return coordinateReferenceScene().mSceneCoordinates;
}

double NativeViewport::sourceToReferenceUnitScale(const SceneState &state) const {
  const auto &source = state.mSceneCoordinates;
  const auto reference = sceneReferenceCoordinates();
  const auto mapping=sceneDisplayMapping(source,reference);
  if(mapping.verifiedAlignment)return mapping.lengthScale*source.displayScale/reference.displayScale;
  const auto sourceRatio = sceneMetresPerCoordinate(source);
  const auto referenceRatio = sceneMetresPerCoordinate(reference);
  if (!sourceRatio || !referenceRatio)
    return 1.0; // Unknown units are not silently assumed to be metres.
  return *sourceRatio / *referenceRatio;
}

double NativeViewport::sourceToSceneUnitScale() const {
  return sourceToReferenceUnitScale(*mScene);
}

QString NativeViewport::sceneCoordinateSummary() const {
  const auto reference = sceneReferenceCoordinates();
  if (mSceneStates.isEmpty() && mScene->mRequestedScenePath.isEmpty()) return QStringLiteral("-");
  if (!reference.valid) return coordinateReferenceScene().resourceLoading
      ? QCoreApplication::translate("Workbench", "坐标信息加载中")
      : QCoreApplication::translate("Workbench", "坐标关系未确认");
  bool unknown = !reference.unitDeclared || reference.coordinateReferenceSystem.isEmpty();
  bool unitConflict = reference.hasUnitConflict() || mScene->mSceneCoordinates.hasUnitConflict();
  bool verified = !displayedSceneStates().isEmpty();
  for (const auto &state : displayedSceneStates()) {
    const auto &source = state->mSceneCoordinates;
    if (!source.valid) return state->resourceLoading
        ? QCoreApplication::translate("Workbench", "坐标信息加载中")
        : QCoreApplication::translate("Workbench", "坐标关系未确认");
    const bool sameCanonical=sceneDisplayMapping(source, reference).verifiedAlignment;
    unitConflict |= source.hasUnitConflict();
    verified &= sameCanonical;
    if (!sameCanonical && !source.coordinateReferenceSystem.isEmpty() && !reference.coordinateReferenceSystem.isEmpty() &&
        source.coordinateReferenceSystem != reference.coordinateReferenceSystem)
      return QCoreApplication::translate("Workbench", "CRS 不同 · 需要配准或重投影");
    unknown |= !source.unitDeclared || source.coordinateReferenceSystem.isEmpty();
  }
  if (unitConflict) return QCoreApplication::translate("Workbench", "单位声明冲突 · 请核对图层单位");
  if(verified)return QCoreApplication::translate("Workbench", "同源坐标链已验证 · 框架与单位已统一（不代表精度验证）");
  return unknown ? QCoreApplication::translate("Workbench", "坐标关系未确认") :
      QCoreApplication::translate("Workbench", "相同 CRS · 单位已统一（不代表精度验证）");
}

QString NativeViewport::sceneCoordinateDetail() const {
  if (mSceneStates.isEmpty() && mScene->mRequestedScenePath.isEmpty()) return {};
  const auto &reference = coordinateReferenceScene();
  QString result = QCoreApplication::translate("Workbench",
      "场景参考：%1\n场景单位：%2\n当前源单位：%3\n源坐标→场景单位倍率：%4\n共用世界坐标显示，不按模型大小自动归一化。对象位移、旋转和缩放独立保留。")
      .arg(QFileInfo(reference.mRequestedScenePath).fileName(),
           sceneLengthUnitDescription(reference.mSceneCoordinates),
           sceneLengthUnitDescription(mScene->mSceneCoordinates),
           QString::number(sourceToSceneUnitScale(), 'g', 12));
  bool unknown = !reference.mSceneCoordinates.unitDeclared ||
      reference.mSceneCoordinates.coordinateReferenceSystem.isEmpty();
  bool conflict = false;
  bool verified = true;
  bool unitConflict = reference.mSceneCoordinates.hasUnitConflict() || mScene->mSceneCoordinates.hasUnitConflict();
  for (const auto &state : displayedSceneStates()) {
    const auto &source = state->mSceneCoordinates;
    if (source.hasUnitConflict()) {
      // The active and reference layers already appear above. Identify one
      // affected background layer without growing the tooltip with the scene.
      if (!unitConflict)
        result += QLatin1Char('\n') + QFileInfo(state->mRequestedScenePath).fileName() +
            QStringLiteral(" · ") + sceneLengthUnitDescription(source);
      unitConflict = true;
    }
    verified &= sceneDisplayMapping(source, reference.mSceneCoordinates).verifiedAlignment;
    unknown |= !source.unitDeclared || source.coordinateReferenceSystem.isEmpty();
    conflict |= !source.coordinateReferenceSystem.isEmpty() &&
        !reference.mSceneCoordinates.coordinateReferenceSystem.isEmpty() &&
        source.coordinateReferenceSystem != reference.mSceneCoordinates.coordinateReferenceSystem;
  }
  if(!verified) result += QLatin1Char('\n') + QCoreApplication::translate("Workbench", "存在不同来源或未验证坐标链；仅换算长度单位，不自动配准原点或旋转。");
  if(!mScene->mSceneCoordinates.validationError.isEmpty())result += QLatin1Char('\n') + mScene->mSceneCoordinates.validationError;
  if (verified && !unitConflict) result += QLatin1Char('\n') + QCoreApplication::translate("Workbench", "同源坐标链已验证 · 框架与单位已统一（不代表精度验证）");
  result += QLatin1Char('\n') + QCoreApplication::translate("Workbench", "当前文件框架：%1；参考文件框架：%2。")
      .arg(mScene->mSceneCoordinates.provenance.value(QStringLiteral("coordinate_frame")).toString(QStringLiteral("-")),
          reference.mSceneCoordinates.provenance.value(QStringLiteral("coordinate_frame")).toString(QStringLiteral("-")));
  if (unknown && !verified) result += QLatin1Char('\n') + QCoreApplication::translate("Workbench",
      "未声明单位或 CRS，不能确认模型已配准；保留未知单位的原始数值，不猜测比例或自动对齐。");
  if (conflict && !verified) result += QLatin1Char('\n') + QCoreApplication::translate("Workbench",
      "CRS 不一致；这里只统一可识别的长度单位，不执行坐标投影转换。请先在配准或测绘工具中建立明确变换。");
  return result;
}

bool NativeViewport::collectionReferenceBounds(QVector3D &minimum,
                                               QVector3D &maximum) const {
  bool found = false;
  const auto &reference = coordinateReferenceScene();
  // The grid is a retained project reference, not a bound of the currently
  // drawable subset. Match referencePlaneElevation(): an eye toggle must not
  // change the base plane, including when the last visible object is hidden.
  auto states = mScene == mProcessingScene
      ? QList<std::shared_ptr<SceneState>>{mScene} : mSceneStates;
  if (states.isEmpty()) states.append(mScene);
  for (const auto &state : states) {
    const auto &coordinates = state->mSceneCoordinates;
    if (!coordinates.valid) continue;
    const auto low = coordinates.localMinimum();
    const auto high = coordinates.localMaximum();
    // Grid position and reference-axis length use source coordinates. An
    // editable TRS must never move the coordinate reference with the model.
    const auto matrix = sceneDisplayTransform(*state, reference);
    for (int corner = 0; corner < 8; ++corner) {
      const auto point = matrix.map(QVector3D(corner & 1 ? high.x() : low.x(),
          corner & 2 ? high.y() : low.y(), corner & 4 ? high.z() : low.z()));
      if (!found) { minimum = maximum = point; found = true; }
      else for (int axis = 0; axis < 3; ++axis) {
        minimum[axis] = std::min(minimum[axis], point[axis]);
        maximum[axis] = std::max(maximum[axis], point[axis]);
      }
    }
  }
  return found;
}

QMatrix4x4 NativeViewport::sceneDisplayTransform(const SceneState &from,
                                                const SceneState &to) const {
  return sceneDisplayMapping(from.mSceneCoordinates,to.mSceneCoordinates).localToReference;
}

void NativeViewport::mapViewToScene(const QMatrix4x4 &mapping) {
  const float lengthScale=mapping.mapVector(QVector3D(1,0,0)).length();
  const auto mappedAngles=[&](const OrbitAngles &angles) {
    const OrbitFrame frame=orbitFrame(angles);
    const auto offset=mapping.mapVector(frame.cameraOffsetDirection).normalized();
    const auto up=mapping.mapVector(frame.upDirection).normalized();
    if((offset-frame.cameraOffsetDirection).lengthSquared()<1e-12F &&
        (up-frame.upDirection).lengthSquared()<1e-12F)return angles;
    OrbitAngles result;
    result.pitchDegrees=std::asin(std::clamp(offset.z(),-1.F,1.F))*180.F/kPi;
    result.yawDegrees=std::atan2(offset.x(),offset.y())*180.F/kPi;
    const auto baseUp=orbitFrame({result.yawDegrees,result.pitchDegrees,0.F}).upDirection;
    result.rollDegrees=std::atan2(QVector3D::dotProduct(offset,QVector3D::crossProduct(baseUp,up)),
        QVector3D::dotProduct(baseUp,up))*180.F/kPi;
    return result;
  };
  const auto beforeAngles=viewOrbitAngles();
  const auto angles=mappedAngles(beforeAngles);
  if (angles != beforeAngles) mAxisView = NavigationAxis::None;
  mTarget=mapping.map(mTarget);
  mDistance*=lengthScale;mYawDegrees=angles.yawDegrees;mPitchDegrees=angles.pitchDegrees;mRollDegrees=angles.rollDegrees;
  if(mCameraViewActive&&mSourceCameraClipping)for(auto &length:*mSourceCameraClipping)length*=lengthScale;
  const auto mapStored=[&](StoredCameraView &stored) {
    const auto savedAngles=mappedAngles({stored.yawDegrees,stored.pitchDegrees,stored.rollDegrees});
    if (savedAngles != OrbitAngles{stored.yawDegrees,stored.pitchDegrees,stored.rollDegrees})
      stored.axisView = NavigationAxis::None;
    stored.target=mapping.map(stored.target);stored.distance*=lengthScale;
    stored.yawDegrees=savedAngles.yawDegrees;stored.pitchDegrees=savedAngles.pitchDegrees;stored.rollDegrees=savedAngles.rollDegrees;
  };
  if(mStoredCameraView) mapStored(*mStoredCameraView);
}

void NativeViewport::publishActiveSceneState() {
  emit selectionBusyChanged(mScene->mSelectionBusy);
  emit sceneCoordinatesChanged();
  emit renderModeChanged(mScene->mRenderMode);
  emit meshRenderingAvailabilityChanged(meshRenderingAvailable());
  emit gaussianRenderingAvailabilityChanged(gaussianRenderingAvailable());
  emit cameraTrajectoryChanged(cameraCount(), mScene->mCameraTrajectory.invalidCameraCount(),
      mScene->mCameraGeometry.decimated, mScene->mCameraTrajectory.sourcePath(),
      mScene->mCameraTrajectory.error());
  notifyEditState();
  notifyModelInteractionState();
  updateFrameRefreshPolicy();
  update();
}

void NativeViewport::setSceneObjects(const QList<SceneObject> &objects,
                                    const QString &activeId) {
  bool qaRemovingObjects = false;
  if (meshPagingQaEnabled()) {
    qaRemovingObjects = std::any_of(mSceneStates.cbegin(), mSceneStates.cend(), [&](const auto &state) {
      return std::none_of(objects.cbegin(), objects.cend(), [&](const auto &object) { return object.id == state->id; });
    });
    if (qaRemovingObjects) {
      qInfo() << "MESH_COLLECTION_REMOVE_QA:" << "begin elapsed ms" << mResourceClock.elapsed()
              << "old/new objects" << mSceneStates.size() << objects.size()
              << "active/new active" << mScene->id << activeId
              << "timer active/rebalancing/processing" << (mResourceBudgetTimer && mResourceBudgetTimer->isActive())
              << mResourceRebalancing << mProcessingActive
              << "context valid/current" << (context() && context()->isValid())
              << (context() && QOpenGLContext::currentContext() == context());
    }
  }
  if (mProcessingActive) return;
  const bool visibilityChanged = std::any_of(objects.cbegin(), objects.cend(), [&](const auto &object) {
    const auto found = std::find_if(mSceneStates.cbegin(), mSceneStates.cend(),
        [&](const auto &state) { return state->id == object.id; });
    return found != mSceneStates.cend() && (*found)->visible != object.visible;
  });
  if (visibilityChanged) {
    if (mModelDragActive) finishModelTransform(false);
    ++mSelectionRequestEpoch;
    mSelectionGestureActive = false;
    mSelectionPath.clear();
    mTransformGizmoHover = {};
    mObservationDragActive = false;
  }
  const bool collectionChanged = objects.size() != mSceneStates.size() ||
      std::any_of(objects.cbegin(), objects.cend(), [&](const auto &object) {
        return std::none_of(mSceneStates.cbegin(), mSceneStates.cend(), [&](const auto &state) {
          return state->id == object.id && state->mRequestedScenePath == object.path;
        });
      });
  if (!objects.isEmpty() && !collectionChanged && mScene == mProcessingScene && mProcessingReferenceScene &&
      activeId == mProcessingReferenceScene->id) {
    // Synchronizing an unchanged project must not choose the reference view.
    // Apply reference TRS updates without touching the independent task view.
    QSignalBlocker signalBlocker(this);
    for (const auto &object : objects) {
      const auto found = std::find_if(mSceneStates.cbegin(), mSceneStates.cend(),
          [&](const auto &state) { return state->id == object.id; });
      if (found == mSceneStates.cend()) continue;
      const auto &state = *found;
      state->visible = object.visible;
      state->e57IntensityView = object.intensityView && object.hasPointIntensity();
      if (!state->visible) {
        state->mPendingPointCachePages.clear();
        state->mPendingMeshCachePages.clear();
        state->resourcePointPageReservations.clear();
        state->resourceMeshPageReservations.clear();
        QScopedValueRollback<std::shared_ptr<SceneState>> scope(mScene, state);
        deferHiddenResourceUpload();
      }
      QScopedValueRollback<std::shared_ptr<SceneState>> scope(mScene, state);
      QScopedValueRollback<bool> background(mRenderingInactiveScene, true);
      state->sourceTranslation = object.translation;
      setModelTransform(object.translation * static_cast<float>(state->mSceneCoordinates.displayScale),
                        object.rotation, object.scale);
    }
    update();
    return;
  }
  if ((mScene->id != activeId || collectionChanged) && mModelDragActive) finishModelTransform(false);
  if (collectionChanged) resetModelTransformHistory();
  const auto oldActive = mScene;
  const auto previewToAdopt = hasProcessingPreview() ? mProcessingScene : nullptr;
  const bool wasProcessingPreview = mProcessingPreviewPresent;
  const QVector3D oldTarget = mTarget;
  const float oldDistance = mDistance;
  QList<std::shared_ptr<SceneState>> retained;
  std::shared_ptr<SceneState> active;
  bool changedSource = false;
  {
    QSignalBlocker signalBlocker(this);
    for (const auto &object : objects) {
      auto found = std::find_if(mSceneStates.cbegin(), mSceneStates.cend(),
          [&](const auto &state) { return state->id == object.id; });
      // A staged result is a new object. Never share its SceneState with an
      // original object that remains in the collection (including GPU buffers).
      const bool adoptPreview = previewToAdopt && object.id == activeId &&
          (found == mSceneStates.cend() || (*found)->mRequestedScenePath != object.path);
      auto state = adoptPreview ? previewToAdopt : found == mSceneStates.cend() ? std::make_shared<SceneState>() : *found;
      state->id = object.id;
      state->visible = object.visible;
      state->e57IntensityView = object.intensityView && object.hasPointIntensity();
      if (!state->visible) {
        state->mPendingPointCachePages.clear();
        state->mPendingMeshCachePages.clear();
        state->resourcePointPageReservations.clear();
        state->resourceMeshPageReservations.clear();
        QScopedValueRollback<std::shared_ptr<SceneState>> scope(mScene, state);
        deferHiddenResourceUpload();
      }
      retained.append(state);
      const bool isActive = object.id == activeId;
      if (isActive) active = state;
      QScopedValueRollback<std::shared_ptr<SceneState>> scope(mScene, state);
      QScopedValueRollback<bool> background(mRenderingInactiveScene, !isActive);
      const bool savedCropChanged = state->projectDeletionSource != object.path ||
          state->savedProjectDeletion != object.savedDeletion;
      state->projectDeletionSource = object.path;
      state->savedProjectDeletion = object.savedDeletion;
      if (adoptPreview) {
        // A validated final source supersedes observations already being read
        // or queued. Keep the last valid geometry/camera until it is ready.
        state->queuedPreviewPath.clear();
        state->queuedPreviewCount = 0;
        if (state->mRequestedScenePath != object.path) state->previewLoadBusy = false;
      }
      if (state->mRequestedScenePath != object.path) {
        changedSource |= isActive;
        if (adoptPreview || (isActive && !state->mScenePath.isEmpty() &&
            (state->mPreviewPointCount > 0 || state->mPreviewTriangleCount > 0))) {
          // Publishing a validated result is not an observation request. Its
          // now-persistent object must load even if observation was paused.
          QScopedValueRollback<bool> finalPublication(mProcessingPreviewPaused,
              adoptPreview ? false : mProcessingPreviewPaused);
          loadContinuousScene(object.path, object.vertexCount);
        } else setScene(object.path, object.vertexCount);
      } else if (savedCropChanged && collectionSourceReady(*state) &&
                 state->mEditModel.pointCount() > 0) {
        SceneEditModel::Deletion saved;
        const bool same = object.savedDeletion.isEmpty() ? state->mEditModel.deletedCount() == 0 :
            object.savedDeletion == state->mEditModel.deletedBits();
        if (state->mEditModel.restoreProjectDeletion(object.savedDeletion, &saved)) {
          if (!same) forgetPointEdits(state.get());
          recordDeletion(std::move(saved));
          state->refreshRetainedBounds();
          rebuildRenderedVertices();
        }
      } else if(savedCropChanged && !state->mHasMesh && !state->mHasGaussianAttributes && !state->mHasSurfelAttributes &&
                (state->resourceLoading||state->mPointCache.isValid()||state->pointEditPreviewUnavailable)) {
        // Never retain pages from the previous edit mask for this source.
        state->mRequestedScenePath.clear();setScene(object.path,object.vertexCount);
      }
      state->sourceTranslation = object.translation;
      setModelTransform(object.translation * static_cast<float>(state->mSceneCoordinates.displayScale),
                        object.rotation, object.scale);
      if (adoptPreview) mProcessingPreviewPresent = false;
    }
    const bool hasRemovedScene = std::any_of(mSceneStates.cbegin(), mSceneStates.cend(),
        [&](const auto &state) { return !retained.contains(state); });
    if (hasRemovedScene && context() != nullptr && context()->isValid()) {
      auto *previousContext = QOpenGLContext::currentContext();
      auto *previousSurface = previousContext ? previousContext->surface() : nullptr;
      auto *viewportContext = context();
      const bool canRestoreContext = !previousContext || previousContext == viewportContext || previousSurface;
      const auto restoreContext = qScopeGuard([&] {
        if (previousContext && previousSurface) {
          if (QOpenGLContext::currentContext() != previousContext ||
              previousContext->surface() != previousSurface)
            previousContext->makeCurrent(previousSurface);
        } else if (!previousContext && QOpenGLContext::currentContext() == viewportContext) {
          viewportContext->doneCurrent();
        }
      });
      if (canRestoreContext && QOpenGLContext::currentContext() != viewportContext) makeCurrent();
      for (const auto &removed : mSceneStates) {
        if (retained.contains(removed)) continue;
        if (!canRestoreContext || QOpenGLContext::currentContext() != viewportContext) break;
        QScopedValueRollback<std::shared_ptr<SceneState>> scope(mScene, removed);
        releaseSceneBuffers();
      }
    }
    for (const auto &previous : mSceneStates) {
      if (!retained.contains(previous)) forgetPointEdits(previous.get());
    }
    mSceneStates = retained;
    mScene = active ? active : !retained.isEmpty() ? retained.first() : std::make_shared<SceneState>();
    if (retained.contains(mProcessingScene)) {
      mProcessingScene.reset();
      mProcessingHasFrame = false;
      mProcessingPreviewVisible = false;
    } else if (retained.isEmpty() || changedSource) {
      discardProcessingScene();
      if (retained.isEmpty()) mProcessingStage.clear();
    }
    mProcessingReferenceScene = mScene;
    // Association can activate an already loaded object without adopting the
    // observation state (for example, when other original objects coexist).
    if (!retained.isEmpty()) mProcessingPreviewPresent = false;
    if (oldActive != mScene && !changedSource && !retained.isEmpty()) {
      const QMatrix4x4 mapping = sceneDisplayTransform(*oldActive, *mScene);
      const bool sameCanonical=sceneDisplayMapping(oldActive->mSceneCoordinates,mScene->mSceneCoordinates).verifiedAlignment;
      if(mCameraViewActive&&!sameCanonical) {
        // Explicitly restore the ordinary view, rather than retaining only
        // camera FOV while silently dropping its principal point and skew.
        toggleCameraView();mSourceCameraIntrinsics.reset();mSourceCameraClipping.reset();
      } else { mTarget=oldTarget;mDistance=oldDistance; }
      mapViewToScene(mapping);
    }
  }
  if (oldActive != mScene || changedSource || wasProcessingPreview != mProcessingPreviewPresent) {
    mSelectionGestureActive = false;
    mSelectionPath.clear();
    mPressedButtons = Qt::NoButton;
    const bool keepCalibration=mCameraViewActive&&!changedSource&&oldActive&&
        (oldActive==mScene||sceneDisplayMapping(oldActive->mSceneCoordinates,mScene->mSceneCoordinates).verifiedAlignment);
    if(!keepCalibration){
      if(mCameraViewActive&&mStoredCameraView)toggleCameraView();
      mCameraViewActive=false;mStoredCameraView.reset();mSourceCameraIntrinsics.reset();mSourceCameraClipping.reset();
    }
    mModelSelected = !objects.isEmpty() && mScene->visible;
    mSelectedSceneIds.clear();
    if (mModelSelected) mSelectedSceneIds.insert(mScene->id);
    mTransformGizmoHover = {};
    publishActiveSceneState();
    notifySceneSelection();
  }
  QSet<QString> existing;
  for (const auto &state : mSceneStates) {
    if (state->visible) existing.insert(state->id);
  }
  mSelectedSceneIds.intersect(existing);
  mModelSelected = !mSelectedSceneIds.isEmpty();
  if (visibilityChanged) {
    notifySceneSelection();
    notifyEditState();
    notifyModelInteractionState();
    updateFrameRefreshPolicy();
  } else {
    // The collection transaction blocks the notifications sent by its layers.
    notifyEditState();
  }
  if (!mProcessingScene && mProcessingPreviewPaused) {
    mProcessingPreviewPaused = false;
    mProcessingPausedImage = {};
    mProcessingPreviewResumePending = false;
    mPausedPreviewCandidatePath.clear();
    mPausedPreviewCandidateCount = 0;
    emit processingPreviewPausedChanged(false);
  }
  if (oldActive != mScene || collectionChanged || visibilityChanged || changedSource ||
      wasProcessingPreview != mProcessingPreviewPresent)
    resetPresentationMetrics();
  emit processingPreviewChanged();
  // Collection changes release or replace shared storage immediately. Do not
  // leave residency admission to a periodic timer that can be delayed while
  // the viewport is continuously composing. The collection/selection transaction
  // and its signal blocker have ended before rebalancing the surviving models.
  if (collectionChanged) refreshResourceBudgets();
  update();
  if (qaRemovingObjects) {
    qInfo() << "MESH_COLLECTION_REMOVE_QA:" << "end elapsed ms" << mResourceClock.elapsed()
            << "objects/active" << mSceneStates.size() << mScene->id
            << "timer active/rebalancing/processing" << (mResourceBudgetTimer && mResourceBudgetTimer->isActive())
            << mResourceRebalancing << mProcessingActive
            << "context valid/current" << (context() && context()->isValid())
            << (context() && QOpenGLContext::currentContext() == context());
  }
}

bool NativeViewport::activateSceneObject(const QString &id) {
  return setSceneSelection({id}, id);
}

bool NativeViewport::sceneObjectVisible(const QString &id) const {
  const auto found = std::find_if(mSceneStates.cbegin(), mSceneStates.cend(),
      [&](const auto &state) { return state->id == id; });
  return found != mSceneStates.cend() && (*found)->visible;
}

qsizetype NativeViewport::visibleSceneObjectCount() const {
  return std::count_if(mSceneStates.cbegin(), mSceneStates.cend(),
      [](const auto &state) { return state->visible; });
}

QStringList NativeViewport::selectedSceneIds() const {
  QStringList result;
  for (const auto &state : mSceneStates) {
    if (mSelectedSceneIds.contains(state->id)) result.append(state->id);
  }
  return result;
}

void NativeViewport::notifySceneSelection() {
  mBlankClickPending = false;
  emit sceneSelectionChanged(selectedSceneIds(), mScene->id);
}

void NativeViewport::selectAllModels() {
  QStringList ids;
  for (const auto &state : mSceneStates) {
    if (state->visible && state->mSceneLoadMessage.isEmpty() &&
        (state->mPreviewPointCount > 0 || state->mPreviewTriangleCount > 0)) ids.append(state->id);
  }
  setSceneSelection(ids, mScene->id);
}

bool NativeViewport::setSceneSelection(const QStringList &ids, const QString &activeId) {
  if (mScene == mProcessingScene) return false;
  QSet<QString> selected;
  for (const auto &state : mSceneStates) {
    if (state->visible && ids.contains(state->id)) selected.insert(state->id);
  }
  const bool requestedActiveExists = std::any_of(mSceneStates.cbegin(), mSceneStates.cend(),
      [&](const auto &state) { return state->id == activeId && ids.contains(activeId); });
  QString id = requestedActiveExists ? activeId :
      selected.contains(mScene->id) ? mScene->id : selected.isEmpty() ? mScene->id : *selected.cbegin();
  const auto found = std::find_if(mSceneStates.cbegin(), mSceneStates.cend(),
      [&](const auto &state) { return state->id == id; });
  if (found == mSceneStates.cend() || mScene->mSelectionBusy ||
      (id != mScene->id && hasUnsavedSceneEdits())) return false;
  if (mModelDragActive) finishModelTransform(false);
  const auto next = *found;
  const bool activeChanged = next != mScene;
  const QMatrix4x4 mapping = sceneDisplayTransform(*mScene, *next);
  const bool keepCalibration=mCameraViewActive&&(next==mScene||
      sceneDisplayMapping(mScene->mSceneCoordinates,next->mSceneCoordinates).verifiedAlignment);
  if(mCameraViewActive&&!keepCalibration) {
    toggleCameraView();mSourceCameraIntrinsics.reset();mSourceCameraClipping.reset();
  }
  mapViewToScene(mapping);
  mScene = next;
  if (mProcessingScene) mProcessingReferenceScene = next;
  if(!keepCalibration){mCameraViewActive=false;mStoredCameraView.reset();}
  mTransformGizmoHover = {};
  mSelectedSceneIds = selected;
  mModelSelected = !selected.isEmpty();
  if (mModelSelected) selectModel();
  if (activeChanged) {
    resetPresentationMetrics();
    emit activeSceneObjectChanged(id);
  }
  publishActiveSceneState();
  notifySceneSelection();
  return true;
}

void NativeViewport::setTrainingGpuPreviewDescriptor(
    const TrainingGpuPreviewDescriptor &descriptor) {
  if (descriptor.state == TrainingGpuPreviewState::Ready &&
      (!mProcessingActive || !mProcessingScene)) return;
  if (descriptor.state == TrainingGpuPreviewState::Ready)
    mLatestTrainingGpuPreviewDescriptor = descriptor;
  else
    mLatestTrainingGpuPreviewDescriptor.reset();
  mPendingTrainingGpuPreviewDescriptor = descriptor;
  mTrainingGpuPreviewStopPending = false;
  if (descriptor.state == TrainingGpuPreviewState::Ready && !mProcessingPreviewPaused) {
    mTrainingGpuPreviewCameraFramed = false;
  }
  updateFrameRefreshPolicy();
  update();
}

void NativeViewport::stopTrainingGpuPreview() {
  mPendingTrainingGpuPreviewDescriptor.reset();
  mLatestTrainingGpuPreviewDescriptor.reset();
  mTrainingGpuPreviewStopPending = true;
  mTrainingGpuPreviewCameraFramed = false;
  update();
}

void NativeViewport::setProjectLabel(const QString &label) {
  mProjectLabel = label;
  update();
}

void NativeViewport::beginProcessingPreview(const TrainingPreviewPhotoScope &photoScope) {
  if (mModelDragActive) finishModelTransform(false);
  if (mScene == mProcessingScene) setProcessingPreviewVisible(false);
  discardProcessingScene();
  stopTrainingGpuPreview();
  mProcessingReferenceScene = mScene;
  mProcessingReferenceView = currentProcessingView();
  mProcessingPreviewView.reset();
  const bool wasPreviewPaused = mProcessingPreviewPaused;
  mProcessingPreviewPaused = false;
  mProcessingPausedImage = {};
  mProcessingPreviewResumePending = false;
  mPausedPreviewCandidatePath.clear();
  mPausedPreviewCandidateCount = 0;
  mProcessingReferenceSelection = mSelectedSceneIds;
  mProcessingReferenceSelected = mModelSelected;
  mProcessingScene = std::make_shared<SceneState>();
  mProcessingScene->trainingPreviewPhotoScope = photoScope;
  mProcessingPreviewVisible = true;
  ++mSelectionRequestEpoch;
  mSelectionGestureActive = false;
  mSelectionPath.clear();
  mProcessingActive = true;
  mProcessingPreviewPresent = false;
  mProcessingHasFrame = false;
  mProcessingStage = QStringLiteral("prepare");
  mProcessingIteration = mProcessingTotal = mProcessingProgress = -1;
  mModelSelected = false;
  setInteractionMode(InteractionMode::Inspect);
  updateFrameRefreshPolicy();
  if (wasPreviewPaused) emit processingPreviewPausedChanged(false);
  emit processingPreviewChanged();
  update();
}

void NativeViewport::setProcessingStage(const QString &stage, int iteration, int total, int progress) {
  mProcessingStage = stage;
  mProcessingIteration = iteration;
  mProcessingTotal = total;
  mProcessingProgress = progress;
  prepareProcessingReferenceImage();
  update();
}

void NativeViewport::finishProcessingPreview(bool succeeded, bool cancelled, bool paused) {
  mProcessingActive = false;
  mProcessingStage = succeeded ? QStringLiteral("done") :
      paused ? QStringLiteral("paused") :
      cancelled ? QStringLiteral("cancelled") : QStringLiteral("failed");
  const bool referenceAvailable = mProcessingReferenceScene &&
      !mProcessingReferenceScene->mScenePath.isEmpty() &&
      (mProcessingReferenceScene->mPreviewPointCount > 0 ||
       mProcessingReferenceScene->mPreviewTriangleCount > 0);
  const bool keepTaskVisible = succeeded ? mProcessingPreviewVisible : !referenceAvailable;
  setProcessingPreviewVisible(keepTaskVisible);
  restoreProcessingReferenceGpu();
  mProcessingReferenceImage = {};
  mSelectedSceneIds = mProcessingReferenceSelection;
  mModelSelected = !keepTaskVisible && mProcessingReferenceSelected;
  notifyEditState();
  notifyModelInteractionState();
  notifySceneSelection();
  emit processingPreviewChanged();
  update();
}

void NativeViewport::resetProjectSession() {
  if (mProcessingActive) return;
  clearProcessingPreview();
  // Two projects can refer to the same files with the same object IDs.
  // Keep their resident geometry, but only restore the new document's masks.
  ++mSelectionRequestEpoch;
  setInteractionMode(InteractionMode::Inspect);
  mEditHistory.clear();
  mEditCursor = 0;
  mSelectedSceneIds.clear();
  mModelSelected = mSceneStates.contains(mScene) && mScene->visible;
  if (mModelSelected) mSelectedSceneIds.insert(mScene->id);
  for (const auto &state : mSceneStates) {
    auto &edits = state->mEditModel;
    if (!edits.pointCount() || state->mScenePath != state->mRequestedScenePath ||
        (!edits.selectedCount() && !edits.deletedCount() && state->savedProjectDeletion.isEmpty()))
      continue;
    QScopedValueRollback<std::shared_ptr<SceneState>> scene(mScene, state);
    SceneEditModel::Deletion saved;
    edits.discardProjectChanges(&saved);
    recordDeletion(std::move(saved));
    state->refreshRetainedBounds();
    rebuildRenderedVertices();
  }
  notifyEditState();
  notifyModelInteractionState();
  notifySceneSelection();
  update();
}

void NativeViewport::clearProcessingPreview() {
  // A project-context reset cannot stop an active worker. The caller performs
  // this only after a successful new/open/recovery transition.
  if (mProcessingActive) return;
  if (mScene == mProcessingScene) {
    if (!mSceneStates.isEmpty() && !mSceneStates.contains(mProcessingReferenceScene))
      mProcessingReferenceScene = mSceneStates.first();
    else if (!mProcessingReferenceScene || mProcessingReferenceScene == mProcessingScene)
      mProcessingReferenceScene = std::make_shared<SceneState>();
    setProcessingPreviewVisible(false);
  }
  restoreProcessingReferenceGpu();
  discardProcessingScene();
  stopTrainingGpuPreview();
  if (context() && context()->isValid()) {
    const bool alreadyCurrent = QOpenGLContext::currentContext() == context();
    if (!alreadyCurrent) makeCurrent();
    applyPendingTrainingGpuPreview();
    if (!alreadyCurrent) doneCurrent();
  }
  mTrainingGpuPreviewTimer->stop();
  mTrainingGpuPreviewError.clear();
  mProcessingReferenceScene.reset();
  mProcessingReferenceView.reset();
  mProcessingPreviewView.reset();
  const bool wasPreviewPaused = mProcessingPreviewPaused;
  mProcessingPreviewPaused = false;
  mProcessingPausedImage = {};
  mProcessingPreviewResumePending = false;
  mPausedPreviewCandidatePath.clear();
  mPausedPreviewCandidateCount = 0;
  mProcessingReferenceSelection.clear();
  mProcessingReferenceSelected = false;
  mProcessingStage.clear();
  mProcessingIteration = mProcessingTotal = mProcessingProgress = -1;
  resetPresentationMetrics();
  mPresentedFrameSerial = mRenderedFrameSerial;
  updateManagedResourceUsage();
  updateFrameRefreshPolicy();
  publishActiveSceneState();
  notifySceneSelection();
  emit resourceBudgetStatusChanged();
  if (wasPreviewPaused) emit processingPreviewPausedChanged(false);
  emit processingPreviewChanged();
  update();
}

QList<std::shared_ptr<NativeViewport::SceneState>> NativeViewport::displayedSceneStates() const {
  if (mScene == mProcessingScene) return {mProcessingScene};
  auto states = mSceneStates;
  if (states.isEmpty()) states.append(mScene);
  states.removeIf([](const auto &state) { return !state->visible; });
  return states;
}

bool NativeViewport::trainingGpuPreviewForScene() const {
  return mScene == mProcessingScene && mProcessingPreviewVisible && !mRenderingInactiveScene &&
      isVisible() && !window()->isMinimized();
}

NativeViewport::StoredCameraView NativeViewport::currentProcessingView() const {
  return {mTarget, mYawDegrees, mPitchDegrees, mDistance, mOrthographic,
          mRollDegrees, mPerspectiveFovDegrees, mFocalAspectCorrection, mAxisView, mOrbitLens};
}

void NativeViewport::restoreProcessingView(const StoredCameraView &view) {
  mTarget = view.target;
  mYawDegrees = view.yawDegrees;
  mPitchDegrees = view.pitchDegrees;
  mDistance = view.distance;
  mOrthographic = view.orthographic;
  mRollDegrees = view.rollDegrees;
  mPerspectiveFovDegrees = view.fovDegrees;
  mFocalAspectCorrection = view.focalAspectCorrection;
  mAxisView = view.axisView;
  mOrbitLens = view.orbitLens;
}

void NativeViewport::discardProcessingScene() {
  if (mProcessingScene && !mSceneStates.contains(mProcessingScene)) {
    ++mProcessingScene->mSceneGeneration;
    ++mProcessingScene->mCameraTrajectoryGeneration;
    mProcessingScene->queuedPreviewPath.clear();
    mProcessingScene->queuedPreviewCount = 0;
    if (context() && context()->isValid()) {
      const bool alreadyCurrent = QOpenGLContext::currentContext() == context();
      if (!alreadyCurrent) makeCurrent();
      {
        QScopedValueRollback<std::shared_ptr<SceneState>> scope(mScene, mProcessingScene);
        releaseSceneBuffers();
      }
      if (!alreadyCurrent) doneCurrent();
    }
  }
  mProcessingScene.reset();
  mProcessingHasFrame = false;
  mProcessingPreviewPresent = false;
  mProcessingPreviewVisible = false;
  mProcessingReferenceImage = {};
  mProcessingReferenceCaptureQueued = false;
}

void NativeViewport::prepareProcessingReferenceImage() {
  const bool intensiveStage = mProcessingStage == QStringLiteral("train") ||
      mProcessingStage == QStringLiteral("mesh") || mProcessingStage == QStringLiteral("texture");
  if (!mProcessingActive || !mProcessingPreviewVisible || hasProcessingPreview() ||
      !intensiveStage || mScene == mProcessingScene || !context() || !context()->isValid() ||
      mCapturingProcessingReferenceImage || mScene->processingGpuSuspended ||
      !isVisible() || window()->isMinimized()) return;
  // Keep only the reference geometry in a CPU image. The HUD is painted live,
  // so progress and language changes never reuse text captured before training.
  QScopedValueRollback<bool> capturing(mCapturingProcessingReferenceImage, true);
  mProcessingReferenceImage = grabFramebuffer();
  if (mProcessingReferenceImage.isNull()) return;
  suspendProcessingReferenceGpu();
}

void NativeViewport::suspendProcessingReferenceGpu() {
  if (!context() || !context()->isValid()) return;
  const bool alreadyCurrent = QOpenGLContext::currentContext() == context();
  if (!alreadyCurrent) makeCurrent();
  auto states = mSceneStates;
  if (mProcessingReferenceScene && !states.contains(mProcessingReferenceScene))
    states.append(mProcessingReferenceScene);
  for (const auto &state : states) {
    if (state == mProcessingScene || state->processingGpuSuspended) continue;
    QScopedValueRollback<std::shared_ptr<SceneState>> scope(mScene, state);
    state->processingMeshNeedsReload = state->mHasMesh && !state->mMeshCache.isValid() &&
        state->mPendingMeshVertices.isEmpty() && state->resourceMeshGpuBytes > 0;
    releaseSceneBuffers();
    state->processingGpuSuspended = true;
  }
  if (!alreadyCurrent) doneCurrent();
  updateManagedResourceUsage();
  emit resourceBudgetStatusChanged();
}

void NativeViewport::restoreProcessingReferenceGpu() {
  const bool canUseGl = context() && context()->isValid();
  const bool alreadyCurrent = canUseGl && QOpenGLContext::currentContext() == context();
  if (canUseGl && !alreadyCurrent) makeCurrent();
  auto states = mSceneStates;
  if (mProcessingReferenceScene && !states.contains(mProcessingReferenceScene))
    states.append(mProcessingReferenceScene);
  const auto active = mScene;
  for (const auto &state : states) {
    if (!state->processingGpuSuspended) continue;
    state->processingGpuSuspended = false;
    QScopedValueRollback<std::shared_ptr<SceneState>> scope(mScene, state);
    QScopedValueRollback<bool> background(mRenderingInactiveScene, state != active);
    if (state->processingMeshNeedsReload) {
      state->processingMeshNeedsReload = false;
      state->mRenderedMeshIndexCount = 0;
      ++state->mSceneGeneration;
      startSceneLoad(state->mRequestedScenePath, false, true);
    } else {
      // CPU attributes and edits remain owned by the original object. Only
      // rebuild disposable display buffers; never reinitialize the edit model.
      if (canUseGl) initializeSceneBuffers();
      rebuildRenderedVertices();
      state->mMeshUploadPending = !state->mPendingMeshVertices.isEmpty();
      if (!state->mMeshTexturePath.isEmpty() && state->mPendingMeshTexture.isNull()) {
        state->mPendingMeshTexture = QImage(state->mMeshTexturePath);
        state->mMeshTextureUploadPending = !state->mPendingMeshTexture.isNull();
      }
    }
  }
  if (canUseGl && !alreadyCurrent) doneCurrent();
  updateManagedResourceUsage();
  emit resourceBudgetStatusChanged();
}

void NativeViewport::setProcessingPreviewVisible(const bool visible) {
  const bool visibilityChanged = mProcessingPreviewVisible != visible;
  mProcessingPreviewVisible = visible;
  const auto next = visible && hasProcessingPreview() ? mProcessingScene : mProcessingReferenceScene;
  if (!next || next == mScene) {
    if (!visible) {
      restoreProcessingReferenceGpu();
      mProcessingReferenceImage = {};
    } else prepareProcessingReferenceImage();
    if (visibilityChanged) resetPresentationMetrics();
    updateFrameRefreshPolicy();
    emit processingPreviewChanged();
    update();
    return;
  }
  if (mScene == mProcessingScene) mProcessingPreviewView = currentProcessingView();
  else {
    mProcessingReferenceScene = mScene;
    mProcessingReferenceView = currentProcessingView();
  }
  mViewSnapTimer->stop();
  mScene = next;
  mLayerDisplayTransform.setToIdentity();
  mProcessingPreviewPresent = mScene == mProcessingScene;
  mCameraViewActive = false;
  mStoredCameraView.reset();
  mPressedButtons = Qt::NoButton;
  mObservationDragActive = false;
  resetPresentationMetrics();
  if (mProcessingPreviewPresent) {
    mProcessingReferenceImage = {};
    if (mProcessingPreviewView) restoreProcessingView(*mProcessingPreviewView);
    else resetCamera();
    mModelSelected = false;
    if (mProcessingActive) suspendProcessingReferenceGpu();
  } else {
    if (mProcessingReferenceView) restoreProcessingView(*mProcessingReferenceView);
    mModelSelected = mProcessingReferenceSelected;
    restoreProcessingReferenceGpu();
    mProcessingReferenceImage = {};
  }
  publishActiveSceneState();
  updateFrameRefreshPolicy();
  emit processingPreviewChanged();
  update();
}

void NativeViewport::setProcessingPreviewPaused(const bool paused) {
  if (!mProcessingScene || mProcessingPreviewPaused == paused) return;
  mProcessingPreviewPaused = paused;
  if (mProcessingPreviewVisible) pausePresentationMetrics();
  if (paused) {
    mTrainingGpuPreviewTimer->stop();
    // An already started read can finish off-thread, but its result must not
    // replace the frozen view or upload after the user has paused observation.
    const auto scene = mProcessingScene;
    if (scene->previewLoadBusy || scene->resourceLoading) {
      const QString candidate = scene->queuedPreviewPath.isEmpty()
          ? scene->mRequestedScenePath : scene->queuedPreviewPath;
      const qint64 candidateCount = scene->queuedPreviewPath.isEmpty()
          ? scene->requestedPreviewCount : scene->queuedPreviewCount;
      if (QFileInfo(candidate).isFile()) {
        mPausedPreviewCandidatePath = candidate;
        mPausedPreviewCandidateCount = candidateCount;
        mPausedPreviewCandidateIntegrity = scene->queuedPreviewPath.isEmpty()
            ? scene->requestedPreviewIntegrity : scene->queuedPreviewIntegrity;
      }
      ++scene->mSceneGeneration;
      scene->mRequestedScenePath = scene->mScenePath;
      scene->previewLoadBusy = false;
      scene->resourceLoading = false;
      scene->queuedPreviewPath.clear();
      scene->queuedPreviewCount = 0;
    }
    if (mProcessingHasFrame && context() && context()->isValid() &&
        isVisible() && !window()->isMinimized()) {
      const StoredCameraView originalView = currentProcessingView();
      const bool wasTaskVisible = mScene == mProcessingScene;
      {
        QScopedValueRollback<std::shared_ptr<SceneState>> sceneScope(mScene, mProcessingScene);
        QScopedValueRollback<bool> visibleScope(mProcessingPreviewVisible, true);
        QScopedValueRollback<bool> backgroundScope(mRenderingInactiveScene, false);
        QScopedValueRollback<bool> captureScope(mCapturingProcessingReferenceImage, true);
        if (!wasTaskVisible && mProcessingPreviewView)
          restoreProcessingView(*mProcessingPreviewView);
        mProcessingPausedImage = grabFramebuffer();
      }
      restoreProcessingView(originalView);
    }
    // Keeping a shared publisher slot indefinitely would make "pause preview"
    // consume the optimizer's observation resources. A viewport-sized CPU
    // image keeps the exact last picture while the consumer mapping is freed.
    if (!mProcessingPausedImage.isNull() && mTrainingGpuPreview.attached()) {
      const bool alreadyCurrent = QOpenGLContext::currentContext() == context();
      if (!alreadyCurrent) makeCurrent();
      {
        QScopedValueRollback<std::shared_ptr<SceneState>> sceneScope(mScene, mProcessingScene);
        const bool gaussianWasAvailable = gaussianRenderingAvailable();
        mTrainingGpuPreview.release();
        synchronizeGaussianRenderingAvailability(gaussianWasAvailable);
      }
      if (!alreadyCurrent) doneCurrent();
      mTrainingGpuPreviewCameraFramed = false;
      emit trainingGpuPreviewStateChanged(false,
          QCoreApplication::translate("Workbench", "GPU 共享显存"),
          QCoreApplication::translate("Workbench", "预览已暂停 · 后台处理继续运行；恢复后显示最新画面"));
    }
    mProcessingPreviewResumePending = false;
  } else {
    mProcessingPreviewResumePending = !mProcessingPausedImage.isNull();
    if (mLatestTrainingGpuPreviewDescriptor) {
      mPendingTrainingGpuPreviewDescriptor = mLatestTrainingGpuPreviewDescriptor;
      mTrainingGpuPreviewStopPending = false;
      updateFrameRefreshPolicy();
    }
    const QString candidate = mPausedPreviewCandidatePath;
    const qint64 candidateCount = mPausedPreviewCandidateCount;
    const auto integrity = mPausedPreviewCandidateIntegrity;
    mPausedPreviewCandidatePath.clear();
    mPausedPreviewCandidateCount = 0;
    if (QFileInfo(candidate).isFile()) setPreviewScene(candidate, candidateCount, integrity);
    else if (!mLatestTrainingGpuPreviewDescriptor && !mProcessingScene->mScenePath.isEmpty()) {
      mProcessingPreviewResumePending = false;
      mProcessingPausedImage = {};
    }
  }
  updateManagedResourceUsage();
  updateFrameRefreshPolicy();
  emit resourceBudgetStatusChanged();
  emit processingPreviewPausedChanged(paused);
  emit processingPreviewChanged();
  update();
}

QString NativeViewport::processingPreviewLabel() const {
  if (mProcessingStage.isEmpty()) return {};
  QString phase;
  if (mProcessingStage == QStringLiteral("done"))
    phase = QCoreApplication::translate("Workbench", mProcessingPreviewPresent
        ? AppLanguage::source("处理完成 · 显示只读预览")
        : AppLanguage::source("处理完成 · 显示最终结果"));
  else if (mProcessingStage == QStringLiteral("paused"))
    phase = QCoreApplication::translate("Workbench", "训练已暂停 · 检查点已保存，可继续训练");
  else if (mProcessingStage == QStringLiteral("cancelled") || mProcessingStage == QStringLiteral("failed"))
    phase = QCoreApplication::translate("Workbench", "处理已中断 · 保留最近可用画面");
  else if (mProcessingStage == QStringLiteral("colmap"))
    phase = QCoreApplication::translate("Workbench", "相机解算与稀疏点云");
  else if (mProcessingStage == QStringLiteral("environment"))
    phase = QCoreApplication::translate("Workbench", "检查环境");
  else if (mProcessingStage == QStringLiteral("mesh_inputs"))
    phase = QCoreApplication::translate("Workbench", "准备网格输入");
  else if (mProcessingStage == QStringLiteral("mesh"))
    phase = QCoreApplication::translate("Workbench", "生成网格");
  else if (mProcessingStage == QStringLiteral("mesh_validation"))
    phase = QCoreApplication::translate("Workbench", "校验网格");
  else if (mProcessingStage == QStringLiteral("mesh_ready"))
    phase = QCoreApplication::translate("Workbench", "网格已就绪");
  else if (mProcessingStage == QStringLiteral("texture"))
    phase = QCoreApplication::translate("Workbench", "烘焙照片纹理");
  else if (mProcessingStage == QStringLiteral("texture_preview"))
    phase = QCoreApplication::translate("Workbench", "准备材质预览");
  else if (mProcessingStage == QStringLiteral("texture_ready"))
    phase = QCoreApplication::translate("Workbench", "贴图网格已就绪");
  else if (mProcessingStage == QStringLiteral("train"))
    phase = mProcessingIteration > 0
        ? QCoreApplication::translate("Workbench", "高斯训练 · 优化与密度控制")
        : QCoreApplication::translate("Workbench", "初始化高斯");
  else
    phase = QCoreApplication::translate("Workbench", "准备影像与训练数据");
  if (mProcessingActive && mProcessingIteration >= 0 && mProcessingTotal > 0)
    phase += QCoreApplication::translate("Workbench", " · 迭代 %1 / %2").arg(mProcessingIteration).arg(mProcessingTotal);
  else if (mProcessingActive && mProcessingProgress >= 0)
    phase += QStringLiteral(" · %1%").arg(mProcessingProgress);
  return phase;
}

QString NativeViewport::processingPreviewDetail() const {
  if (mProcessingStage.isEmpty()) return {};
  if (mProcessingPreviewPaused)
    return QCoreApplication::translate("Workbench", mProcessingActive
        ? AppLanguage::source("预览已暂停 · 后台处理继续运行；恢复后显示最新画面")
        : AppLanguage::source("预览已暂停 · 恢复后显示最新可用画面"));
  if (const QString projection = trainingProjectionDetail(); !projection.isEmpty()) return projection;
  if (mProcessingActive)
    return QCoreApplication::translate("Workbench", !mProcessingHasFrame
        ? AppLanguage::source("等待首个三维结果 · 保留当前画面")
        : AppLanguage::source("点云 → 初始化高斯 → 训练优化 → 最终结果 · 可自由观察"));
  if (mScene->previewLoadBusy && !mProcessingPreviewPresent)
    return QCoreApplication::translate("Workbench", "正在载入最终模型 · 可继续观察");
  if (mScene->previewLoadFailed && !mProcessingPreviewPresent)
    return QCoreApplication::translate("Workbench", "最终模型载入失败 · 保留只读预览");
  if (selectableModelAvailable())
    return QCoreApplication::translate("Workbench", mEditToolsLocked
        ? AppLanguage::source("最终模型已就绪 · 编辑工具已锁定")
        : AppLanguage::source("最终模型已就绪 · 工具已恢复"));
  return QCoreApplication::translate("Workbench", "只读预览 · 可自由观察，不修改源数据");
}

void NativeViewport::setPreviewScene(const QString &path, qint64 count, const ObservationFileIntegrity &integrity) {
  if (!mProcessingScene) return;
  if (mProcessingPreviewPaused) {
    // Snapshot retention may remove older files. Do not let an expired path
    // discard the newest still-existing candidate, and never parse it here.
    if (QFileInfo(path).isFile()) {
      mPausedPreviewCandidatePath = path;
      mPausedPreviewCandidateCount = count;
      mPausedPreviewCandidateIntegrity = integrity;
    }
    return;
  }
  QSignalBlocker previewSignals(this);
  if (mProcessingPreviewVisible) previewSignals.unblock();
  QScopedValueRollback<std::shared_ptr<SceneState>> sceneScope(mScene, mProcessingScene);
  QScopedValueRollback<bool> background(mRenderingInactiveScene, !mProcessingPreviewVisible);
  loadContinuousScene(path, count, integrity);
}

void NativeViewport::loadContinuousScene(const QString &path, qint64 count, const ObservationFileIntegrity &integrity) {
  if (mScene == mProcessingScene && mProcessingPreviewPaused) {
    if (QFileInfo(path).isFile()) {
      mPausedPreviewCandidatePath = path;
      mPausedPreviewCandidateCount = count;
      mPausedPreviewCandidateIntegrity = integrity;
    }
    return;
  }
  if (path.isEmpty() || path == mScene->mRequestedScenePath) return;
  if (mScene->previewLoadBusy) {
    mScene->queuedPreviewPath = path;
    mScene->queuedPreviewCount = count;
    mScene->queuedPreviewIntegrity = integrity;
    return;
  }
  // Do not invalidate visible geometry or the user's camera while reading.
  ++mScene->mSceneGeneration;
  if (mScene->mSelectionBusy) {
    mScene->mSelectionBusy = false;
    emit selectionBusyChanged(false);
  }
  mScene->mRequestedScenePath = path;
  mScene->requestedPreviewCount = count;
  mScene->requestedPreviewIntegrity = integrity;
  mScene->previewLoadBusy = true;
  mScene->previewLoadFailed = false;
  if (context() && context()->isValid() && !mScene->buffersInitialized) {
    const bool alreadyCurrent = QOpenGLContext::currentContext() == context();
    if (!alreadyCurrent) makeCurrent();
    initializeSceneBuffers();
    if (!alreadyCurrent) doneCurrent();
  }
  notifyEditState();
  notifyModelInteractionState();
  startSceneLoad(path, true);
}

void NativeViewport::setScene(const QString &scenePath,
                              const qint64 gaussianCount) {
  if (mSceneStates.isEmpty()) mSceneStates.append(mScene);
  mScene->mGaussianCount = gaussianCount;
  if (mScene->mRequestedScenePath == scenePath) {
    reloadCameraTrajectory(scenePath, false);
    update();
    return;
  }
  if (!mRenderingInactiveScene) resetPresentationMetrics();

  ++mScene->mSceneGeneration;
  mScene->resourceLoading = false;
  mScene->resourceNeedsReload = false;
  mScene->resourceForcePagedRetry = false;
  mScene->resourceResidentUploadFailed = false;
  mScene->resourceResidentRamPeakBytes = 0;
  mScene->resourceResidentGpuBytes = 0;
  mScene->resourceResidentStorageSupported = true;
  mScene->resourceLoadReservation.reset();
  mScene->resourceUploadDeferred = false;
  mScene->resourceMeshPageReservations.clear();
  mScene->resourcePointPageReservations.clear();
  mScene->previewLoadBusy = false;
  mScene->previewLoadFailed = false;
  mScene->queuedPreviewPath.clear();
  if (!mRenderingInactiveScene) {
    mProcessingStage.clear();
    mProcessingPreviewPresent = false;
  }
  if (mScene->mSelectionBusy) {
    mScene->mSelectionBusy = false;
    emit selectionBusyChanged(false);
  }
  mSelectionGestureActive = false;
  mModelSelected = false;
  mModelDragActive = false;
  mTransformGizmoDragActive = false;
  mTransformGizmoHover = {};
  mTransformGizmoPress = {};
  mTransformToolHover = -1;
  if (mMode == InteractionMode::Move || mMode == InteractionMode::Rotate ||
      mMode == InteractionMode::Scale) {
    mMode = InteractionMode::Inspect;
    setCursor(defaultInteractionCursor(mMode));
    emit interactionModeChanged(mMode);
  }
  mSelectionPath.clear();
  mBrushCursorVisible = false;
  mTemporaryOrbitActive = false;
  mScene->mRequestedScenePath = scenePath;
  mScene->mScenePath = scenePath;
  mScene->mSourceVertexCount = 0;
  mScene->mSourceFaceCount = 0;
  mScene->mPreviewPointCount = 0;
  mScene->mPreviewTriangleCount = 0;
  mScene->mRenderedPointCount = 0;
  mScene->mFullResolutionPointCount = 0;
  mScene->mUploadedFullResolutionPointCount = 0;
  mScene->mFullResolutionMeshTriangleCount = 0;
  mScene->mUploadedFullResolutionMeshTriangleCount = 0;
  mScene->mDrawnFullResolutionMeshTriangleCount = 0;
  mScene->mRenderedMeshIndexCount = 0;
  updateFrameRefreshPolicy();
  const bool gaussianAvailabilityChanged = gaussianRenderingAvailable();
  const bool meshAvailabilityChanged = meshRenderingAvailable();
  const bool renderModeChangedToPoints = mScene->mRenderMode != RenderMode::Points;
  mScene->mHasGaussianAttributes = false;
  mScene->mHasSurfelAttributes = false;
  mScene->mQualityMip = {};
  mScene->mHasMesh = false;
  mScene->mPreviewOnlyScene = false;
  mScene->mRenderMode = RenderMode::Points;
  const bool hadSceneCoordinates = mScene->mSceneCoordinates.valid;
  mScene->mSceneCoordinates = {};
  mScene->mSceneLoadMessage.clear();
  mScene->mSourcePositions.clear();
  mScene->mSourcePositions.squeeze();
  mScene->mPreviewVertices.clear();
  mScene->mPreviewVertices.squeeze();
  mScene->mPendingVertices = QVector<PointCloudVertex>{};
  mScene->gaussianGpu.clear();
  mScene->depthSorter = GaussianDepthSorter{};
  mScene->mSphericalHarmonics = {};
  mScene->indexedGaussians = false;
  mScene->sortDirectionValid = false;
  mScene->mPointCache = {};
  mScene->mDesiredPointCacheNodes.clear();
  mScene->mPointCacheReadsInFlight.clear();
  ++mScene->mPointCacheReadEpoch;
  mScene->mPointCacheFailedNodes.clear();
  mScene->mPendingPointCachePages.clear();
  mScene->mPendingPointCachePages.squeeze();
  mScene->mPointCacheError.clear();
  mScene->mFullResolutionPointClearPending = true;
  mScene->mMeshCache = {};
  mScene->mDesiredMeshCacheNodes.clear();
  mScene->mMeshCacheReadsInFlight.clear();
  mScene->mMeshCacheFailedNodes.clear();
  mScene->mPendingMeshCachePages.clear();
  mScene->mPendingMeshCachePages.squeeze();
  mScene->mMeshCacheError.clear();
  mScene->mFullResolutionMeshClearPending = true;
  mScene->mMeshTexturePath.clear();
  mScene->mMeshTextureError.clear();
  mScene->mPendingMeshTexture = {};
  mScene->mMeshTextureSize = {};
  mScene->mMeshHasTextureCoordinates = false;
  mScene->mMeshTextureUploadPending = false;
  mScene->mMeshTextureClearPending = true;
  mScene->mMeshTextureReady = false;
  mScene->mPendingMeshVertices.clear();
  mScene->mPendingMeshVertices.squeeze();
  mScene->mPendingMeshIndices.clear();
  mScene->mPendingMeshIndices.squeeze();
  mScene->mSceneCenter = QVector3D(0.0F, 0.0F, 0.0F);
  mScene->sourceTranslation = {};
  mScene->mModelTranslation = {};
  mScene->mModelRotation = {};
  mScene->mModelScale = QVector3D(1.0F, 1.0F, 1.0F);
  resetModelTransformHistory();
  mScene->mSceneRadius = 4.0F;
  forgetPointEdits(mScene.get());
  mScene->mEditModel.reset(0);
  mScene->retainedBounds.reset();
  mScene->mPointUploadPending = true;
  mScene->mMeshUploadPending = true;
  notifyEditState();
  notifyModelInteractionState();
  if (gaussianAvailabilityChanged) {
    emit gaussianRenderingAvailabilityChanged(false);
  }
  if (meshAvailabilityChanged) {
    emit meshRenderingAvailabilityChanged(false);
  }
  if (renderModeChangedToPoints) {
    emit renderModeChanged(mScene->mRenderMode);
  }
  if (hadSceneCoordinates) {
    emit sceneCoordinatesChanged();
  }
  reloadCameraTrajectory(scenePath, true);
  if (!mRenderingInactiveScene) resetCamera();
  if (scenePath.isEmpty()) {
    return;
  }
  startSceneLoad(scenePath);
  update();
}

void NativeViewport::setShowCameras(const bool enabled) {
  if (mShowCameras == enabled) {
    return;
  }
  mShowCameras = enabled;
  if (!enabled) mCameraCardPress = -1;
  update();
}

void NativeViewport::setShowCameraFrustums(const bool enabled) {
  if (mShowCameraFrustums == enabled) return;
  mShowCameraFrustums = enabled;
  update();
}

void NativeViewport::setShowCameraRecordOrder(const bool enabled) {
  if (mShowCameraRecordOrder == enabled) return;
  mShowCameraRecordOrder = enabled;
  update();
}

void NativeViewport::setShowCameraPhotos(const bool enabled) {
  if (mShowCameraPhotos == enabled) return;
  mShowCameraPhotos = enabled;
  if (!enabled) {
    ++*mCameraPhotoEpoch;
    mWantedCameraThumbnails.clear();
  }
  update();
}

void NativeViewport::setShowCameraLabels(const bool enabled) {
  if (mShowCameraLabels == enabled) return;
  mShowCameraLabels = enabled;
  update();
}

bool NativeViewport::cameraPhotoContextMatches() const {
  return mCameraPhotoScene.lock() == mScene &&
         mCameraPhotoTrajectoryGeneration == mScene->mPublishedCameraTrajectoryRevision;
}

TrainingPreviewPhotoScope NativeViewport::trainingPreviewPhotoScope() const {
  return displayingProcessingPreview() ? mScene->trainingPreviewPhotoScope : TrainingPreviewPhotoScope{};
}

QString NativeViewport::cameraInputDataIdentity() const {
  return mScene->mCameraTrajectory.inputDataIdentity();
}

QString NativeViewport::cameraPhotoName(const qsizetype index) const {
  const auto &cameras = mScene->mCameraTrajectory.cameras();
  return index >= 0 && index < cameras.size() ? cameras[index].imageName : QString();
}

QString NativeViewport::cameraPhotoViewId(const qsizetype index) const {
  const auto &cameras = mScene->mCameraTrajectory.cameras();
  return index >= 0 && index < cameras.size() ? cameras[index].viewId : QString();
}

CameraPhotoReference NativeViewport::cameraPhotoReference(const qsizetype index) const {
  return cameraPhotoContextMatches() ? mCameraPhotoReferences.value(index) : CameraPhotoReference{};
}

bool NativeViewport::highlightCameraPhoto(const qsizetype index) {
  if (index < 0 || index >= cameraCount()) return false;
  mHighlightedCameraPhoto = index;
  if (mShowCalibratedPhoto && !mCalibratedPhotoLocked) {
    if (calibratedPhotoKey(index) != calibratedPhotoKey(mCalibratedPhotoIndex))
      invalidateCalibratedPhoto();
    // A pending auto-follow decode must not win a later manual click, even
    // when the clicked photograph is the one still being displayed.
    mRequestedPhotoIndex = index;
    mCalibratedPhotoRequestedKey = calibratedPhotoKey(index);
    mCalibratedPhotoKeyUnavailable = false;
    mCalibratedPhotoSelectionView.reset();
    scheduleCalibratedPhoto();
  }
  update();
  return true;
}

std::optional<NativeViewport::CalibratedPhoto> NativeViewport::calibratedPhoto(
    const CameraPose &pose, const CameraPhotoReference &reference) {
  if (!pose.photoIntrinsics || !validCameraPhotoDigest(reference.sha256) ||
      !validCameraPhotoRelativePath(reference.relativePath)) return std::nullopt;
  return CalibratedPhoto{reference, *pose.photoIntrinsics, pose.imageName};
}

void NativeViewport::replaceCameraPhotoReferences(QHash<qsizetype, CameraPhotoReference> references,
    QHash<qsizetype, CalibratedPhoto> calibrated) {
  const bool sameScene = mCameraPhotoScene.lock() == mScene;
  if (sameScene && mCameraPhotoReferences == references && mCalibratedPhotos == calibrated) {
    mCameraPhotoTrajectoryGeneration = mScene->mPublishedCameraTrajectoryRevision;
    scheduleCalibratedPhoto();
    return;
  }
  if (!sameScene) {
    mCalibratedPhotoRequestedKey.clear();
    setCalibratedPhotoLocked(false);
  }
  if (!sameScene || mCalibratedPhotos != calibrated) invalidateCalibratedPhoto();
  mCalibratedPhotos = std::move(calibrated);
  ++*mCameraPhotoEpoch;
  mCameraPhotoScene = mScene;
  mCameraPhotoTrajectoryGeneration = mScene->mPublishedCameraTrajectoryRevision;
  mCameraPhotoReferences = std::move(references);
  mCameraThumbnails.clear();
  mWantedCameraThumbnails.clear();
  mHighlightedCameraPhoto = -1;
  mCameraCardPress = -1;
  if (mCameraPhotoFiles && !mCameraPhotoFiles->files().isEmpty())
    mCameraPhotoFiles->removePaths(mCameraPhotoFiles->files());
  emit cameraPhotoContextChanged();
  scheduleCalibratedPhoto();
  update();
}

void NativeViewport::setCameraPhotoDataset(const QString &root, const QString &inputIdentity) {
  QHash<qsizetype, CameraPhotoReference> references;
  QHash<qsizetype, CalibratedPhoto> calibrated;
  if (QDir::isAbsolutePath(root) && validCameraPhotoDigest(inputIdentity) &&
      inputIdentity == cameraInputDataIdentity()) {
    const auto &cameras = mScene->mCameraTrajectory.cameras();
    for (qsizetype index = 0; index < cameras.size(); ++index) {
      const auto &camera = cameras[index];
      if (!camera.viewId.isEmpty() && validCameraPhotoDigest(camera.imageSha256) &&
          validCameraPhotoRelativePath(camera.imageName)) {
        const CameraPhotoReference ref{root, camera.imageName, camera.imageSha256};
        references.insert(index, ref);
        if (mScene->mCameraTrajectory.metadataVerified())
          if (const auto photo = calibratedPhoto(camera, ref)) calibrated.insert(index, *photo);
      }
    }
  }
  replaceCameraPhotoReferences(std::move(references), std::move(calibrated));
}

void NativeViewport::setShowCalibratedPhoto(const bool enabled) {
  if (mShowCalibratedPhoto == enabled) return;
  mShowCalibratedPhoto = enabled;
  invalidateCalibratedPhoto();
  if (enabled) {
    mCalibratedPhotoRequestedKey = calibratedPhotoKey(mHighlightedCameraPhoto);
    scheduleCalibratedPhoto();
  } else {
    mCalibratedPhotoRequestedKey.clear();
    setCalibratedPhotoLocked(false);
  }
  update();
}

void NativeViewport::setCalibratedPhotoInFront(const bool enabled) {
  mCalibratedPhotoInFront = enabled;
  update();
}

void NativeViewport::beginPhotoReveal() {
  if (!photoUsesPlane()) return;
  // Live rendering can submit many frames before the next timer event.
  // The timer requests a repaint if idle; it does not gate the photo.
  constexpr int revealMs = 150;
  mPhotoRevealUntilMs = mResourceClock.elapsed() + revealMs;
  QTimer::singleShot(revealMs, Qt::PreciseTimer, this, [this] { update(); });
}

void NativeViewport::setPhotoMode(PhotoMode mode) {
  if (mPhotoMode == mode) return;
  mPhotoMode = mode;
  mPhotoFootprint.reset();
  mFrontPhotoBounds = {};
  if (calibratedPhotoReady()) beginPhotoReveal();
  mCalibratedPhotoHasCoverage.reset();
  mCalibratedPhotoProjectionUnavailable = false;
  update(); // Only presentation changes. Keep the verified source, interaction and model.
}

bool NativeViewport::hasPhotoOrbitRig() const {
  // A protected task can release its photo index when overlays are off.
  // Pose-only navigation must not depend on access to any image bytes.
  return !mReconstructionReviewOnly && mScene->visible &&
         camerasAvailable() && calibratedPhotoTransformSupported();
}

bool NativeViewport::uprightPhotoOrbit() const {
  return (mPhotoNavigation == PhotoNavigation::Upright && hasPhotoOrbitRig()) ||
         registeredNavigationActive();
}

bool NativeViewport::registeredNavigationActive() const {
  return (mPhotoNavigation == PhotoNavigation::Object || mPhotoNavigation == PhotoNavigation::Terrain) &&
         mShowCalibratedPhoto && scenePhotoActive() && hasPhotoOrbitRig();
}

void NativeViewport::setPhotoNavigation(PhotoNavigation mode) {
  if (mode == mPhotoNavigation) return;
  mPhotoNavigation = mode;
  if (mode == PhotoNavigation::Terrain && registeredNavigationActive()) {
    mRollDegrees = 0.F;
  }
  update();
}

void NativeViewport::orbitRegisteredPhoto(QPointF delta) {
  if (delta.isNull()) return;
  // A turntable has a fixed vertical. Repeated rotations about the current
  // screen up instead accumulate twist, particularly near an elevation pole.
  const bool custom = registeredNavigationActive();
  if (custom && mPhotoNavigation == PhotoNavigation::Terrain) {
    const auto next = orbitAnglesAfterLeftDrag(viewOrbitAngles(), delta.toPoint());
    mYawDegrees = next.yawDegrees;
    mPitchDegrees = std::clamp(next.pitchDegrees, -89.95F, 89.95F);
    mRollDegrees = 0.F;
    return;
  }
  const QVector3D up = modelMatrix().mapVector(mScene->mOrbitRigUp).normalized();
  const auto offset = orbitFrame(viewOrbitAngles()).cameraOffsetDirection;
  auto right = QVector3D::crossProduct(-offset, up);
  if (right.lengthSquared() < 1.e-8F) right = navigationView().row(0).toVector3D();
  const float pitch = std::asin(std::clamp(QVector3D::dotProduct(offset,up),-1.F,1.F))*180.F/kPi;
  const float limit = custom ? 89.95F : 89.F;
  const float tilt = std::clamp(pitch + .28F * float(delta.y()),-limit,limit) - pitch;
  const auto rotation = QQuaternion::fromAxisAndAngle(up,-.32F * float(delta.x())) *
                        QQuaternion::fromAxisAndAngle(right.normalized(),-tilt);
  auto next = orbitAnglesAfterRotation(viewOrbitAngles(), rotation);
  if (!custom) {
    // After a deliberate axis rotation or a rolled source camera, ease
    // back to rig vertical in proportion to input, not on toggle/release.
    const auto frame = orbitFrame(next);
    const auto normal = frame.cameraOffsetDirection;
    const auto level = (up - normal * QVector3D::dotProduct(up, normal)).normalized();
    const float error = std::atan2(QVector3D::dotProduct(normal, QVector3D::crossProduct(frame.upDirection, level)),
                                   QVector3D::dotProduct(frame.upDirection, level)) * 180.F / kPi;
    const float budget = .4F * float(std::hypot(delta.x(),delta.y()));
    next.rollDegrees = std::remainder(next.rollDegrees + std::clamp(error,-budget,budget),360.F);
  }
  mYawDegrees = next.yawDegrees;
  mPitchDegrees = next.pitchDegrees;
  mRollDegrees = next.rollDegrees;
}

void NativeViewport::setCalibratedPhotoLocked(const bool locked) {
  if (mCalibratedPhotoLocked == locked) return;
  mCalibratedPhotoLocked = locked;
  if (!locked) mCalibratedPhotoRequestedKey.clear();
  else if (mPhotoFootprint && mPhotoFootprint->index == mRequestedPhotoIndex) {
    // A lock on the blue frame belongs to that capture, not to the old
    // texture held in the cache while the new photograph decodes.
    mCalibratedPhotoRequestedKey = calibratedPhotoKey(mRequestedPhotoIndex);
  }
  else if (mCalibratedPhotoIndex >= 0) {
    // A decode submitted before locking cannot replace the locked photo.
    mRequestedPhotoIndex = mCalibratedPhotoIndex;
    mCalibratedPhotoRequestedKey = calibratedPhotoKey(mCalibratedPhotoIndex);
  }
  mCalibratedPhotoKeyUnavailable = false;
  mCalibratedPhotoSelectionView.reset();
  emit calibratedPhotoLockChanged(locked);
  scheduleCalibratedPhoto();
  update();
}

void NativeViewport::setCalibratedPhotoOpacity(const int percent) {
  mCalibratedPhotoOpacity = std::clamp(percent, 1, 100);
  update();
}

QString NativeViewport::calibratedPhotoKey(const qsizetype index) const {
  const auto &cameras = mScene->mCameraTrajectory.cameras();
  if (index < 0 || index >= cameras.size()) return {};
  const auto &pose = cameras[index];
  // Relative paths and canonical view IDs are distinct namespaces.
  return !pose.viewId.isEmpty() ? QStringLiteral("id:") + pose.viewId :
      !pose.imageName.isEmpty() ? QStringLiteral("image:") + pose.imageName : QString();
}

void NativeViewport::invalidateCalibratedPhoto() {
  mPhotoFootprint.reset();
  mPhotoRevealUntilMs = 0;
  mFrontPhotoBounds = {};
  ++*mCalibratedPhotoEpoch;
  mCalibratedPhotoRead = {};
  mRequestedPhotoIndex = -1;
  mCalibratedPhotoKeyUnavailable = false;
  mCalibratedPhotoIndex = -1;
  mCalibratedPhotoSelectionView.reset();
  mCalibratedPhotoHasCoverage.reset();
  if (mCalibratedPhotoFile && !mCalibratedPhotoFile->files().isEmpty())
    mCalibratedPhotoFile->removePaths(mCalibratedPhotoFile->files());
}

bool NativeViewport::calibratedPhotoTransformSupported() const {
  // A non-uniform or mirrored object transform cannot keep the same physical
  // pinhole camera using this viewport's ordinary orthonormal view matrix.
  const auto model = modelMatrix();
  const auto x = model.mapVector(QVector3D(1, 0, 0));
  const auto y = model.mapVector(QVector3D(0, 1, 0));
  const auto z = model.mapVector(QVector3D(0, 0, 1));
  const float scale = x.length();
  if (!std::isfinite(scale) || scale < 1e-8F) return false;
  const auto a = x / scale, b = y / scale, c = z / scale;
  return std::abs(b.lengthSquared() - 1.F) < 1e-5F &&
      std::abs(c.lengthSquared() - 1.F) < 1e-5F &&
      std::abs(QVector3D::dotProduct(a, b)) < 1e-5F &&
      (QVector3D::crossProduct(a, b) - c).lengthSquared() < 1e-10F;
}

bool NativeViewport::calibratedPhotoReady() const {
  return mShowCalibratedPhoto && mScene->visible && cameraPhotoContextMatches() &&
      mCalibratedPhotos.contains(mCalibratedPhotoIndex) && !mCalibratedPhotoRead.pixels.isNull() &&
      calibratedPhotoTransformSupported();
}

void NativeViewport::scheduleCalibratedPhoto() {
  if (!mShowCalibratedPhoto || mCalibratedPhotoNavigationQueued || !mScene->visible ||
      !cameraPhotoContextMatches() || mCalibratedPhotos.isEmpty() ||
      mCalibratedPhotoKeyUnavailable ||
      mViewSnapTimer->isActive() ||
      (displayingProcessingPreview() && (mProcessingPreviewPaused || mProcessingPreviewResumePending)) ||
      !calibratedPhotoTransformSupported()) return;
  // During a continuous sweep allow a submitted read to finish. Its completion
  // schedules another frame using the latest view, not a backlog of moves.
  if (mCalibratedPhotoReadBusy && mPressedButtons != Qt::NoButton &&
      mCalibratedPhotoRequestedKey.isEmpty()) return;
  if (mCalibratedPhotoSelectionView &&
      (mCalibratedPhotoLocked || (*mCalibratedPhotoSelectionView == navigationView() &&
                                  mCalibratedPhotoSelectionModel == modelMatrix()))) return;
  mCalibratedPhotoNavigationQueued = true;
  // Coalesce moves, but do not defer the entire gesture until release.
  QTimer::singleShot(45, this, [this] {
    mCalibratedPhotoNavigationQueued = false;
    updateCalibratedPhoto();
  });
}

void NativeViewport::updateCalibratedPhoto() {
  if (!mShowCalibratedPhoto || !mScene->visible || !cameraPhotoContextMatches() ||
      mCalibratedPhotos.isEmpty() ||
      mViewSnapTimer->isActive() || !calibratedPhotoTransformSupported() ||
      (displayingProcessingPreview() && (mProcessingPreviewPaused || mProcessingPreviewResumePending)))
    return;
  // Choose from the unsnapped orbit. Feeding the display pose back here
  // would pin the first capture forever, even while the user keeps dragging.
  const auto model = modelMatrix();
  const auto eye = navigationEye();
  const auto direction = -orbitFrame(viewOrbitAngles()).cameraOffsetDirection;
  const double radius = std::max<double>(mScene->mSceneRadius *
      model.mapVector(QVector3D(1, 0, 0)).length(), 1e-4);
  const auto &poses = mScene->mCameraTrajectory.cameras();
  double best = std::numeric_limits<double>::infinity();
  const double viewScale = std::max(radius * radius, double((eye - mTarget).lengthSquared()));
  qsizetype index = -1;
  // Manual picks already carry the row and its stable ID. Recheck both on
  // the current trajectory. After reordering, or for legacy names without
  // a unique view ID, retain the ordinary key search and tie breaking.
  if (!mCalibratedPhotoRequestedKey.isEmpty() && mRequestedPhotoIndex >= 0 &&
      mRequestedPhotoIndex < poses.size() && !poses[mRequestedPhotoIndex].viewId.isEmpty() &&
      mCalibratedPhotos.contains(mRequestedPhotoIndex) &&
      calibratedPhotoKey(mRequestedPhotoIndex) == mCalibratedPhotoRequestedKey)
    index = mRequestedPhotoIndex;
  auto it = index < 0 ? mCalibratedPhotos.cbegin() : mCalibratedPhotos.cend();
  for (; it != mCalibratedPhotos.cend(); ++it) {
    const auto candidate = it.key();
    if (candidate < 0 || candidate >= poses.size()) continue;
    if (!mCalibratedPhotoRequestedKey.isEmpty() && calibratedPhotoKey(candidate) != mCalibratedPhotoRequestedKey)
      continue;
    const auto &pose = poses[candidate];
    const auto center = model.map(mScene->mSceneCoordinates.localFromGlobal(pose.globalPosition));
    const auto forward = model.mapVector(pose.forward).normalized();
    // At distant zoom levels a raw squared distance overwhelms orientation.
    // Prefer cameras whose calibrated field contains the point being inspected.
    const double distance2 = (center - eye).lengthSquared();
    const auto aim = mTarget - center;
    const double z = QVector3D::dotProduct(aim, forward);
    const double facing = std::clamp(double(QVector3D::dotProduct(direction, forward)), -1., 1.);
    const bool exact = distance2 <= radius * radius * 1.e-10 && facing > .999999;
    double score = distance2 / std::max(viewScale, double(aim.lengthSquared())) + 2. * (1. - facing);
    if (!mCalibratedPhotoRequestedKey.isEmpty() || exact) {
      score = 0.;
    } else if (z > 0.) {
      const auto down = model.mapVector(pose.imageDown).normalized();
      const auto right = QVector3D::crossProduct(down, forward).normalized();
      const auto &k = it->intrinsics;
      const double x = QVector3D::dotProduct(aim, right) / z;
      const double y = QVector3D::dotProduct(aim, down) / z;
      const double u = (k[0]*x + k[4]*y + k[2]) / k[5], v = (k[1]*y + k[3]) / k[6];
      if (u < 0. || u >= 1. || v < 0. || v >= 1.) score += 8.;
    } else {
      score += 10.;
    }
    // Small, bounded hysteresis near the bisector of adjacent cameras.
    const double margin = fittedPhotoMode() ? .012 : .002;
    if (!exact && candidate == mCalibratedPhotoIndex && score > margin + .001) score -= margin;
    if (std::isfinite(score) && (score < best || (score == best && candidate < index))) {
      best = score;
      index = candidate;
    }
  }
  if (index < 0) {
    mCalibratedPhotoKeyUnavailable = true;
    update();
    return;
  }
  mRequestedPhotoIndex = index;
  mCalibratedPhotoSelectionModel = model;
  mCalibratedPhotoSelectionView = navigationView();
  if (mCalibratedPhotoLocked) mCalibratedPhotoRequestedKey = calibratedPhotoKey(index);
  else mCalibratedPhotoRequestedKey.clear();
  // A locked photo can remain visible while a different original is inspected.
  // On unlock the best view can be the already decoded one, with no callback.
  if (!mCalibratedPhotoLocked && index == mCalibratedPhotoIndex &&
      index != mHighlightedCameraPhoto && calibratedPhotoReady()) {
    mHighlightedCameraPhoto = index;
    emit overlayPhotoPresented(index);
  }
  readCalibratedPhoto();
  update();
}

void NativeViewport::readCalibratedPhoto() {
  const auto index = mRequestedPhotoIndex;
  const auto selected = mCalibratedPhotos.constFind(index);
  if (!mShowCalibratedPhoto || !cameraPhotoContextMatches() || mCalibratedPhotoReadBusy ||
      index == mCalibratedPhotoIndex || selected == mCalibratedPhotos.cend()) return;
  const auto ref = selected->reference;
  const auto k = selected->intrinsics;
  const QSize raster{int(k[5]), int(k[6])};
  const auto epoch = mCalibratedPhotoEpoch;
  const auto generation = epoch->load();
  mCalibratedPhotoReadBusy = true;
  auto *watcher = new QFutureWatcher<CameraPhotoRead>(this);
  connect(watcher, &QFutureWatcher<CameraPhotoRead>::finished, this, [this,watcher,epoch,generation,ref,index] {
    const auto result = watcher->result();
    watcher->deleteLater();
    mCalibratedPhotoReadBusy = false;
    const auto currentPhoto = mCalibratedPhotos.constFind(index);
    if (epoch->load() == generation && index == mRequestedPhotoIndex && mShowCalibratedPhoto &&
        cameraPhotoContextMatches() && currentPhoto != mCalibratedPhotos.cend() &&
        currentPhoto->reference == ref) {
      if (mCalibratedPhotoFile && !mCalibratedPhotoFile->files().isEmpty())
        mCalibratedPhotoFile->removePaths(mCalibratedPhotoFile->files());
      const bool replacingVerified = calibratedPhotoReady();
      mCalibratedPhotoIndex = index;
      mCalibratedPhotoRead = result;
      mCalibratedPhotoHasCoverage.reset();
      if (result.status == CameraPhotoStatus::Available) {
        if (!mCalibratedPhotoFile) {
          mCalibratedPhotoFile = new QFileSystemWatcher(this);
          connect(mCalibratedPhotoFile, &QFileSystemWatcher::fileChanged, this, [this](const QString &path) {
            const auto current = mCalibratedPhotos.constFind(mCalibratedPhotoIndex);
            if (current != mCalibratedPhotos.cend() &&
                QDir(current->reference.datasetRoot).filePath(current->reference.relativePath) == path) {
              ++*mCalibratedPhotoEpoch;
              mCalibratedPhotoRead = {{}, QFileInfo(path).isFile()
                  ? CameraPhotoStatus::Changed : CameraPhotoStatus::Missing};
              update();
            }
          });
        }
        mCalibratedPhotoFile->addPath(QDir(ref.datasetRoot).filePath(ref.relativePath));
        mHighlightedCameraPhoto = index;
        if (replacingVerified) mPhotoRevealUntilMs = 0;
        else beginPhotoReveal();
        emit overlayPhotoPresented(index);
      }
    }
    readCalibratedPhoto();
    update();
  });
  watcher->setFuture(QtConcurrent::run([ref, raster, epoch, generation] {
    return readCameraPhoto(ref, QSize(2048, 2048),
        [epoch,generation] { return epoch->load() != generation; }, raster);
  }));
}

void NativeViewport::setCameraPhotoReview(const QJsonObject &report, const QString &taskCameraIdentity) {
  const auto fromReport = cameraPhotoReferences(report);
  const auto overlayFromReport = cameraPhotoReferences(report, CameraPhotoRole::Calibrated);
  const auto reviewed = CameraTrajectory::fromReconstructionReview(report);
  QHash<qsizetype, CameraPhotoReference> references;
  QHash<qsizetype, CalibratedPhoto> calibrated;
  const auto &cameras = mScene->mCameraTrajectory.cameras();
  if (!reviewed.metadataVerified() || reviewed.invalidCameraCount() != 0) return;
  const auto addOverlay = [&](qsizetype index, const CameraPose &pose) {
    const auto ref = overlayFromReport.constFind(pose.viewId);
    if (ref != overlayFromReport.cend())
      if (const auto photo = calibratedPhoto(pose, *ref)) calibrated.insert(index, *photo);
  };
  const auto samePose = [](const CameraPose &a, const CameraPose &b) {
    const auto close = [](double lhs, double rhs) {
      return std::isfinite(lhs) && std::isfinite(rhs) &&
          std::abs(lhs - rhs) <= std::max(1e-6, std::abs(rhs) * 2e-7);
    };
    return close(a.globalPosition.x, b.globalPosition.x) &&
        close(a.globalPosition.y, b.globalPosition.y) && close(a.globalPosition.z, b.globalPosition.z) &&
        (a.right - b.right).lengthSquared() <= 1e-8F &&
        (a.imageDown - b.imageDown).lengthSquared() <= 1e-8F &&
        (a.forward - b.forward).lengthSquared() <= 1e-8F;
  };
  if (mReconstructionReviewOnly &&
      reviewed.sourcePath() == mScene->mCameraTrajectory.sourcePath()) {
    for (qsizetype index = 0; index < cameras.size(); ++index) {
      const auto ref = fromReport.constFind(cameras[index].viewId);
      if (ref != fromReport.cend()) references.insert(index, *ref);
      addOverlay(index, cameras[index]);
    }
  } else if (!mReconstructionReviewOnly && validCameraPhotoDigest(taskCameraIdentity) &&
             report.value(QStringLiteral("photoScope")) == QJsonValue(QStringLiteral("task_originals")) &&
             report.value(QStringLiteral("sourceKind")) == QJsonValue(QStringLiteral("locked")) &&
             report.value(QStringLiteral("dataIdentity")) == QJsonValue(taskCameraIdentity)) {
    // Fixed-camera tasks explicitly write the stable view ID as img_name in
    // their OWN compatibility camera list. Bound models additionally record
    // the relative source path and digest. Never join either to a basename.
    const auto inputIdentity = cameraInputDataIdentity();
    const bool legacy = inputIdentity.isEmpty();
    QHash<QString, qsizetype> uses;
    QHash<QString, const CameraPose *> byId;
    for (const auto &camera : reviewed.cameras()) byId.insert(camera.viewId, &camera);
    for (const auto &camera : cameras) ++uses[legacy ? camera.imageName : camera.viewId];
    for (qsizetype index = 0; index < cameras.size(); ++index) {
      const auto &camera = cameras[index];
      const auto &id = legacy ? camera.imageName : camera.viewId;
      const auto ref = fromReport.constFind(id);
      if (ref == fromReport.cend() || uses.value(id) != 1) continue;
      if (legacy || (inputIdentity == taskCameraIdentity && camera.imageName == ref->relativePath &&
                     camera.imageSha256 == ref->sha256)) {
        references.insert(index, *ref);
        if (const auto *pose = byId.value(id, nullptr)) {
          if (legacy && samePose(camera, *pose)) addOverlay(index, *pose);
          if (!legacy && mScene->mCameraTrajectory.metadataVerified() &&
              camera.photoIntrinsics && camera.photoIntrinsics == pose->photoIntrinsics &&
              camera.pixelCoordinates == pose->pixelCoordinates)
            addOverlay(index, *pose);
        }
      }
    }
  } else if (!mReconstructionReviewOnly && cameraInputDataIdentity().isEmpty() &&
             report.value(QStringLiteral("sourceKind")) == QJsonValue(QStringLiteral("colmap")) &&
             report.value(QStringLiteral("selectedGroup")) == QJsonValue(QStringLiteral("sparse/0"))) {
    // This path is only called for an exact workspace-owned generation result.
    // Only a complete relative COLMAP image name and its matching stored pose
    // can join the verified report; IDs in legacy cameras.json are often row
    // numbers and must not be used to guess a photo.
    QHash<QString, const CameraPose *> byName;
    QHash<QString, qsizetype> uses;
    for (const auto &camera : cameras)
      ++uses[camera.imageName.normalized(QString::NormalizationForm_C).toCaseFolded()];
    for (const auto &camera : reviewed.cameras()) {
      if (byName.contains(camera.imageName)) byName[camera.imageName] = nullptr;
      else byName.insert(camera.imageName, &camera);
    }
    for (qsizetype index = 0; index < cameras.size(); ++index) {
      const auto &camera = cameras[index];
      const auto *pose = byName.value(camera.imageName, nullptr);
      if (!pose || !validCameraPhotoRelativePath(camera.imageName)) continue;
      if (!samePose(camera, *pose)) continue;
      const auto ref = fromReport.constFind(pose->viewId);
      if (ref != fromReport.cend()) references.insert(index, *ref);
      if (uses.value(camera.imageName.normalized(QString::NormalizationForm_C).toCaseFolded()) == 1 &&
          (camera.width <= 0 || camera.width == pose->width) &&
          (camera.height <= 0 || camera.height == pose->height))
        addOverlay(index, *pose);
    }
  }
  replaceCameraPhotoReferences(std::move(references), std::move(calibrated));
}

void NativeViewport::setEditToolsLocked(const bool locked) {
  if (mEditToolsLocked == locked) return;
  mEditToolsLocked = locked;
  mObservationDragActive = false;
  // Roll back an uncommitted drag before entering navigation-only mode.
  // Keep the selection, gizmo mode and undo history for the next edit session.
  if (locked) {
    ++mSelectionRequestEpoch;
    setInteractionMode(InteractionMode::Inspect);
  }
  mTransformGizmoHover = {};
  mTransformGizmoPress = {};
  mTransformToolHover = -1;
  mPressedButtons = Qt::NoButton;
  setToolTip({});
  QToolTip::hideText();
  setCursor(defaultInteractionCursor(mMode));
  emit editToolsLockedChanged(locked);
  update();
}

void NativeViewport::setShowObservationTrackball(const bool visible) {
  mShowObservationTrackball = visible;
  update();
}

void NativeViewport::setTightSelectionBounds(bool enabled) {
  if (mTightSelectionBounds == enabled) return;
  mTightSelectionBounds = enabled;
  update();
}

bool NativeViewport::observationTrackballVisible() const {
  const auto displayed = displayedSceneStates();
  const bool collectionAvailable = visibleModelAvailable() ||
      std::any_of(displayed.cbegin(), displayed.cend(), [](const auto &state) {
        return state->visible && !state->mScenePath.isEmpty() &&
            (state->mPreviewPointCount > 0 || state->mPreviewTriangleCount > 0 ||
             state->mRenderedPointCount > 0 || state->mRenderedMeshIndexCount > 0 ||
             state->mFullResolutionPointCount > 0 || state->mFullResolutionMeshTriangleCount > 0);
      });
  return mEditToolsLocked && mShowObservationTrackball &&
         mMode == InteractionMode::Inspect && collectionAvailable;
}

float NativeViewport::observationTrackballRadius() const {
  // A navigation guide, not a scene-space object. Metashape sizes its
  // trackball relative to the viewport rather than changing model scale.
  return std::max(1.0F, static_cast<float>(std::min(width(), height())) * 0.12F);
}

int NativeViewport::observationTrackballAxisAt(const QPointF &position, QPointF *tangent) const {
  if (!observationTrackballVisible() || mFrontPhotoBounds.contains(position) ||
      (mPhotoFootprint && !mCameraViewActive && registeredNavigationActive())) return -1;
  const QPointF center(width() * 0.5, height() * 0.5);
  const float radius = observationTrackballRadius();
  if (QLineF(center, position).length() < radius * 0.2F) return -1;
  const QMatrix4x4 view = viewMatrix();
  qreal best = 4.0;
  int result = -1;
  for (int axis = 0; axis < 3; ++axis) {
    QPointF previous;
    for (int step = 0; step <= 128; ++step) {
      const float angle = step * (2.0F * kPi / 128.0F);
      QVector3D world;
      world[(axis + 1) % 3] = std::cos(angle);
      world[(axis + 2) % 3] = std::sin(angle);
      const QVector3D point = view.mapVector(world);
      const QPointF screen = center + QPointF(qreal(point.x()) * radius, -qreal(point.y()) * radius);
      if (step > 0 && point.z() > 0.05F) {
        const QPointF segment = screen - previous;
        const qreal length = QPointF::dotProduct(segment, segment);
        const qreal t = length > 1.0e-8 ? std::clamp(QPointF::dotProduct(position - previous, segment) / length, 0.0, 1.0) : 0.0;
        const qreal distance = QLineF(position, previous + segment * t).length();
        if (distance < best && length > 1.e-8) {
          best = distance;
          result = axis;
          if (tangent) *tangent = segment / std::sqrt(length);
        }
      }
      previous = screen;
    }
  }
  return result;
}

void NativeViewport::beginObservationRotation(const QPointF &position, const bool pickAxis) {
  mViewSnapTimer->stop();
  // Merely pressing or clicking the guide is not a change of viewpoint.
  mObservationDragActive = true;
  mObservationDragMoved = false;
  mObservationDragStart = position;
  mObservationDragAngles = viewOrbitAngles();
  mObservationDragRadius = observationTrackballRadius();
  mObservationDragAxis = pickAxis && !registeredNavigationActive()
      ? observationTrackballAxisAt(position, &mObservationAxisTangent) : -1;
}

void NativeViewport::updateObservationRotation(const QPointF &position) {
  if (!mObservationDragActive) return;
  if (!mObservationDragMoved && position == mObservationDragStart) return;
  if (!mObservationDragMoved && mCameraViewActive) leaveCameraView();
  (void)prepareCameraOrbit();
  mObservationDragMoved = true;
  if (mObservationDragAxis < 0 && uprightPhotoOrbit()) {
    orbitRegisteredPhoto(position - mObservationDragStart);
    mObservationDragStart = position;
    return;
  }
  OrbitAngles angles;
  if (mObservationDragAxis >= 0) {
    QVector3D axis;
    axis[mObservationDragAxis] = 1.0F;
    // The projected tangent is fixed at press. No angle about a vanishing
    // cursor-to-centre vector, including for an intentional axis drag.
    const float angle = float(QPointF::dotProduct(position - mObservationDragStart, mObservationAxisTangent))
                        * (180.F / kPi) / mObservationDragRadius;
    angles = orbitAnglesAfterRotation(mObservationDragAngles,
                                      QQuaternion::fromAxisAndAngle(axis, -angle));
  } else {
    // The small sphere is an axis guide, not a boundary for camera input.
    // Equator-clamped arcball vectors made radial drags outside it a no-op.
    angles = orbitAnglesAfterScreenDrag(viewOrbitAngles(), position - mObservationDragStart);
    mObservationDragStart = position;
  }
  mYawDegrees = angles.yawDegrees;
  mPitchDegrees = angles.pitchDegrees;
  mRollDegrees = angles.rollDegrees;
}

std::optional<QVector3D> NativeViewport::observationPointAt(const QPointF &position) {
  if (!rect().contains(position.toPoint())) return std::nullopt;
  const auto active = mScene;
  mCollectionProjection = projectionMatrix();
  auto states = displayedSceneStates();
  // Apply the same pixel-first order across layers as within one layer.
  // A nearer sample beside the cursor must not displace a direct hit.
  int nearestPixel = std::numeric_limits<int>::max();
  float nearestDepth = 1.0F;
  std::optional<QVector3D> result;
  for (const auto &state : states) {
    QScopedValueRollback<std::shared_ptr<SceneState>> scope(mScene, state);
    QScopedValueRollback<bool> background(mRenderingInactiveScene, state != active);
    QScopedValueRollback<QMatrix4x4> display(mLayerDisplayTransform, sceneDisplayTransform(*state, *active));
    if (!visibleModelAvailable()) continue;
    float depth = 1.0F;
    int pixelDistance = std::numeric_limits<int>::max();
    QVector3D point;
    if (modelGeometryHitAt(position, &depth, &point, &pixelDistance).value_or(false) &&
        (pixelDistance < nearestPixel || (pixelDistance == nearestPixel && depth < nearestDepth)) &&
        std::isfinite(point.x()) && std::isfinite(point.y()) && std::isfinite(point.z())) {
      nearestPixel = pixelDistance;
      nearestDepth = depth;
      result = point;
    }
  }
  logNavigationPick(mCollectionProjection, mOrthographic, result.has_value(), nearestDepth, nearestPixel);
  return result;
}

bool NativeViewport::centerObservationAt(const QPointF &position) {
  if (!mEditToolsLocked || mMode != InteractionMode::Inspect) return false;
  const auto point = observationPointAt(position);
  if (!point.has_value()) {
    AppTheme::showToolTip(this, mapToGlobal(position.toPoint()),
        QCoreApplication::translate("Workbench", "未命中模型表面，旋转中心保持不变") + QLatin1Char('\n') +
        QCoreApplication::translate("Workbench", "若近处的表面消失，请后退到能看见它的位置再双击。"));
    return false;
  }
  mViewSnapTimer->stop();
  leaveCameraView();
  mObservationDragActive = false;
  mPressedButtons = Qt::NoButton;
  mTarget = *point;
  // Recenter without modifying model transforms, projection or zoom scale.
  mCameraManipulated = true;
  update();
  return true;
}

void NativeViewport::drawObservationTrackball(QPainter &painter) {
  if (!observationTrackballVisible()) return;
  const QPointF center(width() * 0.5, height() * 0.5);
  const float radius = observationTrackballRadius();
  const bool hover = QLineF(mPointerPosition, center).length() <= radius;
  painter.save();
  painter.setRenderHint(QPainter::Antialiasing, true);
  QRadialGradient glass(center - QPointF(radius * 0.27F, radius * 0.3F), radius * 1.4F);
  glass.setColorAt(0.0, themeInk(QColor(227, 237, 245, hover ? 43 : 24),
                                QColor(255, 255, 255, hover ? 100 : 60)));
  glass.setColorAt(0.65, themeInk(QColor(163, 178, 193, hover ? 27 : 14),
                                 QColor(128, 132, 138, hover ? 56 : 36)));
  glass.setColorAt(1.0, themeInk(QColor(89, 103, 117, hover ? 46 : 26),
                                QColor(62, 68, 74, hover ? 80 : 58)));
  // Layer order only affects the scene. Keep the same untinted axis guide
  // over both sides so switching layers does not recolour the photo.
  const bool clearGuide = mPhotoNavigation == PhotoNavigation::Viewport &&
      mPhotoMode == PhotoMode::Registered && calibratedPhotoReady();
  if (clearGuide) painter.setBrush(Qt::NoBrush);
  else painter.setBrush(glass);
  painter.setPen(QPen(themeInk(QColor(207, 218, 228, hover ? 130 : 75),
                               QColor(78, 86, 97, hover ? 180 : 135)), 1.0));
  painter.drawEllipse(center, radius, radius);
  painter.setBrush(Qt::NoBrush);
  const auto view = viewMatrix();
  const int activeAxis = mObservationDragActive ? mObservationDragAxis : observationTrackballAxisAt(mPointerPosition);
  for (int axis = 0; axis < 3; ++axis) {
    QPointF previous;
    for (int step = 0; step <= 128; ++step) {
      const float angle = step * (2.0F * kPi / 128.0F);
      QVector3D world;
      world[(axis + 1) % 3] = std::cos(angle);
      world[(axis + 2) % 3] = std::sin(angle);
      const auto point = view.mapVector(world);
      const QPointF screen = center + QPointF(qreal(point.x()) * radius, -qreal(point.y()) * radius);
      QColor color = navigationAxisColor(axis);
      color.setAlpha(lightViewport()
                         ? point.z() < 0 ? 45 : activeAxis == axis ? 245 : hover ? 190 : 135
                         : point.z() < 0 ? 35 : activeAxis == axis ? 215 : hover ? 145 : 95);
      painter.setPen(QPen(color, activeAxis == axis ? 1.6 : 0.9));
      if (step > 0) painter.drawLine(previous, screen);
      previous = screen;
    }
  }
  painter.setPen(QPen(themeInk(QColor(236, 240, 243, 185),
                               QColor(28, 31, 36, 210)), 1.0));
  painter.drawLine(center - QPointF(3, 0), center + QPointF(3, 0));
  painter.drawLine(center - QPointF(0, 3), center + QPointF(0, 3));
  painter.restore();
}

void NativeViewport::setInteractionMode(const InteractionMode mode) {
  mBlankClickPending = false;
  mObservationDragActive = false;
  if (mEditToolsLocked && mode != InteractionMode::Inspect) return;
  if (isTrimInteractionMode(mode) && mSelectedSceneIds.size() > 1) return;
  if ((mode == InteractionMode::Move || mode == InteractionMode::Rotate ||
       mode == InteractionMode::Scale) &&
      !selectableModelAvailable()) {
    return;
  }
  if (mode == InteractionMode::Move) {
    selectModelForMove();
    return;
  }
  if (mode == InteractionMode::Rotate) {
    selectModelForRotate();
    return;
  }
  if (mode == InteractionMode::Scale) {
    selectModelForScale();
    return;
  }
  if (mModelDragActive) {
    finishModelTransform(false);
  }
  const InteractionMode previousMode = mMode;
  mMode = mode;
  if (mMode != InteractionMode::Inspect) {
    mModelSelected = false;
    mSelectedSceneIds.clear();
    notifySceneSelection();
  }
  mModelDragActive = false;
  mSelectionGestureActive = false;
  mSelectionPath.clear();
  mBrushCursorVisible = false;
  mTemporaryOrbitActive = false;
  setCursor(defaultInteractionCursor(mode));
  if (mMode != previousMode) {
    emit interactionModeChanged(mMode);
  }
  notifyModelInteractionState();
  update();
}

void NativeViewport::selectModel() {
  if (mScene->mSelectionBusy || !selectableModelAvailable()) {
    return;
  }
  // Toolbar actions select first. Cancel the previous preview before
  // switching modes so the next tool starts from the committed group pose.
  if (mModelDragActive) finishModelTransform(false);
  if (mScene->mEditModel.selectedCount() > 0) {
    mScene->mEditModel.clearSelection();
    rebuildRenderedVertices();
    notifyEditState();
  }
  mModelSelected = true;
  mSelectedSceneIds.insert(mScene->id);
  if (mMode != InteractionMode::Inspect) {
    const InteractionMode previousMode = mMode;
    mMode = InteractionMode::Inspect;
    mModelDragActive = false;
    mSelectionGestureActive = false;
    mSelectionPath.clear();
    mBrushCursorVisible = false;
    mTemporaryOrbitActive = false;
    setCursor(defaultInteractionCursor(mMode));
    if (previousMode != mMode) {
      emit interactionModeChanged(mMode);
    }
  }
  notifyModelInteractionState();
  notifySceneSelection();
  update();
}

bool NativeViewport::focusModel() {
  mObservationDragActive = false;
  const bool focusVisibleCollection = !mScene->visible && !mProcessingActive &&
      mScene != mProcessingScene && visibleSceneObjectCount() > 0;
  if (mScene->mSelectionBusy || (!selectableModelAvailable() && !focusVisibleCollection)) {
    return false;
  }
  if (mModelDragActive) {
    finishModelTransform(false);
  }
  QVector<QVector3D> corners;
  if (focusVisibleCollection) {
    // A hidden active row can remain the properties/export identity. Framing
    // is a camera operation: use its remaining visible selection or display
    // collection without revealing it, activating a source, or clearing edits.
    corners = selectionBoundsCorners();
    if (corners.isEmpty()) corners = displayedBoundsCorners();
  } else {
    selectModel();
    if (!mModelSelected) return false;
    corners = selectionBoundsCorners();
  }
  mPerspectiveFovDegrees = 46.0F;
  mFocalAspectCorrection = 1.0F;
  const float aspectRatio =
      height() > 0 ? static_cast<float>(width()) / static_cast<float>(height())
                   : 1.0F;
  const std::optional<ViewportCameraFrame> frame = viewportFrameForPoints(
      corners, viewOrbitAngles(), aspectRatio, mOrthographic);
  if (!frame.has_value()) {
    return false;
  }

  mViewSnapTimer->stop();
  leaveCameraView();
  mOrbitLens.reset();
  mTarget = frame->target;
  mDistance = clampViewportDistance(frame->distance, frame->radius);
  mCameraManipulated = false;
  setFocus(Qt::ShortcutFocusReason);
  update();
  return true;
}

void NativeViewport::selectModelForMove() {
  if (mEditToolsLocked) return;
  selectModel();
  if (mModelSelected) {
    mTransformGizmoMode = TransformGizmoMode::Move;
    beginModelTransform(InteractionMode::Move);
  }
}

void NativeViewport::selectModelForRotate() {
  if (mEditToolsLocked) return;
  if (mModelDragActive && mMode == InteractionMode::Rotate) {
    if (!mTrackballRotation) {
      mScene->mModelRotation = mModelDragStartTransform.rotation;
      mTrackballRotation = true;
      mTransformConstraint = {};
      mTransformNumericInput.clear();
      updateModelTransform(mModelTransformCurrentPosition,
                           mTransformModifiers);
      update();
    }
    return;
  }
  selectModel();
  if (mModelSelected) {
    mTransformGizmoMode = TransformGizmoMode::Rotate;
    beginModelTransform(InteractionMode::Rotate);
  }
}

void NativeViewport::selectModelForScale() {
  if (mEditToolsLocked) return;
  selectModel();
  if (mModelSelected) {
    mTransformGizmoMode = TransformGizmoMode::Scale;
    beginModelTransform(InteractionMode::Scale);
  }
}

void NativeViewport::setModelGizmoMode(const TransformGizmoMode mode) {
  if (mEditToolsLocked) return;
  if (mModelDragActive) {
    finishModelTransform(false);
  }
  mTransformGizmoMode = mode;
  mTransformGizmoHover = {};
  mTransformGizmoPress = {};
  setCursor(defaultInteractionCursor(mMode));
  update();
}

void NativeViewport::setModelTransform(const QVector3D &translation,
                                       const QQuaternion &rotation,
                                       const QVector3D &scale) {
  const QQuaternion normalizedRotation = normalizedModelRotation(rotation);
  const QVector3D normalizedScale = normalizedModelScale(scale);
  if (!std::isfinite(translation.x()) || !std::isfinite(translation.y()) ||
      !std::isfinite(translation.z()) ||
      sameSceneTransform(mScene->mModelTranslation, mScene->mModelRotation,
                         mScene->mModelScale, translation, normalizedRotation,
                         normalizedScale)) {
    return;
  }
  mScene->mModelTranslation = translation;
  mScene->mModelRotation = normalizedRotation;
  mScene->mModelScale = normalizedScale;
  mScene->sortDirectionValid = false;
  resetModelTransformHistory();
  notifyEditState();
  notifyModelInteractionState();
  update();
}

void NativeViewport::setModelTranslation(const QVector3D &translation) {
  setModelTransform(translation, mScene->mModelRotation, mScene->mModelScale);
}

void NativeViewport::setRenderMode(const RenderMode mode) {
  if (mode == RenderMode::Gaussians && !gaussianRenderingAvailable()) {
    return;
  }
  if (mode == RenderMode::Mesh && !meshRenderingAvailable()) {
    return;
  }
  if (mScene->mRenderMode == mode) {
    return;
  }
  mScene->mRenderMode = mode;
  rebuildRenderedVertices();
  emit renderModeChanged(mScene->mRenderMode);
  update();
}

void NativeViewport::setVisibleOnlySelection(const bool enabled) {
  mVisibleOnlySelection = enabled;
}

void NativeViewport::setBrushRadius(const int pixels) {
  mBrushRadius = std::clamp(static_cast<qreal>(pixels), 4.0, 256.0);
  if (mMode == InteractionMode::Brush) {
    update();
  }
}

void NativeViewport::resetCamera() {
  mObservationDragActive = false;
  mOrbitLens.reset();
  mViewSnapTimer->stop();
  float radius;
  if (mScene->visible) {
    mTarget = transformedSceneCenter();
    radius = transformedSceneRadius();
  } else {
    // The same exact corners determine both the center and the radius.
    // Keep them only for this reset so later edits cannot leave stale bounds.
    const auto corners = displayedBoundsCorners();
    mTarget = boundsCenter(corners);
    radius = displayedBoundsRadius(corners, mTarget);
  }
  mYawDegrees = 42.0F;
  mPitchDegrees = 24.0F;
  mRollDegrees = 0.0F;
  mPerspectiveFovDegrees = 46.0F;
  mFocalAspectCorrection = 1.0F;
  mDistance = clampViewportDistance(
      std::max(radius * 2.8F, 0.1F), radius);
  mOrthographic = false;
  mAxisView = NavigationAxis::None;
  mCameraViewActive = false;
  mStoredCameraView.reset();
  update();
}

void NativeViewport::clearSelection() {
  if (mScene->mSelectionBusy) {
    return;
  }
  if (mModelDragActive) {
    finishModelTransform(false);
    return;
  }
  mScene->mEditModel.clearSelection();
  const bool clearedModel = mModelSelected;
  mModelSelected = false;
  mSelectedSceneIds.clear();
  notifySceneSelection();
  mModelDragActive = false;
  mTransformGizmoDragActive = false;
  mTransformGizmoHover = {};
  mTransformGizmoPress = {};
  if (clearedModel &&
      (mMode == InteractionMode::Move || mMode == InteractionMode::Rotate ||
       mMode == InteractionMode::Scale)) {
    setInteractionMode(InteractionMode::Inspect);
  }
  rebuildRenderedVertices();
  notifyEditState();
  notifyModelInteractionState();
  update();
}

void NativeViewport::invertSelection() {
  if (mEditToolsLocked) return;
  if (mScene->mSelectionBusy || !hasEditableScene()) {
    return;
  }
  mScene->mEditModel.invertSelection();
  rebuildRenderedVertices();
  notifyEditState();
  update();
}

void NativeViewport::deleteSelection() {
  if (mEditToolsLocked || mApplyingHistory || mModelDragActive ||
      !hasEditableScene() || mScene->mSelectionBusy) return;
  SceneEditModel::Deletion delta;
  if (mScene->mEditModel.deleteSelection(&delta) == 0) return;
  recordDeletion(std::move(delta));
  mScene->refreshRetainedBounds();
  rebuildRenderedVertices();
  notifyEditState();
  notifyModelInteractionState();
  update();
}

void NativeViewport::undoEdit() { goToEdit(mEditCursor - 1); }

void NativeViewport::redoEdit() { goToEdit(mEditCursor + 1); }

bool NativeViewport::goToEdit(qsizetype position) {
  if (position < 0 || position > mEditHistory.size() || position == mEditCursor ||
      mApplyingHistory || mEditToolsLocked || mModelDragActive || mSelectionGestureActive ||
      mProcessingActive || mScene == mProcessingScene || mScene->mSelectionBusy) return false;

  // Validate the whole range first: a hidden member must not cause a
  // partial jump, nor may a step be skipped in favour of a different object.
  for (auto i = std::min(position, mEditCursor); i < std::max(position, mEditCursor); ++i)
    if (!canReplayEdit(i)) return false;

  const auto previous = mEditCursor;
  const bool forward = position > previous;
  QList<SceneObject> transforms;
  QList<std::shared_ptr<SceneState>> changed;
  {
    QScopedValueRollback<bool> replay(mApplyingHistory, true);
    while (mEditCursor != position) {
      const auto &step = mEditHistory.at(forward ? mEditCursor++ : --mEditCursor);
      if (step.deletion.count()) {
        auto state = step.layer.lock();
        state->mEditModel.replayDeletion(step.deletion, forward);
        if (!changed.contains(state)) changed.append(state);
        continue;
      }
      // Coalesce repeated edits to an object. Publish only its final TRS.
      for (const auto &item : (forward ? step.after : step.before)) {
        const auto found = std::find_if(transforms.begin(), transforms.end(),
            [&](const auto &t) { return t.id == item.id; });
        if (found == transforms.end()) transforms.append(item);
        else *found = item;
      }
    }
    if (!transforms.isEmpty()) applySceneTransforms(transforms, true);
    for (const auto &state : changed) {
      QScopedValueRollback<std::shared_ptr<SceneState>> scene(mScene, state);
      state->refreshRetainedBounds();
      rebuildRenderedVertices();
    }
  }
  notifyEditState();
  notifyModelInteractionState();
  emit editHistoryNavigated(previous, mEditCursor);
  update();
  return true;
}

ModelExportOptions NativeViewport::modelExportOptions() const {
  return exportOptionsFor(*mScene);
}

ModelExportOptions NativeViewport::exportOptionsFor(const SceneState &state) const {
  ModelExportOptions options;
  options.sourcePath = state.mScenePath;
  options.deletedVertices = state.mEditModel.deletedBits();
  if(state.mPreviewOnlyScene&&!state.mHasGaussianAttributes&&!state.mHasSurfelAttributes&&state.mPointCache.isValid()&&state.projectDeletionSource==state.mScenePath)
    options.deletedVertices=state.savedProjectDeletion;
  options.coordinates = state.mSceneCoordinates;
  const float displayScale = static_cast<float>(options.coordinates.displayScale);
  options.transform = {state.mModelTranslation / displayScale, state.mModelRotation, state.mModelScale};
  options.pivot = options.coordinates.globalFromLocal(state.mSceneCenter);
  options.sceneUnitScale = sourceToReferenceUnitScale(state);
  const auto reference = sceneReferenceCoordinates();
  options.sceneUnit = reference.unit;
  options.sceneUnitDeclared = reference.unitDeclared && options.coordinates.unitDeclared;
  options.recordedRepresentation = state.mHasGaussianAttributes || state.mHasSurfelAttributes
      ? QStringLiteral("gaussian") : state.mHasMesh ? QStringLiteral("mesh") : QStringLiteral("point_cloud");
  return options;
}

QList<ModelCollectionLayer> NativeViewport::modelCollectionLayers() const {
  QList<ModelCollectionLayer> result;
  if (mProcessingActive || mScene == mProcessingScene) return result;
  for (const auto &state : mSceneStates) {
    auto model = exportOptionsFor(*state);
    const bool ready = collectionSourceReady(*state);
    if (!ready && !state->mRequestedScenePath.isEmpty()) model.sourcePath = state->mRequestedScenePath;
    result.append({state->id, model, state->visible, ready, state->metadataSourceSize, state->metadataSourceModified});
  }
  return result;
}

QList<ScenePointEditSnapshot> NativeViewport::projectPointEditSnapshots() const {
  QList<ScenePointEditSnapshot> result;
  // Persistent reference objects remain separate from the active training
  // preview; do not use the latter as the source of a project edit.
  for (const auto &state : mSceneStates) {
    if (state == mProcessingScene || state->id.isEmpty() || !collectionSourceReady(*state) ||
        state->mPreviewOnlyScene || state->mHasMesh || state->mEditModel.pointCount() <= 0) continue;
    result.append({state->id, state->mScenePath, state->mEditModel.deletedBits(),
                   state->metadataSourceSize, state->metadataSourceModified});
  }
  return result;
}

void NativeViewport::markProjectPointEditsSaved(const QList<SceneObject> &objects) {
  for (const auto &object : objects) {
    const auto state = std::find_if(mSceneStates.cbegin(), mSceneStates.cend(),
        [&](const auto &s) { return s->id == object.id && s->mScenePath == object.path; });
    if (state == mSceneStates.cend() || (*state)->mEditModel.pointCount() <= 0) continue;
    auto &layer = **state;
    const auto &mask = object.savedDeletion;
    if (mask.isEmpty() ? layer.mEditModel.deletedCount() != 0 : mask != layer.mEditModel.deletedBits()) continue;
    layer.projectDeletionSource = object.path;
    layer.savedProjectDeletion = mask;
    (void)layer.mEditModel.restoreProjectDeletion(mask);
  }
  notifyEditState();
}

bool NativeViewport::canOpenModelExport() const {
  return exportableModelAvailable() || (!mProcessingActive && mScene != mProcessingScene &&
      std::any_of(mSceneStates.cbegin(), mSceneStates.cend(),
        [this](const auto &state) { return collectionSourceReady(*state); }));
}

bool NativeViewport::collectionSourceReady(const SceneState &state) const {
  // A previously loaded but now hidden/paged layer need not have resident GPU
  // geometry. The source path and its coordinate/edit snapshot must be current.
  return !state.previewLoadBusy && !state.previewLoadFailed && !state.mSelectionBusy &&
      state.mSceneCoordinates.valid && !state.mScenePath.isEmpty() && state.mScenePath==state.mRequestedScenePath;
}

bool NativeViewport::saveCroppedScene(const QString &filePath,
                                      QString *errorMessage) {
  if (!PlyPointCloudLoader::writeFiltered(
          mScene->mScenePath, filePath, mScene->mEditModel.deletedBits(), errorMessage)) {
    return false;
  }
  mScene->mEditModel.markExported();
  notifyEditState();
  return true;
}

bool NativeViewport::hasUnsavedSceneEdits() const {
  return mScene->mEditModel.hasUnsavedChanges() || hasInactiveSceneEdits();
}

bool NativeViewport::hasInactiveSceneEdits() const {
  return std::any_of(mSceneStates.cbegin(), mSceneStates.cend(), [this](const auto &state) {
    return state != mScene && state != mProcessingScene && state->mEditModel.hasUnsavedChanges();
  });
}

void NativeViewport::discardSceneEdits() {
  if (mApplyingHistory || mScene->mSelectionBusy) return;
  for (const auto &state : mSceneStates) {
    if (state == mProcessingScene || !state->mEditModel.hasUnsavedChanges()) continue;
    QScopedValueRollback<std::shared_ptr<SceneState>> scene(mScene, state);
    forgetPointEdits(state.get());
    SceneEditModel::Deletion saved;
    state->mEditModel.discardProjectChanges(&saved);
    recordDeletion(std::move(saved));
    state->refreshRetainedBounds();
    rebuildRenderedVertices();
  }
  notifyEditState();
  notifyModelInteractionState();
  update();
}

bool NativeViewport::hasEditableScene() const {
  return mScene->visible && !mProcessingActive && mScene != mProcessingScene &&
         !mScene->previewLoadBusy && !mScene->previewLoadFailed &&
         mSelectedSceneIds.size() <= 1 && !mScene->mPreviewOnlyScene && !mScene->mHasMesh && !mScene->mScenePath.isEmpty() &&
         mScene->mEditModel.pointCount() > 0;
}

bool NativeViewport::selectableModelAvailable() const {
  return !mProcessingActive && mScene != mProcessingScene &&
      !mScene->previewLoadBusy && !mScene->previewLoadFailed &&
      !mScene->emptyAfterTrim() && visibleModelAvailable();
}

bool NativeViewport::exportableModelAvailable() const {
  // Paged representations are read-only for point editing, not for export:
  // modelExportOptions identifies the complete source, never a cache proxy.
  return !mProcessingActive && mScene != mProcessingScene && exportableSource(*mScene);
}

bool NativeViewport::exportableSource(const SceneState &state) const {
  return !state.previewLoadBusy && !state.previewLoadFailed && !state.mScenePath.isEmpty() &&
      (state.mPreviewPointCount > 0 || state.mPreviewTriangleCount > 0 ||
       state.mRenderedPointCount > 0 || state.mRenderedMeshIndexCount > 0 ||
       state.mFullResolutionPointCount > 0 || state.mFullResolutionMeshTriangleCount > 0);
}

bool NativeViewport::visibleModelAvailable() const {
  return mScene->visible && ((trainingGpuPreviewForScene() && mTrainingGpuPreview.hasFrame()) ||
      (!mScene->mScenePath.isEmpty() &&
         (mScene->mPreviewPointCount > 0 || mScene->mPreviewTriangleCount > 0 ||
          mScene->mRenderedPointCount > 0 || mScene->mRenderedMeshIndexCount > 0 ||
          mScene->mFullResolutionPointCount > 0 ||
          mScene->mFullResolutionMeshTriangleCount > 0)));
}

void NativeViewport::setReferencePlaneMode(const ReferencePlaneMode mode) {
  if (mReferencePlaneMode == mode) {
    return;
  }
  mReferencePlaneMode = mode;
  emit referencePlaneModeChanged(mode);
  update();
}

double NativeViewport::referencePlaneElevation() const {
  if (mReferencePlaneMode != ReferencePlaneMode::ModelBase) return 0.0;
  if (mScene == mProcessingScene && mScene->sparseGridAnchor)
    return mScene->sparseGridAnchor->minimum.z;
  double minimum=std::numeric_limits<double>::infinity();
  const auto reference=sceneReferenceCoordinates();
  // The original source base is a stable project reference, not the bounds of
  // the currently visible display subset. Eye toggles must not move the grid.
  auto states = mScene == mProcessingScene ? QList<std::shared_ptr<SceneState>>{mScene} : mSceneStates;
  if (states.isEmpty()) states.append(mScene);
  for(const auto &state:states) {
    const auto &coordinates=state->mSceneCoordinates;if(!coordinates.valid)continue;
    const auto mapping=sceneDisplayMapping(coordinates,reference);
    for(int corner=0;corner<8;++corner)minimum=std::min(minimum,mapping.mapCoordinate({
        corner&1?coordinates.globalMaximum.x:coordinates.globalMinimum.x,
        corner&2?coordinates.globalMaximum.y:coordinates.globalMinimum.y,
        corner&4?coordinates.globalMaximum.z:coordinates.globalMinimum.z}).z);
  }
  return std::isfinite(minimum)?minimum:0.;
}

QString NativeViewport::referencePlaneDescription() const {
  if (mReferencePlaneMode == ReferencePlaneMode::WorldZero ||
      !sceneReferenceCoordinates().valid) {
    return QCoreApplication::translate("Workbench", "世界坐标 Z=0");
  }
  if (mScene == mProcessingScene && mScene->sparseGridAnchor)
    return QCoreApplication::translate("Workbench", "稀疏点云首帧基准 Z=%1")
        .arg(formatSceneCoordinate(referencePlaneElevation(), sceneReferenceCoordinates()));
  return QCoreApplication::translate("Workbench", "固定基准 Z=%1")
      .arg(formatSceneCoordinate(referencePlaneElevation(), sceneReferenceCoordinates()));
}

namespace {
bool boundsIntersectView(const QVector3D &minimum, const QVector3D &maximum,
                         const QMatrix4x4 &viewProjection) {
  bool outsideLeft = true;
  bool outsideRight = true;
  bool outsideBottom = true;
  bool outsideTop = true;
  bool outsideNear = true;
  bool outsideFar = true;
  for (int corner = 0; corner < 8; ++corner) {
    const QVector3D point((corner & 1) != 0 ? maximum.x() : minimum.x(),
                          (corner & 2) != 0 ? maximum.y() : minimum.y(),
                          (corner & 4) != 0 ? maximum.z() : minimum.z());
    const QVector4D clip = viewProjection * QVector4D(point, 1.0F);
    outsideLeft = outsideLeft && clip.x() < -clip.w();
    outsideRight = outsideRight && clip.x() > clip.w();
    outsideBottom = outsideBottom && clip.y() < -clip.w();
    outsideTop = outsideTop && clip.y() > clip.w();
    outsideNear = outsideNear && clip.z() < -clip.w();
    outsideFar = outsideFar && clip.z() > clip.w();
  }
  return !(outsideLeft || outsideRight || outsideBottom || outsideTop ||
           outsideNear || outsideFar);
}
} // namespace

bool NativeViewport::gaussianRenderingAvailable() const {
  return (mScene->mHasGaussianAttributes ||
          (trainingGpuPreviewForScene() && mTrainingGpuPreview.attached())) &&
         mGaussianShaderReady;
}

bool NativeViewport::pagedMeshAvailable() const {
  return mScene->mMeshCache.formatVersion == MeshCacheIndex::CurrentFormatVersion &&
         mScene->mMeshCache.rootNode >= 0 &&
         mScene->mMeshCache.rootNode < mScene->mMeshCache.nodes.size() &&
         mScene->mMeshCache.nodes.at(mScene->mMeshCache.rootNode).isValid();
}

bool NativeViewport::meshRenderingAvailable() const {
  return mScene->mHasMesh && mMeshShaderReady &&
         (mScene->mRenderedMeshIndexCount > 0 || pagedMeshAvailable());
}

bool NativeViewport::pointPagingSettled() const {
  if (mScene->resourceLoading ||
      mScene->mPointUploadPending || mScene->mFullResolutionPointClearPending ||
      mScene->pointReadsActive() || !mScene->mPointCacheReadsInFlight.isEmpty() ||
      !mScene->mPendingPointCachePages.isEmpty())
    return false;
  if (!mScene->mPointCache.isValid()) return true;
  return std::all_of(mScene->mDesiredPointCacheNodes.cbegin(), mScene->mDesiredPointCacheNodes.cend(),
      [this](const int nodeId) {
        return std::any_of(mScene->mFullResolutionPointGpuChunks.cbegin(),
                          mScene->mFullResolutionPointGpuChunks.cend(),
                          [nodeId](const FullResolutionGpuChunk &chunk) { return chunk.nodeId == nodeId; });
      });
}

bool NativeViewport::meshPagingSettled() const {
  if (mScene->mMeshUploadPending || mScene->mMeshTextureUploadPending) {
    return false;
  }
  if (!pagedMeshAvailable()) {
    return true;
  }
  if (!mScene->mMeshCacheReadsInFlight.isEmpty() ||
      !mScene->mPendingMeshCachePages.isEmpty()) {
    return false;
  }
  // Cached ancestors inflate the uploaded triangle count without completing
  // the visible surface. Readiness means every currently requested page is
  // resident, including exact children rather than just their fallbacks.
  return std::all_of(
      mScene->mDesiredMeshCacheNodes.cbegin(), mScene->mDesiredMeshCacheNodes.cend(),
      [this](const int nodeId) {
        return std::any_of(
            mScene->mFullResolutionMeshGpuChunks.cbegin(),
            mScene->mFullResolutionMeshGpuChunks.cend(),
            [nodeId](const FullResolutionMeshGpuChunk &chunk) {
              return chunk.nodeId == nodeId;
            });
      });
}

bool NativeViewport::infiniteGridRenderingAvailable() const {
  return mGridShaderReady;
}

bool NativeViewport::startupBaseRenderingAvailable() const {
  return mPointProgram && mPointProgram->isLinked() && mGridShaderReady &&
         mGridProgram && mGridProgram->isLinked();
}

bool NativeViewport::camerasAvailable() const {
  return !mScene->mCameraTrajectory.cameras().isEmpty();
}

qsizetype NativeViewport::cameraCount() const {
  return mScene->mCameraTrajectory.cameras().size();
}

void NativeViewport::initializeGL() {
  resetPresentationMetrics();
  initializeOpenGLFunctions();
  disconnect(mPhotoContextDestruction);
  mPhotoContextDestruction = connect(context(), &QOpenGLContext::aboutToBeDestroyed,
      this, &NativeViewport::releaseCalibratedPhotoGl, Qt::DirectConnection);
  disconnect(mLichtFeldContextDestruction);
  mLichtFeldTrainingProgram.reset();
  mLichtFeldTrainingProgramFailed = false;
  mLichtFeldContextDestruction = connect(context(), &QOpenGLContext::aboutToBeDestroyed,
      this, &NativeViewport::releaseLichtFeldTrainingProgram, Qt::DirectConnection);
  // Retain explicit diagnostic environment ceilings, but route them through
  // the same model-wide controller rather than independent per-cache pools.
  bool budgetOverrideValid = false;
  int budgetOverrideMegabytes = qEnvironmentVariableIntValue(
      "GSW_MESH_CACHE_GPU_BUDGET_MB", &budgetOverrideValid);
  if (!budgetOverrideValid) budgetOverrideMegabytes = qEnvironmentVariableIntValue(
      "GSW_POINT_CACHE_GPU_BUDGET_MB", &budgetOverrideValid);
  if (budgetOverrideValid && budgetOverrideMegabytes >= 64 && budgetOverrideMegabytes <= 131072) {
    auto policy = mResources->policy();
    policy.mode = ResourceBudgetPolicy::Mode::Manual;
    policy.gpuLimitMiB = budgetOverrideMegabytes;
    mResources->setPolicy(policy);
  }
  const QVector4D clearColor = viewportClearColor();
  glClearColor(clearColor.x(), clearColor.y(), clearColor.z(), clearColor.w());
  glDisable(GL_CULL_FACE);
  glEnable(GL_DEPTH_TEST);
  glEnable(GL_PROGRAM_POINT_SIZE);

  mPointProgram = new QOpenGLShaderProgram(this);
  const bool vertexCompiled =
      mPointProgram->addShaderFromSourceCode(QOpenGLShader::Vertex,
                                             R"GLSL(#version 330 core
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 color;
layout(location = 2) in float scanIntensityCode;
uniform bool displayScanIntensity;
uniform mat4 viewProjection;
uniform float pointSize;
out vec3 vertexColor;
void main() {
  gl_Position = viewProjection * vec4(position, 1.0);
  gl_PointSize = pointSize;
  float code = round(scanIntensityCode * 255.0);
  vertexColor = !displayScanIntensity ? color : (code < 0.5 ? vec3(0.74,0.28,0.66) : vec3((code-1.0)/254.0));
}
)GLSL");
  const bool fragmentCompiled =
      mPointProgram->addShaderFromSourceCode(QOpenGLShader::Fragment,
                                             R"GLSL(#version 330 core
in vec3 vertexColor;
uniform float selected;
uniform float pointSize;
uniform int photoDepthPass;
out vec4 fragmentColor;
void main() {
  float alpha = 1.0;
  // A one-pixel circular sprite can disappear at a pixel boundary when its
  // only fragment samples the zero-alpha edge. Preserve its requested size
  // with solid coverage; resolvable circles retain the original antialiasing.
  if (pointSize > 1.5) {
    float radialDistance = length(gl_PointCoord - vec2(0.5)) * 2.0;
    if (radialDistance > 1.0) {
      discard;
    }
    alpha = 1.0 - smoothstep(0.72, 1.0, radialDistance);
  }
  if (photoDepthPass != 0) {
    if (alpha < 0.5) discard;
    fragmentColor = vec4(photoDepthPass == 1 ? gl_FragCoord.z : -2.0, 0.0, 0.0, 1.0);
    return;
  }
  vec3 displayColor = mix(vertexColor, vec3(1.0, 0.58, 0.22),
                          selected * 0.18);
  fragmentColor = vec4(displayColor, alpha);
}
)GLSL");
  const bool pointShaderReady =
      vertexCompiled && fragmentCompiled && mPointProgram->link();
  if (!pointShaderReady) {
    mScene->mSceneLoadMessage = QCoreApplication::translate("Workbench", "OpenGL point shader failed: %1")
                            .arg(mPointProgram->log());
  }

  mMeshProgram = new QOpenGLShaderProgram(this);
  const bool meshVertexCompiled =
      mMeshProgram->addShaderFromSourceCode(QOpenGLShader::Vertex,
                                            R"GLSL(#version 330 core
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 color;
layout(location = 2) in vec3 normal;
layout(location = 3) in vec2 textureCoordinate;
layout(location = 4) in float textureWeight;
uniform mat4 viewProjection;
uniform mat4 model;
out vec3 vertexColor;
out vec3 worldPosition;
out vec3 worldNormal;
out vec2 vertexTextureCoordinate;
out float vertexTextureWeight;
void main() {
  gl_Position = viewProjection * vec4(position, 1.0);
  vertexColor = color;
  worldPosition = (model * vec4(position, 1.0)).xyz;
  worldNormal = transpose(inverse(mat3(model))) * normal;
  vertexTextureCoordinate = textureCoordinate;
  vertexTextureWeight = textureWeight;
}
)GLSL");
  const bool meshFragmentCompiled =
      mMeshProgram->addShaderFromSourceCode(QOpenGLShader::Fragment,
                                            R"GLSL(#version 330 core
in vec3 vertexColor;
in vec3 worldPosition;
in vec3 worldNormal;
in vec2 vertexTextureCoordinate;
in float vertexTextureWeight;
uniform vec3 cameraPosition;
uniform sampler2D albedoTexture;
uniform bool textureEnabled;
uniform float selected;
uniform int photoDepthPass;
out vec4 fragmentColor;
void main() {
  if (photoDepthPass != 0) {
    float side = gl_FrontFacing ? 0.0 : 2.0;
    fragmentColor = vec4(photoDepthPass == 1 ? gl_FragCoord.z + side : -2.0, 0.0, 0.0, 1.0);
    return;
  }
  vec3 normal = normalize(worldNormal);
  if (!gl_FrontFacing) {
    normal = -normal;
  }
  vec3 viewDirection = normalize(cameraPosition - worldPosition);
  vec3 keyDirection = normalize(viewDirection + vec3(0.35, 0.45, 0.55));
  float diffuse = max(dot(normal, keyDirection), 0.0);
  float rim = pow(1.0 - max(dot(normal, viewDirection), 0.0), 2.0);
  float textured = textureEnabled && vertexTextureWeight > 0.5 ? 1.0 : 0.0;
  vec3 baseColor = mix(
      vertexColor, texture(albedoTexture, vertexTextureCoordinate).rgb,
      textured);
  float directLight = mix(0.24 + 0.76 * diffuse,
                          0.82 + 0.18 * diffuse, textured);
  vec3 litColor = baseColor * directLight +
                  vec3(0.12, 0.16, 0.19) * rim;
  litColor = mix(litColor, vec3(1.0, 0.58, 0.22), selected * 0.14);
  fragmentColor = vec4(litColor, 1.0);
}
)GLSL");
  mMeshShaderReady = meshVertexCompiled && meshFragmentCompiled &&
                     mMeshProgram->link();
  if (!mMeshShaderReady && mScene->mSceneLoadMessage.isEmpty()) {
    mScene->mSceneLoadMessage = QCoreApplication::translate("Workbench", "OpenGL mesh shader failed: %1")
                            .arg(mMeshProgram->log());
  }

  mGaussianProgram = new QOpenGLShaderProgram(this);
  QFile shSource(QStringLiteral(":/shaders/evaluate_sh.glsl"));
  shSource.open(QIODevice::ReadOnly);
  const QByteArray shEvaluator = shSource.readAll();
  QFile surfelSource(QStringLiteral(":/shaders/evaluate_surfel.glsl"));
  surfelSource.open(QIODevice::ReadOnly);
  const QByteArray surfelEvaluator = surfelSource.readAll();
  mGaussianVertexBody = shEvaluator + surfelEvaluator + qualityMipProjectionGlsl() + R"GLSL(
layout(location = 0) in vec3 attributePosition;
layout(location = 1) in vec3 attributeColor;
layout(location = 2) in float attributeOpacity;
layout(location = 3) in vec3 attributeScale;
layout(location = 4) in vec4 attributeRotation;

uniform bool indexedAttributes;
uniform samplerBuffer gaussianAttributes;
uniform usamplerBuffer gaussianOrder;

uniform mat4 view;
uniform mat4 projection;
uniform vec2 viewportPixels;
uniform bool surfelRendering;
uniform bool fullMipFilter;
uniform int photoDepthPass;

out vec3 vertexColor;
out float vertexOpacity;
out vec2 gaussianCoordinate;
flat out vec3 surfelTu;
flat out vec3 surfelTv;
flat out vec3 surfelTw;
flat out vec2 surfelFilterCenter;
flat out vec3 surfelCameraDepth;
flat out float surfelDepthSide;

mat3 rotationMatrix(vec4 quaternionWxyz) {
  vec4 q = quaternionWxyz / max(length(quaternionWxyz), 1e-8);
  float w = q.x;
  float x = q.y;
  float y = q.z;
  float z = q.w;
  return mat3(
      vec3(1.0 - 2.0 * (y * y + z * z),
           2.0 * (x * y + w * z),
           2.0 * (x * z - w * y)),
      vec3(2.0 * (x * y - w * z),
           1.0 - 2.0 * (x * x + z * z),
           2.0 * (y * z + w * x)),
      vec3(2.0 * (x * z + w * y),
           2.0 * (y * z - w * x),
           1.0 - 2.0 * (x * x + y * y)));
}

void main() {
  vec3 position = attributePosition;
  vec3 color = attributeColor;
  float opacity = attributeOpacity;
  vec3 scale = attributeScale;
  vec4 rotation = attributeRotation;
  vec2 shRecord = vec2(-1.0, 0.0);
  if (indexedAttributes) {
    int base = int(texelFetch(gaussianOrder, gl_InstanceID).r) * 4;
    vec4 a = texelFetch(gaussianAttributes, base);
    vec4 b = texelFetch(gaussianAttributes, base + 1);
    vec4 c = texelFetch(gaussianAttributes, base + 2);
    vec4 d = texelFetch(gaussianAttributes, base + 3);
    position = a.xyz; opacity = a.w;
    color = b.xyz; scale = vec3(b.w, c.x, c.y);
    rotation = vec4(c.zw, d.xy);
    shRecord = d.zw;
  } else if (shDegree >= 0) {
    shRecord = texelFetch(gaussianAttributes, gl_InstanceID * 4 + 3).zw;
  }
  if (shDegree >= 0 && shRecord.x >= 0.0 && shRecord.y < 0.5)
    color = evaluateSh(int(shRecord.x), shOrthographic ? shParallelDirection : position - shCameraPosition);
  vec4 cameraCenter = view * vec4(position, 1.0);
  vec4 clipCenter = projection * cameraCenter;
  vertexColor = color;
  vertexOpacity = clamp(opacity, 0.0, 1.0);

  vec2 localCoordinate;
  if (gl_VertexID == 0) {
    localCoordinate = vec2(-3.0, -3.0);
  } else if (gl_VertexID == 1) {
    localCoordinate = vec2(3.0, -3.0);
  } else if (gl_VertexID == 2) {
    localCoordinate = vec2(-3.0, 3.0);
  } else {
    localCoordinate = vec2(3.0, 3.0);
  }
  gaussianCoordinate = localCoordinate;
  surfelTu = surfelTv = surfelTw = vec3(0.0);
  surfelFilterCenter = vec2(0.0);
  surfelCameraDepth = vec3(0.0);
  surfelDepthSide = 0.0;

  if (cameraCenter.z >= -1e-4 || clipCenter.w <= 0.0 ||
      vertexOpacity <= (1.0 / 255.0)) {
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    vertexOpacity = 0.0;
    return;
  }

  vec3 safeScale = clamp(scale, vec3(1e-8), vec3(1e6));
  mat3 worldRotation = rotationMatrix(rotation);
  if (surfelRendering) {
    vec4 cameraU = view * vec4(worldRotation[0] * safeScale.x, 0.0);
    vec4 cameraV = view * vec4(worldRotation[1] * safeScale.y, 0.0);
    if (photoDepthPass != 0) {
      vec3 toEye = shOrthographic ? vec3(0.0, 0.0, 1.0) : -cameraCenter.xyz;
      surfelDepthSide = dot(cross(cameraU.xyz, cameraV.xyz), toEye) < 0.0 ? 2.0 : 0.0;
    }
    vec4 clipU = projection * cameraU;
    vec4 clipV = projection * cameraV;
    surfelCameraDepth = -vec3(cameraU.z, cameraV.z, cameraCenter.z);
    surfelTw = vec3(clipU.w, clipV.w, clipCenter.w);
    surfelTu = 0.5 * viewportPixels.x *
        (vec3(clipU.x, clipV.x, clipCenter.x) + surfelTw);
    surfelTv = 0.5 * viewportPixels.y *
        (vec3(clipU.y, clipV.y, clipCenter.y) + surfelTw);
    vec2 center, extent;
    bool bounded = surfelBounds(surfelTu, surfelTv, surfelTw, center, extent);
    if (!bounded) {
      center = 0.5 * viewportPixels;
      extent = 0.5 * viewportPixels;
    }
    // Paper Eq. (11): low-pass filter is centred on the projected local origin,
    // which need not equal a tilted disk's projected AABB centre.
    surfelFilterCenter = 0.5 * viewportPixels * (clipCenter.xy / clipCenter.w + 1.0);
    vec2 lower = max(center - extent, vec2(0.0));
    vec2 upper = min(center + extent, viewportPixels);
    if (any(lessThanEqual(upper, lower))) {
      gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
      vertexOpacity = 0.0;
      return;
    }
    vec2 pixel = mix(lower, upper, localCoordinate / 6.0 + 0.5);
    gl_Position = vec4(2.0 * pixel / viewportPixels - 1.0,
                       clipCenter.z / clipCenter.w, 1.0);
    return;
  }
  mat3 scaleSquared = mat3(
      vec3(safeScale.x * safeScale.x, 0.0, 0.0),
      vec3(0.0, safeScale.y * safeScale.y, 0.0),
      vec3(0.0, 0.0, safeScale.z * safeScale.z));
  mat3 worldCovariance =
      worldRotation * scaleSquared * transpose(worldRotation);
  mat3 viewRotation = mat3(view);
  mat3 cameraCovariance =
      viewRotation * worldCovariance * transpose(viewRotation);

#ifdef GSW_LICHTFELD_TRAINING_FOOTPRINT
  vec3 rawCovariance = gswLichtFeldProjectCovariance(cameraCenter.xyz, cameraCovariance,
      projection, viewportPixels, shOrthographic);
  vec3 filteredCovariance = gswApplyGaussian2dFilter(rawCovariance, vertexOpacity, fullMipFilter);
  filteredCovariance = gswLichtFeldClampFootprint(filteredCovariance, vertexOpacity);
#else
  float depth = -cameraCenter.z;
  // A rolled image has off-diagonal focal terms. Dropping either row's
  // transverse component collapses the Gaussian footprint at a quarter turn.
  vec2 rowX = 0.5 * viewportPixels.x * vec2(projection[0][0], projection[1][0]);
  vec2 rowY = 0.5 * viewportPixels.y * vec2(projection[0][1], projection[1][1]);
  vec3 jacobianX;
  vec3 jacobianY;
  if (shOrthographic) {
    // Orthographic pixel coordinates are affine in camera X/Y. Dividing by
    // depth here incorrectly shrinks splats twice when the viewport zooms.
    jacobianX = vec3(rowX, 0.0);
    jacobianY = vec3(rowY, 0.0);
  } else {
    jacobianX = vec3(rowX / depth, dot(rowX, cameraCenter.xy) / (depth * depth));
    jacobianY = vec3(rowY / depth, dot(rowY, cameraCenter.xy) / (depth * depth));
  }
  vec3 filteredCovariance = gswApplyGaussian2dFilter(vec3(
      dot(jacobianX, cameraCovariance * jacobianX),
      dot(jacobianX, cameraCovariance * jacobianY),
      dot(jacobianY, cameraCovariance * jacobianY)), vertexOpacity, fullMipFilter);
#endif
  float covarianceXX = filteredCovariance.x;
  float covarianceXY = filteredCovariance.y;
  float covarianceYY = filteredCovariance.z;

  float discriminant = sqrt(max(
      0.0, (covarianceXX - covarianceYY) *
                   (covarianceXX - covarianceYY) +
               4.0 * covarianceXY * covarianceXY));
  float eigenvalueMajor =
      max(0.09, 0.5 * (covarianceXX + covarianceYY + discriminant));
  float eigenvalueMinor =
      max(0.09, 0.5 * (covarianceXX + covarianceYY - discriminant));

  vec2 majorAxis;
  if (abs(covarianceXY) > 1e-5) {
    majorAxis = normalize(vec2(covarianceXY,
                               eigenvalueMajor - covarianceXX));
  } else {
    majorAxis = covarianceXX >= covarianceYY ? vec2(1.0, 0.0)
                                               : vec2(0.0, 1.0);
  }
  vec2 minorAxis = vec2(-majorAxis.y, majorAxis.x);
  float sigmaMajor = clamp(sqrt(eigenvalueMajor), 0.3, 256.0);
  float sigmaMinor = clamp(sqrt(eigenvalueMinor), 0.3, 256.0);
  vec2 pixelOffset = majorAxis * (sigmaMajor * localCoordinate.x) +
                     minorAxis * (sigmaMinor * localCoordinate.y);
  vec2 ndcOffset = 2.0 * pixelOffset / max(viewportPixels, vec2(1.0));

  gl_Position = clipCenter;
  gl_Position.xy += ndcOffset * clipCenter.w;
}
)GLSL";
  mGaussianFragmentSource = QByteArray("#version 330 core\n") + surfelEvaluator + R"GLSL(
in vec3 vertexColor;
in float vertexOpacity;
in vec2 gaussianCoordinate;
flat in vec3 surfelTu;
flat in vec3 surfelTv;
flat in vec3 surfelTw;
flat in vec2 surfelFilterCenter;
flat in vec3 surfelCameraDepth;
flat in float surfelDepthSide;
uniform bool surfelRendering;
uniform bool shOrthographic;
uniform mat4 projection;
uniform float selected;
uniform int photoDepthPass;
uniform sampler2D photoStrongDepth;
uniform sampler2D photoWeakSeed;
uniform sampler2D photoExterior;
uniform vec2 exteriorPixel;
out vec4 fragmentColor;
float cameraDepth(float windowDepth) {
  float ndc = 2.0 * windowDepth - 1.0;
  return shOrthographic ? (projection[3][2] - ndc) / projection[2][2]
                        : projection[3][2] / (ndc + projection[2][2]);
}
void main() {
  gl_FragDepth = gl_FragCoord.z;
  if (exteriorPixel.x > 0.0 && texture(photoExterior, gl_FragCoord.xy * exteriorPixel).r > 0.5)
    discard;
  float power = -0.5 * dot(gaussianCoordinate, gaussianCoordinate);
  if (surfelRendering) {
    vec2 uv;
    float depth;
    if (!surfelIntersection(gl_FragCoord.xy, surfelTu, surfelTv, surfelTw, uv, depth)) discard;
    float fragmentDepth = surfelFragmentDepth(uv, surfelCameraDepth, projection);
    if (fragmentDepth < 0.0 || fragmentDepth > 1.0) discard;
    gl_FragDepth = fragmentDepth;
    power = surfelPower(uv, gl_FragCoord.xy, surfelFilterCenter);
  }
  float alpha = vertexOpacity * exp(power);
  if (surfelRendering) alpha = min(0.99, alpha);
  if (photoDepthPass != 0) {
    // Start with the supported core. Only fill gaps: existing strong and
    // other-model occlusion marks cannot be overridden by weak contributors.
    if (photoDepthPass >= 3) {
      if (alpha < (1.0 / 255.0)) discard;
      ivec2 pixel = ivec2(gl_FragCoord.xy);
      if (texelFetch(photoStrongDepth, pixel, 0).r != -1.0) discard;
      if (photoDepthPass == 3) {
        fragmentColor = vec4(gl_FragDepth + surfelDepthSide, 0.0, 0.0, 1.0);
      } else {
        float seed = texelFetch(photoWeakSeed, pixel, 0).r;
        float seedSide = seed >= 2.0 ? 2.0 : 0.0;
        float seedDepth = seed - seedSide;
        if (seedDepth < 0.0 || seedDepth >= 1.0 || seedSide != surfelDepthSide) discard;
        float reference = cameraDepth(seedDepth);
        float contributor = cameraDepth(gl_FragDepth);
        // Count only fragments belonging to this near, coherently oriented
        // layer. Optical thickness adds regardless of the submission order.
        if (!(reference > 0.0 && contributor > 0.0) || isinf(reference) ||
            abs(contributor - reference) > 0.008 * reference) discard;
        fragmentColor = vec4(-log(1.0 - min(alpha, 0.99)), 0.0, 0.0, 1.0);
      }
      return;
    }
    // 2DGS uses the ray/disk intersection above; 3DGS uses the projected
    // center depth as a display proxy, not a measured surface.
    if (alpha < 0.20) discard;
    fragmentColor = vec4(photoDepthPass == 1 ? gl_FragDepth + surfelDepthSide : -2.0, 0.0, 0.0, 1.0);
    return;
  }
  if (alpha < (1.0 / 255.0)) {
    discard;
  }
  vec3 displayColor = mix(vertexColor, vec3(1.0, 0.58, 0.22),
                          selected * 0.16);
  fragmentColor = vec4(displayColor * alpha, alpha);
}
)GLSL";
  const bool gaussianVertexCompiled = mGaussianProgram->addShaderFromSourceCode(
      QOpenGLShader::Vertex, QByteArray("#version 330 core\n") + mGaussianVertexBody);
  const bool gaussianFragmentCompiled = mGaussianProgram->addShaderFromSourceCode(
      QOpenGLShader::Fragment, mGaussianFragmentSource);
  mGaussianShaderReady = pointShaderReady && gaussianVertexCompiled &&
                         gaussianFragmentCompiled && mGaussianProgram->link();
  if (!mGaussianShaderReady && mScene->mSceneLoadMessage.isEmpty()) {
    mScene->mSceneLoadMessage = QCoreApplication::translate("Workbench", "OpenGL Gaussian shader failed: %1")
                            .arg(mGaussianProgram->log());
  }

  // Actual Blender overlay filtering/LOD source, adapted to camera-relative
  // analytic intersections. Reduced per-level phases preserve nearby fine
  // cells without feeding large absolute source coordinates into GLSL modulo.
  mGridProgram = new QOpenGLShaderProgram(this);
  const bool gridVertexCompiled =
      mGridProgram->addShaderFromSourceCode(QOpenGLShader::Vertex,
                                            blender_grid::vertexShader());
  const bool gridFragmentCompiled =
      mGridProgram->addShaderFromSourceCode(QOpenGLShader::Fragment,
                                            blender_grid::fragmentShader());
  mGridShaderReady =
      gridVertexCompiled && gridFragmentCompiled && mGridProgram->link();
  if (!mGridShaderReady && mScene->mSceneLoadMessage.isEmpty()) {
    mScene->mSceneLoadMessage =
        QCoreApplication::translate("Workbench", "OpenGL reference-grid shader failed: %1")
            .arg(mGridProgram->log());
  }
  if (mGridShaderReady) {
    mGridVertexArray.create();
  }

  mDepthOverlayProgram = new QOpenGLShaderProgram(this);
  const bool depthOverlayVertexCompiled =
      mDepthOverlayProgram->addShaderFromSourceCode(
          QOpenGLShader::Vertex,
          R"GLSL(#version 130
in vec3 position;
in vec4 color;
uniform mat4 viewProjection;
out vec4 vertexColor;

void main() {
  gl_Position = viewProjection * vec4(position, 1.0);
  vertexColor = color;
}
)GLSL");
  const bool depthOverlayFragmentCompiled =
      mDepthOverlayProgram->addShaderFromSourceCode(
          QOpenGLShader::Fragment,
          R"GLSL(#version 130
in vec4 vertexColor;
out vec4 fragmentColor;

void main() {
  fragmentColor = vertexColor;
}
)GLSL");
  mDepthOverlayProgram->bindAttributeLocation("position", 0);
  mDepthOverlayProgram->bindAttributeLocation("color", 1);
  mDepthOverlayShaderReady =
      depthOverlayVertexCompiled && depthOverlayFragmentCompiled &&
      mDepthOverlayProgram->link();
  if (!mDepthOverlayShaderReady && mScene->mSceneLoadMessage.isEmpty()) {
    mScene->mSceneLoadMessage = QCoreApplication::translate("Workbench", "OpenGL depth-overlay shader failed: %1")
                            .arg(mDepthOverlayProgram->log());
  }
  if (mDepthOverlayShaderReady) {
    mDepthOverlayBuffer.create();
    mDepthOverlayBuffer.setUsagePattern(QOpenGLBuffer::DynamicDraw);
    mDepthOverlayVertexArray.create();
    QOpenGLVertexArrayObject::Binder vertexArrayBinder(
        &mDepthOverlayVertexArray);
    mDepthOverlayBuffer.bind();
    mDepthOverlayProgram->bind();
    mDepthOverlayProgram->enableAttributeArray(0);
    mDepthOverlayProgram->setAttributeBuffer(
        0, GL_FLOAT, offsetof(DepthOverlayVertex, x), 3,
        sizeof(DepthOverlayVertex));
    mDepthOverlayProgram->enableAttributeArray(1);
    mDepthOverlayProgram->setAttributeBuffer(
        1, GL_FLOAT, offsetof(DepthOverlayVertex, red), 4,
        sizeof(DepthOverlayVertex));
    mDepthOverlayProgram->release();
    mDepthOverlayBuffer.release();
  }

  // Selection first uses the inexpensive model AABB as a broad phase, then
  // renders only real model primitives into a tiny offscreen mask around the
  // pointer.  Keeping this shader independent from the display shaders makes
  // the result deterministic for black points, textured meshes and selected
  // color tinting alike.
  mModelPickProgram = new QOpenGLShaderProgram(this);
  const bool modelPickVertexCompiled =
      mModelPickProgram->addShaderFromSourceCode(
          QOpenGLShader::Vertex,
          R"GLSL(#version 130
in vec3 position;
uniform mat4 viewProjection;
uniform float pointSize;
out float clipW;

void main() {
  gl_Position = viewProjection * vec4(position, 1.0);
  gl_PointSize = pointSize;
  clipW = gl_Position.w;
}
)GLSL");
  const bool modelPickFragmentCompiled =
      mModelPickProgram->addShaderFromSourceCode(
          QOpenGLShader::Fragment,
          R"GLSL(#version 130
uniform bool pointPrimitive;
in float clipW;
out vec4 fragmentColor;

void main() {
  if (pointPrimitive &&
      length(gl_PointCoord - vec2(0.5)) * 2.0 > 1.0) {
    discard;
  }
  // Smooth interpolation also yields the axial distance on triangle interiors.
  fragmentColor = vec4(1.0, clipW, 0.0, 1.0);
}
)GLSL");
  mModelPickProgram->bindAttributeLocation("position", 0);
  mModelPickShaderReady =
      modelPickVertexCompiled && modelPickFragmentCompiled &&
      mModelPickProgram->link();
  if (!mModelPickShaderReady && mScene->mSceneLoadMessage.isEmpty()) {
    mScene->mSceneLoadMessage = QCoreApplication::translate("Workbench", "OpenGL model-pick shader failed: %1")
                            .arg(mModelPickProgram->log());
  }

  mTrainingGpuPreviewCapability =
      TrainingGpuPreviewBuffer::probe(QOpenGLContext::currentContext());

  initializeSceneBuffers();

  refreshResourceBudgets();
  if (meshRenderingAvailable()) {
    emit meshRenderingAvailabilityChanged(true);
    if (mScene->mRenderMode != RenderMode::Mesh) {
      mScene->mRenderMode = RenderMode::Mesh;
      emit renderModeChanged(mScene->mRenderMode);
    }
  } else if (gaussianRenderingAvailable()) {
    emit gaussianRenderingAvailabilityChanged(true);
    if (mScene->mRenderMode != RenderMode::Gaussians) {
      mScene->mRenderMode = RenderMode::Gaussians;
      rebuildRenderedVertices();
      emit renderModeChanged(mScene->mRenderMode);
    }
  }
}

void NativeViewport::initializeSceneBuffers() {
  if (mScene->buffersInitialized) return;
  mScene->buffersInitialized = true;
  if (mGaussianShaderReady) mScene->gaussianGpu.initialize();
  mScene->sortDirectionValid = false;
  if ((mPointProgram != nullptr && mPointProgram->isLinked())) {
    mScene->mPointBuffer.create();
    mScene->mPointBuffer.setUsagePattern(QOpenGLBuffer::StaticDraw);

    mScene->mPointVertexArray.create();
    QOpenGLVertexArrayObject::Binder vertexArrayBinder(&mScene->mPointVertexArray);
    mScene->mPointBuffer.bind();
    mPointProgram->bind();
    mPointProgram->enableAttributeArray(0);
    mPointProgram->setAttributeBuffer(0, GL_FLOAT,
                                      offsetof(PointCloudVertex, x), 3,
                                      sizeof(PointCloudVertex));
    mPointProgram->enableAttributeArray(1);
    mPointProgram->setAttributeBuffer(1, GL_FLOAT,
                                      offsetof(PointCloudVertex, red), 3,
                                      sizeof(PointCloudVertex));
    mPointProgram->enableAttributeArray(2);
    mPointProgram->setAttributeBuffer(2, GL_FLOAT, offsetof(PointCloudVertex, rotationX), 1,
                                      sizeof(PointCloudVertex));
    mPointProgram->release();
    mScene->mPointBuffer.release();
  }

  if (mMeshShaderReady) {
    mScene->mMeshVertexBuffer.create();
    mScene->mMeshVertexBuffer.setUsagePattern(QOpenGLBuffer::StaticDraw);
    mScene->mMeshIndexBuffer.create();
    mScene->mMeshIndexBuffer.setUsagePattern(QOpenGLBuffer::StaticDraw);

    mScene->mMeshVertexArray.create();
    QOpenGLVertexArrayObject::Binder vertexArrayBinder(&mScene->mMeshVertexArray);
    mScene->mMeshVertexBuffer.bind();
    mMeshProgram->bind();
    mMeshProgram->enableAttributeArray(0);
    mMeshProgram->setAttributeBuffer(0, GL_FLOAT, offsetof(MeshVertex, x), 3,
                                     sizeof(MeshVertex));
    mMeshProgram->enableAttributeArray(1);
    mMeshProgram->setAttributeBuffer(1, GL_FLOAT, offsetof(MeshVertex, red), 3,
                                     sizeof(MeshVertex));
    mMeshProgram->enableAttributeArray(2);
    mMeshProgram->setAttributeBuffer(
        2, GL_FLOAT, offsetof(MeshVertex, normalX), 3, sizeof(MeshVertex));
    mMeshProgram->enableAttributeArray(3);
    mMeshProgram->setAttributeBuffer(
        3, GL_FLOAT, offsetof(MeshVertex, textureU), 2, sizeof(MeshVertex));
    mMeshProgram->enableAttributeArray(4);
    mMeshProgram->setAttributeBuffer(
        4, GL_FLOAT, offsetof(MeshVertex, textureWeight), 1,
        sizeof(MeshVertex));
    mMeshProgram->release();
    mScene->mMeshVertexBuffer.release();
  }

  if ((mPointProgram != nullptr && mPointProgram->isLinked()) && mGaussianShaderReady) {
    mScene->mGaussianVertexArray.create();
    QOpenGLVertexArrayObject::Binder vertexArrayBinder(&mScene->mGaussianVertexArray);
    mScene->mPointBuffer.bind();
    mGaussianProgram->bind();
    mGaussianProgram->enableAttributeArray(0);
    mGaussianProgram->setAttributeBuffer(0, GL_FLOAT,
                                         offsetof(PointCloudVertex, x), 3,
                                         sizeof(PointCloudVertex));
    mGaussianProgram->enableAttributeArray(1);
    mGaussianProgram->setAttributeBuffer(1, GL_FLOAT,
                                         offsetof(PointCloudVertex, red), 3,
                                         sizeof(PointCloudVertex));
    mGaussianProgram->enableAttributeArray(2);
    mGaussianProgram->setAttributeBuffer(2, GL_FLOAT,
                                         offsetof(PointCloudVertex, opacity), 1,
                                         sizeof(PointCloudVertex));
    mGaussianProgram->enableAttributeArray(3);
    mGaussianProgram->setAttributeBuffer(3, GL_FLOAT,
                                         offsetof(PointCloudVertex, scaleX), 3,
                                         sizeof(PointCloudVertex));
    mGaussianProgram->enableAttributeArray(4);
    mGaussianProgram->setAttributeBuffer(4, GL_FLOAT,
                                         offsetof(PointCloudVertex, rotationW),
                                         4, sizeof(PointCloudVertex));
    for (GLuint attribute = 0; attribute <= 4; ++attribute) {
      glVertexAttribDivisor(attribute, 1);
    }
    mGaussianProgram->release();
    mScene->mPointBuffer.release();
  }

}

void NativeViewport::resizeGL(const int width, const int height) {
  const qreal ratio = devicePixelRatioF();
  glViewport(0, 0, qRound(width * ratio), qRound(height * ratio));
  refreshViewportPresentation();
}

void NativeViewport::changeEvent(QEvent *event) {
  QOpenGLWidget::changeEvent(event);
  if (event->type() == QEvent::PaletteChange ||
      event->type() == QEvent::ApplicationPaletteChange ||
      event->type() == QEvent::StyleChange) {
    // Repaint only: never rebuild scene data or interrupt a worker/navigation.
    update();
    refreshViewportPresentation();
  } else if (event->type() == QEvent::FontChange ||
             event->type() == QEvent::ApplicationFontChange) {
    refreshViewportPresentation();
  }
}

void NativeViewport::monitorRefreshWindow() {
  QWidget *current = window();
  if (mRefreshPolicyWindow == current) return;
  if (mRefreshPolicyWindow) mRefreshPolicyWindow->removeEventFilter(this);
  mRefreshPolicyWindow = current;
  if (mRefreshPolicyWindow) mRefreshPolicyWindow->installEventFilter(this);
}

bool NativeViewport::eventFilter(QObject *watched, QEvent *event) {
  if (watched == mRefreshPolicyWindow && event->type() == QEvent::WindowDeactivate && mBlankClickPending) {
    mBlankClickPending = false;
    mPressedButtons = Qt::NoButton;
  }
  if (watched == mRefreshPolicyWindow &&
      (event->type() == QEvent::WindowStateChange || event->type() == QEvent::Hide ||
       event->type() == QEvent::Show)) {
    if (event->type() == QEvent::Hide || window()->isMinimized()) {
      mFrameRefreshTimer->stop();
      mTrainingGpuPreviewTimer->stop();
      pausePresentationMetrics();
    }
    // Observe final visibility after Qt has completed the top-level transition.
    QTimer::singleShot(0, this, [this] {
      updateFrameRefreshPolicy();
      if (isVisible() && !window()->isMinimized()) update();
    });
  }
  return QOpenGLWidget::eventFilter(watched, event);
}

void NativeViewport::showEvent(QShowEvent *event) {
  QOpenGLWidget::showEvent(event);
  monitorRefreshWindow();
  updateFrameRefreshPolicy();
  refreshViewportPresentation();
  update();
}

void NativeViewport::hideEvent(QHideEvent *event) {
  ++*mCameraPhotoEpoch;
  mWantedCameraThumbnails.clear();
  mCameraCardPress = -1;
  mFrameRefreshTimer->stop();
  mTrainingGpuPreviewTimer->stop();
  pausePresentationMetrics();
  QOpenGLWidget::hideEvent(event);
}

QJsonObject NativeViewport::renderDiagnosticMetadata() const {
  const auto vector = [](const QVector3D &v) { return QJsonArray{v.x(), v.y(), v.z()}; };
  const auto matrix = [](const QMatrix4x4 &m) {
    QJsonArray result;
    for (int index = 0; index < 16; ++index) result.append(m.constData()[index]);
    return result; // column-major, same ordering as OpenGL uniforms
  };
  QJsonArray objects;
  for (const auto &state : mSceneStates) {
    objects.append(QJsonObject{{"id", state->id}, {"path", state->mScenePath},
        {"requestedPath", state->mRequestedScenePath}, {"visible", state->visible},
        {"renderMode", int(state->mRenderMode)}, {"sourceCount", state->mSourceVertexCount},
        {"translation", vector(state->mModelTranslation)}, {"scale", vector(state->mModelScale)},
        {"rotationWxyz", QJsonArray{state->mModelRotation.scalar(), state->mModelRotation.x(),
                                    state->mModelRotation.y(), state->mModelRotation.z()}}});
  }
  const QMatrix4x4 model = modelMatrix();
  const bool ipc = trainingGpuPreviewForScene() && mTrainingGpuPreview.hasFrame();
  const QMatrix4x4 effectiveModel = model * (ipc ? trainingPreviewCoordinateTransform() : QMatrix4x4());
  return {{"logicalWidgetSize", QJsonArray{width(), height()}},
      {"activeId", mRenderDiagnosticActiveId}, {"sourceSceneId", mScene->id},
      {"objects", objects}, {"sourcePath", mScene->mScenePath},
      {"renderMode", int(mScene->mRenderMode)}, {"sourceCount", mScene->mSourceVertexCount},
      {"basePointCount", qint64(mScene->mRenderedPointCount)},
      {"fullPointCount", qint64(mScene->mFullResolutionPointCount)},
      {"uploadedFullPointCount", qint64(mScene->mUploadedFullResolutionPointCount)},
      {"pointChunks", qint64(mScene->mFullResolutionPointGpuChunks.size())},
      {"meshIndexCount", qint64(mScene->mRenderedMeshIndexCount)},
      {"drawnFullMeshTriangleCount", qint64(mScene->mDrawnFullResolutionMeshTriangleCount)},
      {"visible", mScene->visible}, {"suspended", mScene->processingGpuSuspended},
      {"deferred", mScene->resourceUploadDeferred}, {"indexedGaussians", mScene->indexedGaussians},
      {"surfelAttributes", mScene->mHasSurfelAttributes}, {"ipcPreview", ipc},
      {"modelSelected", mModelSelected}, {"editToolsLocked", mEditToolsLocked},
      {"layerDisplayTransform", matrix(mLayerDisplayTransform)}, {"modelMatrix", matrix(model)},
      {"expectedMvp", matrix(projectionMatrix() * viewMatrix() * effectiveModel)},
      {"viewMatrix", matrix(viewMatrix())}, {"projectionMatrix", matrix(projectionMatrix())},
      {"cameraTarget", vector(mTarget)}, {"cameraPosition", vector(cameraPosition())},
      {"cameraDistance", mDistance}, {"orthographic", mOrthographic},
      {"cameraAngles", QJsonArray{mYawDegrees, mPitchDegrees, mRollDegrees}},
      {"matrixEncoding", "column-major-float32"}};
}

void NativeViewport::noteRenderDiagnosticDraw(const char *name, const qint64 count) {
  if (!mRenderDiagnostics || !mRenderDiagnostics->recording()) return;
  auto meta = renderDiagnosticMetadata();
  meta.insert("drawCount", count);
  mRenderDiagnostics->note(QString::fromLatin1(name), meta);
}

void NativeViewport::paintGL() {
  if (!isVisible() || window()->isMinimized()) { updateFrameRefreshPolicy(); return; }
  mPhotoFootprint.reset();
  mFrontPhotoBounds = {};
  if (!mCapturingProcessingReferenceImage) {
    QScopedValueRollback<std::shared_ptr<SceneState>> previewScope(mScene,
        mProcessingScene ? mProcessingScene : mScene);
    QScopedValueRollback<bool> backgroundScope(mRenderingInactiveScene, false);
  applyPendingTrainingGpuPreview();
  const bool gaussianWasAvailable = gaussianRenderingAvailable();
  QString gpuPreviewError;
  const bool previewChanged =
      mProcessingPreviewVisible && !mProcessingPreviewPaused && mProcessingActive && mProcessingScene
          ? mTrainingGpuPreview.poll(&gpuPreviewError) : false;
  synchronizeGaussianRenderingAvailability(gaussianWasAvailable);
  if (!gpuPreviewError.isEmpty() &&
      gpuPreviewError != mTrainingGpuPreviewError) {
    mTrainingGpuPreviewError = gpuPreviewError;
    emit trainingGpuPreviewStateChanged(
        mTrainingGpuPreview.attached(), QCoreApplication::translate("Workbench", "GPU 共享显存"),
        gpuPreviewError);
  }
  if (previewChanged && mTrainingGpuPreview.attached()) {
    if (mProcessingScene && mTrainingGpuPreview.hasFrame()) {
      const QVector3D previewCenter = mTrainingGpuPreview.sceneCenter();
      const float previewRadius = mTrainingGpuPreview.sceneRadius();
      if (std::isfinite(previewCenter.x()) &&
          std::isfinite(previewCenter.y()) &&
          std::isfinite(previewCenter.z()) && std::isfinite(previewRadius) &&
          previewRadius > 0.0F) {
        mScene->mSceneCenter = trainingPreviewCoordinateTransform().map(previewCenter);
        mScene->mSceneRadius = std::max(previewRadius * static_cast<float>(mScene->mSceneCoordinates.displayScale), 1.0e-4F);
        rebuildCameraGeometry();
        if (!mTrainingGpuPreviewCameraFramed) {
          mTrainingGpuPreviewCameraFramed = true;
          if (mProcessingActive) {
            mScene->mModelTranslation = {};
            mScene->mModelRotation = {};
            mScene->mModelScale = QVector3D(1, 1, 1);
          }
          mProcessingHasFrame = true;
        }
        mProcessingPreviewResumePending = false;
        mProcessingPausedImage = {};
      }
    }
    mTrainingGpuPreviewError.clear();
    emit trainingGpuPreviewStateChanged(
        true, QCoreApplication::translate("Workbench", "GPU 共享显存 · 零 CPU 拷贝"),
        QCoreApplication::translate("Workbench", "迭代 %1 · %2 个高斯")
            .arg(mTrainingGpuPreview.iteration())
            .arg(mTrainingGpuPreview.pointCount()));
  } else if (previewChanged && !mTrainingGpuPreview.attached()) {
    mTrainingGpuPreviewTimer->stop();
    emit trainingGpuPreviewStateChanged(
        false, QCoreApplication::translate("Workbench", "定时快照回退"),
        QCoreApplication::translate("Workbench", "共享显存预览已结束"));
  }
  }
  if (!mCapturingProcessingReferenceImage && mProcessingPreviewVisible &&
      hasProcessingPreview() && mScene != mProcessingScene)
    setProcessingPreviewVisible(true);
  // Opt-in diagnostics retain the already-presented image before requesting
  // this separate normal frame. Never use this frame as the original failure.
  bool diagnosticFrame = false;
  if (mRenderDiagnostics && mRenderDiagnostics->pendingFrame() && !mCapturingProcessingReferenceImage) {
    mRenderDiagnosticActiveId = mScene->id;
    diagnosticFrame = mRenderDiagnostics->beginFrame(
        this, mRenderedFrameSerial + 1, renderDiagnosticMetadata());
  }
  const auto finishDiagnostic = qScopeGuard([&] {
    if (diagnosticFrame) mRenderDiagnostics->endFrame(mRenderedFrameSerial);
  });
  if (diagnosticFrame) mRenderDiagnostics->note(QStringLiteral("before-clear"));
  // Resolve the current theme at frame time so live changes also affect every
  // Gaussian path (resident, compatibility and training preview). The splats
  // continue to use unchanged premultiplied-alpha blending over this backdrop.
  const QVector4D clearColor = viewportClearColor();
  glClearColor(clearColor.x(), clearColor.y(), clearColor.z(), clearColor.w());
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  if (diagnosticFrame) mRenderDiagnostics->stage(QStringLiteral("after-clear"));
  if (!mCapturingProcessingReferenceImage) scheduleCalibratedPhoto();
  if (!mCapturingProcessingReferenceImage && mProcessingPreviewVisible &&
      mScene == mProcessingScene && !mProcessingPausedImage.isNull() &&
      (mProcessingPreviewPaused || mProcessingPreviewResumePending)) {
    QPainter painter(this);
    painter.drawImage(rect(), mProcessingPausedImage);
    painter.setRenderHint(QPainter::Antialiasing, true);
    drawOverlay(painter);
    drawTransformToolStrip(painter);
    drawAxisGizmo(painter);
    painter.end();
    if (diagnosticFrame) mRenderDiagnostics->stage(QStringLiteral("after-paused-painter"));
    ++mRenderedFrameSerial;
    updateFrameRefreshPolicy();
    return;
  }
  if (!mCapturingProcessingReferenceImage && mProcessingActive &&
      mProcessingPreviewVisible && !hasProcessingPreview() &&
      mScene->processingGpuSuspended && !mProcessingReferenceImage.isNull()) {
    QPainter painter(this);
    painter.drawImage(rect(), mProcessingReferenceImage);
    painter.setRenderHint(QPainter::Antialiasing, true);
    drawOverlay(painter);
    drawTransformToolStrip(painter);
    drawAxisGizmo(painter);
    painter.end();
    if (diagnosticFrame) mRenderDiagnostics->stage(QStringLiteral("after-reference-painter"));
    ++mRenderedFrameSerial;
    updateFrameRefreshPolicy();
    return;
  }
  const auto dpr = devicePixelRatioF();
  const QSize raster(qRound(width() * dpr), qRound(height() * dpr));
  if (!mShowCalibratedPhoto && mPhotoOverlayGpu) releaseCalibratedPhotoLayers();
  // A decoder may still hold the previous image. Its pixels must never
  // land in a newly selected camera's frame, even during continuous input.
  // On automatic follow, keep the *pair* of old verified pixels and old
  // calibration together until the replacement has finished verification.
  const bool pending = !calibratedPhotoReady() && photoUsesPlane() && mShowCalibratedPhoto &&
      mScene->visible && mCalibratedPhotoReadBusy && mRequestedPhotoIndex != mCalibratedPhotoIndex &&
      mCalibratedPhotos.contains(mRequestedPhotoIndex) && cameraPhotoContextMatches() &&
      calibratedPhotoTransformSupported() && !mCalibratedPhotoKeyUnavailable;
  const bool photoRequested = !mCapturingProcessingReferenceImage && (pending || calibratedPhotoReady());
  const auto index = pending ? mRequestedPhotoIndex : mCalibratedPhotoIndex;
  auto photo = photoRequested ? calibratedPhotoFrame(index, navigationView(), navigationProjection(), raster)
                              : std::nullopt;
  if (photo && !pending && !prepareCalibratedPhotoTexture(photo->opaqueCover)) photo.reset();
  if (photo && !photo->outline.isEmpty()) {
    const double zoom = 100. * dpr * QLineF(photo->outline[0],photo->outline[1]).length()
                        / photo->captureRaster.width();
    mPhotoFootprint = RegisteredPhotoFootprint{photo->outline, index, zoom};
  }
  // Locate already shows the selected capture. Only wait for the verified
  // pixels there, not a second artificial transition after decoding.
  const bool wire = mPhotoFootprint && (pending || (!mCameraManipulated && !(mCameraViewActive && photo->sameOpticalCenter) &&
                                                mResourceClock.elapsed() < mPhotoRevealUntilMs));
  const QMatrix4x4 view = viewMatrix();
  const QMatrix4x4 projection = projectionMatrix();
  mCollectionProjection = projection;
  const QMatrix4x4 viewProjection = projection * view;
  const QMatrix4x4 modelViewProjection = viewProjection * modelMatrix();
  const auto active = mScene;
  auto ordered = displayedSceneStates();
  // Opaque objects share depth. Draw transparent objects back-to-front at the
  // object level, using the existing per-object Gaussian renderer.
  std::stable_sort(ordered.begin(), ordered.end(), [&](const auto &left, const auto &right) {
    const bool leftTransparent = left->mRenderMode == RenderMode::Gaussians;
    const bool rightTransparent = right->mRenderMode == RenderMode::Gaussians;
    if (leftTransparent != rightTransparent) return !leftTransparent;
    const auto distance = [&](const auto &state) {
      return (sceneDisplayTransform(*state, *active).map(state->mSceneCenter + state->mModelTranslation) -
              cameraPosition()).lengthSquared();
    };
    return leftTransparent && distance(left) > distance(right);
  });
  if (diagnosticFrame) {
    QJsonArray order;
    for (const auto &state : ordered) order.append(state->id);
    mRenderDiagnostics->note(QStringLiteral("draw-order"), {{"ids", order}});
  }
  const auto withScene = [&](const auto &state, const auto &action) {
    const bool inactive = state != active;
    QScopedValueRollback<std::shared_ptr<SceneState>> sceneScope(mScene, state);
    QScopedValueRollback<bool> backgroundScope(mRenderingInactiveScene, inactive);
    QScopedValueRollback<bool> selectionScope(mModelSelected,
        !mEditToolsLocked && mSelectedSceneIds.contains(state->id) && mModelSelected);
    QScopedValueRollback<QMatrix4x4> displayScope(
        mLayerDisplayTransform, sceneDisplayTransform(*state, *active));
    QSignalBlocker signalBlocker(this);
    if (!inactive) signalBlocker.unblock();
    action();
  };
  const bool geometryPreparedForPhoto = photo && !wire &&
      (photo->fitToSurface ||
       ((mPhotoMode == PhotoMode::Surface || mPhotoMode == PhotoMode::Strict) && !photo->sameOpticalCenter));
  QList<std::shared_ptr<SceneState>> prepared;
  if (geometryPreparedForPhoto) {
    for (const auto &state : ordered)
      withScene(state, [&]{
        if (prepareSceneGeometry(view, projection)) prepared.append(state);
      });
    photo->hasDepth = renderCalibratedPhotoDepth(*photo, view, projection, prepared, raster);
    if (!photo->hasDepth) {
      photo.reset();
      mPhotoFootprint.reset();
    }
  }
  if (!mCapturingProcessingReferenceImage) {
    mCalibratedPhotoProjectionUnavailable = photoRequested && !photo;
    mPresentingLocatedPhoto = photo && fittedPhotoMode() && !photo->fitToSurface;
    if (wire) mCalibratedPhotoHasCoverage = true;
    else mCalibratedPhotoHasCoverage.reset();
  }
  const GLuint exterior = photo && !wire && mPhotoMode == PhotoMode::Registered &&
          active->mRenderMode == RenderMode::Gaussians && gaussianRenderingAvailable()
      ? photoExteriorMask(*photo, raster) : 0;
  if (photo && !wire && !mCalibratedPhotoInFront)
    drawCalibratedPhoto(*photo, raster, exterior ? PhotoPass::Bounded : PhotoPass::Regular);

  drawInfiniteGrid(viewProjection);
  if (diagnosticFrame) mRenderDiagnostics->stage(QStringLiteral("after-grid"));
  for (const auto &state : ordered) {
    withScene(state, [&]{
      const bool ready = geometryPreparedForPhoto ? prepared.contains(state)
                                                  : prepareSceneGeometry(view, projection);
      if (ready) drawPreparedSceneGeometry(view, projection, PhotoDepthPass::None, raster,
                                           mOrthographic, state == active ? exterior : 0);
      if (diagnosticFrame)
        mRenderDiagnostics->stage(QStringLiteral("after-model-%1").arg(state->id),
                                  renderDiagnosticMetadata());
    });
  }
  if (photo && !wire && mCalibratedPhotoInFront) {
    drawCalibratedPhoto(*photo, raster, exterior ? PhotoPass::Bounded : PhotoPass::Regular);
    if (!photo->wholePhoto.isEmpty() && !mCalibratedPhotoProjectionUnavailable &&
        !(mCameraViewActive && photo->sameOpticalCenter)) {
      const QRect &r = photo->wholePhoto;
      mFrontPhotoBounds = QRectF(r.x()/dpr, r.y()/dpr, r.width()/dpr, r.height()/dpr);
    }
  }

  // Selection is an annotation, never a scene-depth occluder. In particular,
  // transparent Gaussian/surfel fragments must not be rejected by a bound's
  // depth written before the model. Draw these after geometry, read-only.
  for (const auto &state : displayedSceneStates()) {
    if (!mSelectedSceneIds.contains(state->id)) continue;
    QScopedValueRollback<std::shared_ptr<SceneState>> sceneScope(mScene, state);
    QScopedValueRollback<bool> selectionScope(mModelSelected, true);
    QScopedValueRollback<QMatrix4x4> displayScope(
        mLayerDisplayTransform, sceneDisplayTransform(*state, *active));
    drawDepthAwareModelBounds(viewProjection * modelMatrix());
  }
  if (diagnosticFrame) mRenderDiagnostics->stage(QStringLiteral("after-bounds"));

  QPainter painter(this);
  painter.setRenderHint(QPainter::Antialiasing, true);
  // An intact foreground photo takes precedence over the camera cards and
  // orbit glass. Keep the surrounding navigation aids and their hit regions.
  painter.save();
  if (mPhotoFootprint && mCalibratedPhotoInFront) {
    QPainterPath outside;
    outside.addRect(rect());
    outside.addPolygon(mPhotoFootprint->photo);
    painter.setClipPath(outside);
  }
  if (!mFrontPhotoBounds.isEmpty()) {
    painter.setClipRegion(QRegion(rect()).subtracted(QRegion(mFrontPhotoBounds.toAlignedRect())));
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(themeInk(QColor(201, 209, 218), QColor(92, 102, 114)), 1.0));
    painter.drawRect(mFrontPhotoBounds.adjusted(-0.5, -0.5, 0.5, 0.5));
  }
  drawCameraTrajectory(painter, modelViewProjection);
  painter.restore();
  if (wire) {
    painter.save();
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(QColor(38, 133, 217), 2.0));
    painter.drawPolygon(mPhotoFootprint->photo);
    painter.restore();
  }
  drawSelectionGesture(painter);
  drawModelSelection(painter, modelViewProjection);
  drawModelTransformGizmo(painter);
  if (mFrontPhotoBounds.isEmpty() && (!mPhotoFootprint || mCameraViewActive || !registeredNavigationActive()))
    drawObservationTrackball(painter);

  if (!mCapturingProcessingReferenceImage) {
    drawOverlay(painter);
    drawTransformToolStrip(painter);
    drawAxisGizmo(painter);
  }
  painter.end();
  if (diagnosticFrame) mRenderDiagnostics->stage(QStringLiteral("after-painter"));
  if (!mCapturingProcessingReferenceImage) {
    ++mRenderedFrameSerial;
    if (mProcessingActive && mProcessingPreviewVisible && !hasProcessingPreview() &&
        !mScene->processingGpuSuspended && !mProcessingReferenceCaptureQueued) {
      mProcessingReferenceCaptureQueued = true;
      QTimer::singleShot(0, this, [this] {
        mProcessingReferenceCaptureQueued = false;
        prepareProcessingReferenceImage();
      });
    }
  }
  updateFrameRefreshPolicy();
}

bool NativeViewport::prepareSceneGeometry(const QMatrix4x4 &view, const QMatrix4x4 &projection) {
  if (!mScene->visible || mScene->processingGpuSuspended) return false;
  if (!admitDeferredResourceUpload()) return false;
  const bool frozenPreview = mProcessingPreviewPaused && mScene == mProcessingScene;
  if (!frozenPreview) initializeSceneBuffers();
  if (mScene->mRenderMode == RenderMode::Gaussians &&
      !frozenPreview &&
      (!trainingGpuPreviewForScene() || !mTrainingGpuPreview.hasFrame())) {
    const QVector3D forward = modelMatrix().transposed().mapVector(
        -view.row(2).toVector3D()).normalized();
    if (!mScene->sortDirectionValid ||
        (forward - mScene->sortedForward).lengthSquared() > 1.0e-8F) {
      if (mScene->indexedGaussians) {
        mScene->gaussianGpu.sort(forward);
        mScene->sortedForward = forward;
        mScene->sortDirectionValid = true;
      } else {
        rebuildRenderedVertices();
      }
    }
  }
  if (!frozenPreview) {
    mScene->gaussianGpu.upload(&mScene->gaussianRequests);
    uploadPendingPointCloud();
    uploadPendingMeshTexture();
    uploadPendingMesh();
    finishResourceUpload();
  }
  const QMatrix4x4 modelViewProjection = projection * view * modelMatrix();
  if (!frozenPreview) {
    updatePointCacheSelection(modelViewProjection);
    uploadPendingPointCachePages();
    updateMeshCacheSelection(modelViewProjection);
    uploadPendingMeshCachePages();
  }
  return true;
}

void NativeViewport::drawPreparedSceneGeometry(const QMatrix4x4 &view, const QMatrix4x4 &projection,
    const PhotoDepthPass pass, const QSize &raster, const bool orthographic, const GLuint exterior) {
  const auto modelView = view * modelMatrix();
  const auto modelViewProjection = projection * modelView;
  const float pixelRatio = pass == PhotoDepthPass::None ? float(devicePixelRatioF())
      : float(raster.height()) / std::max(height(), 1);
  if (mScene->mRenderMode == RenderMode::Mesh && meshRenderingAvailable()) {
    drawMesh(modelViewProjection, pass);
  } else if (trainingGpuPreviewForScene() && mTrainingGpuPreview.hasFrame() &&
             mScene->mRenderMode == RenderMode::Points) {
    drawTrainingPointCloud(modelViewProjection * trainingPreviewCoordinateTransform(), pass, pixelRatio);
  } else if (mScene->mRenderMode == RenderMode::Gaussians && gaussianRenderingAvailable()) {
    drawGaussianCloud(modelView *
        ((trainingGpuPreviewForScene() && mTrainingGpuPreview.hasFrame()) ? trainingPreviewCoordinateTransform() : QMatrix4x4()),
        projection, pass, raster, orthographic, exterior);
  } else {
    drawPointCloud(modelViewProjection, pass, pixelRatio);
  }
}

void NativeViewport::applyPendingTrainingGpuPreview() {
  if (mTrainingGpuPreviewStopPending) {
    mTrainingGpuPreviewStopPending = false;
    const bool gaussianWasAvailable = gaussianRenderingAvailable();
    const bool wasAttached = mTrainingGpuPreview.attached();
    mTrainingGpuPreview.release();
    synchronizeGaussianRenderingAvailability(gaussianWasAvailable);
    mTrainingGpuPreviewTimer->stop();
    mTrainingGpuPreviewCameraFramed = false;
    if (wasAttached) {
      emit trainingGpuPreviewStateChanged(
          false, QCoreApplication::translate("Workbench", "定时快照回退"),
          QCoreApplication::translate("Workbench", "训练任务已停止"));
    }
  }
  if (!mPendingTrainingGpuPreviewDescriptor.has_value()) {
    return;
  }
  if (mPendingTrainingGpuPreviewDescriptor->state == TrainingGpuPreviewState::Ready &&
      (mProcessingPreviewPaused || !mProcessingPreviewVisible || !isVisible() || window()->isMinimized())) return;
  const TrainingGpuPreviewDescriptor descriptor =
      *mPendingTrainingGpuPreviewDescriptor;
  mPendingTrainingGpuPreviewDescriptor.reset();
  if (descriptor.state != TrainingGpuPreviewState::Ready) {
    const bool gaussianWasAvailable = gaussianRenderingAvailable();
    const bool wasAttached = mTrainingGpuPreview.attached();
    mTrainingGpuPreview.release();
    synchronizeGaussianRenderingAvailability(gaussianWasAvailable);
    mTrainingGpuPreviewTimer->stop();
    mTrainingGpuPreviewCameraFramed = false;
    const QString detail =
        descriptor.state == TrainingGpuPreviewState::Failed
            ? descriptor.error
            : QCoreApplication::translate("Workbench", "训练共享显存发布器已关闭");
    if (wasAttached || descriptor.state == TrainingGpuPreviewState::Failed) {
      emit trainingGpuPreviewStateChanged(
          false, QCoreApplication::translate("Workbench", "定时快照回退"), detail);
    }
    return;
  }

  QString error;
  const bool gaussianWasAvailable = gaussianRenderingAvailable();
  if (!mTrainingGpuPreview.attach(descriptor, &error)) {
    synchronizeGaussianRenderingAvailability(gaussianWasAvailable);
    mTrainingGpuPreviewTimer->stop();
    mTrainingGpuPreviewError = error;
    emit trainingGpuPreviewStateChanged(
        false, QCoreApplication::translate("Workbench", "定时快照回退"), error);
    return;
  }
  synchronizeGaussianRenderingAvailability(gaussianWasAvailable);
  mTrainingGpuPreviewError.clear();
  mTrainingGpuPreviewCameraFramed = false;
  if (mScene->mRenderMode != RenderMode::Gaussians) {
    mScene->mRenderMode = RenderMode::Gaussians;
    emit renderModeChanged(mScene->mRenderMode);
  }
  emit trainingGpuPreviewStateChanged(
      true, QCoreApplication::translate("Workbench", "GPU 共享显存 · 零 CPU 拷贝"),
      QCoreApplication::translate("Workbench", "已连接 %1，等待首帧").arg(descriptor.device));
}

void NativeViewport::reloadCameraTrajectory(const QString &scenePath,
                                            const bool clearExisting) {
  const int generation = ++mScene->mCameraTrajectoryGeneration;
  if (clearExisting || scenePath.isEmpty()) {
    mScene->mCameraTrajectory = {};
    ++mScene->mPublishedCameraTrajectoryRevision;
    rebuildCameraGeometry();
    emit cameraTrajectoryChanged(0, 0, false, QString(), QString());
  }
  if (scenePath.isEmpty()) {
    return;
  }

  auto *watcher = new QFutureWatcher<CameraTrajectory>(this);
  connect(watcher, &QFutureWatcher<CameraTrajectory>::finished, this,
          [this, watcher, scenePath, generation , weakScene = std::weak_ptr<SceneState>(mScene)]() {
            const auto targetScene = weakScene.lock();
            if (!targetScene) { watcher->deleteLater(); return; }
            const bool foreground = targetScene == mScene;
            QScopedValueRollback<std::shared_ptr<SceneState>> sceneScope(mScene, targetScene);
            QScopedValueRollback<bool> backgroundScope(mRenderingInactiveScene, !foreground);
            QSignalBlocker sceneSignals(this);
            if (foreground) sceneSignals.unblock();
            CameraTrajectory trajectory = watcher->result();
            watcher->deleteLater();
            if (generation != mScene->mCameraTrajectoryGeneration ||
                scenePath != mScene->mRequestedScenePath) {
              return;
            }
            mScene->mCameraTrajectory = std::move(trajectory);
            ++mScene->mPublishedCameraTrajectoryRevision;
            rebuildCameraGeometry();
            emit cameraTrajectoryChanged(
                cameraCount(), mScene->mCameraTrajectory.invalidCameraCount(),
                mScene->mCameraGeometry.decimated, mScene->mCameraTrajectory.sourcePath(),
                mScene->mCameraTrajectory.error());
            update();
          });
  watcher->setFuture(QtConcurrent::run(
      [scenePath]() { return CameraTrajectory::loadForScene(scenePath); }));
}

void NativeViewport::rebuildCameraGeometry() {
  if (mScene->mOrbitRigRevision != mScene->mPublishedCameraTrajectoryRevision) {
    // COLMAP world axes are arbitrary. Sum poses in trajectory order, not
    // in a hash-table order that changes as asynchronous images arrive.
    const auto &poses = mScene->mCameraTrajectory.cameras();
    QVector3D up;
    for (const auto &pose : poses) up -= pose.imageDown;
    mScene->mOrbitRigUp = up.length() > .1F * float(poses.size())
        ? up.normalized() : QVector3D(0,0,1);
    mScene->mOrbitRigRevision = mScene->mPublishedCameraTrajectoryRevision;
  }
  mScene->mCameraGeometry = mScene->mCameraTrajectory.geometry(mScene->mSceneRadius,mScene->mSceneCoordinates);
}

void NativeViewport::refreshActiveSceneMetadata() {
  const auto scene=mScene;
  const QString path=scene->mScenePath;
  if(path.isEmpty())return;
  const int generation=++scene->mMetadataGeneration;
  const int sourceGeneration=scene->mSceneGeneration;
  ++scene->mCameraTrajectoryGeneration; // stale asynchronous camera reads cannot win this refresh.
  using Result=std::pair<SceneCoordinateMetadata,CameraTrajectory>;
  auto *watcher=new QFutureWatcher<Result>(this);
  connect(watcher,&QFutureWatcher<Result>::finished,this,[this,watcher,path,generation,sourceGeneration,weak=std::weak_ptr<SceneState>(scene)] {
    const auto target=weak.lock();auto result=watcher->result();watcher->deleteLater();
    if(!target || target->mMetadataGeneration!=generation || target->mSceneGeneration!=sourceGeneration || target->mScenePath!=path)return;
    const bool foreground=target==mScene;
    QScopedValueRollback<std::shared_ptr<SceneState>> scope(mScene,target);
    auto &coordinates=target->mSceneCoordinates;
    coordinates.unit=result.first.unit;coordinates.unitDeclared=result.first.unitDeclared;
    coordinates.coordinateReferenceSystem=result.first.coordinateReferenceSystem;
    coordinates.metersPerCoordinate=result.first.metersPerCoordinate;coordinates.scaleStatus=result.first.scaleStatus;
    coordinates.sourceUnit=result.first.sourceUnit;coordinates.dataIdentity=result.first.dataIdentity;
    coordinates.provenance=result.first.provenance;coordinates.validationError=result.first.validationError;
    coordinates.unitConflict = result.first.unitConflict;
    target->mCameraTrajectory=std::move(result.second);
    ++target->mPublishedCameraTrajectoryRevision;
    rebuildCameraGeometry();
    // Bounds/rebasing, per-object TRS, edits, selection and the worker are
    // deliberately untouched. Both model and cameras share this same layer.
    if(foreground)publishActiveSceneState();
    update();
  });
  watcher->setFuture(QtConcurrent::run([path,usesDouble=scene->mSceneCoordinates.sourceUsesFloat64,
      sourceSize=scene->metadataSourceSize,sourceModified=scene->metadataSourceModified,
      sourceHash=scene->mSceneCoordinates.provenance.value(QStringLiteral("ply_sha256")).toString()] {
    const QFileInfo current(path);
    if((sourceSize>=0&&sourceSize!=current.size()) ||
        (sourceModified>=0&&sourceModified!=current.lastModified().toMSecsSinceEpoch())) {
      SceneCoordinateMetadata rejected;rejected.validationError=QStringLiteral("camera_scale_model_changed_reload_required");
      return Result{rejected,{}};
    }
    QStringList header;QFile file(path);
    if(file.open(QIODevice::ReadOnly))while(!file.atEnd()&&file.pos()<1024*1024) {
      const auto line=file.readLine(65537).trimmed();
      if(line=="end_header")break;
      if(line.startsWith("comment "))header.append(QString::fromUtf8(line.mid(8)));
      else if(line.startsWith("obj_info "))header.append(QString::fromUtf8(line.mid(9)));
    }
    auto metadata=parsePlyCoordinateMetadata(header,path,usesDouble);
    if(!sourceHash.isEmpty() && !metadata.provenance.isEmpty() &&
        metadata.provenance.value(QStringLiteral("ply_sha256")).toString()!=sourceHash) {
      metadata={};metadata.validationError=QStringLiteral("camera_scale_model_changed_reload_required");
      return Result{metadata,{}};
    }
    return Result{metadata,CameraTrajectory::loadForScene(path)};
  }));
}

QMatrix4x4 NativeViewport::trainingPreviewCoordinateTransform() const {
  QMatrix4x4 result;
  const auto &coordinates = mScene->mSceneCoordinates;
  result.scale(static_cast<float>(coordinates.displayScale));
  result.translate(QVector3D(coordinates.displayShift.x, coordinates.displayShift.y, coordinates.displayShift.z));
  return result;
}

void NativeViewport::startSceneLoad(const QString &scenePath, const bool continuous,
                                    const bool preserveView, const bool forcePaged,
                                    std::shared_ptr<ResourceReservation> reservation) {
  if (mScene == mProcessingScene && mProcessingPreviewPaused) {
    setPreviewScene(scenePath, mScene->requestedPreviewCount, mScene->requestedPreviewIntegrity);
    mScene->previewLoadBusy = false;
    mScene->resourceLoading = false;
    return;
  }
  mScene->resourceLoading = true;
  const int generation = mScene->mSceneGeneration;
  if (!context() || !context()->isValid()) {
    // Load only after the viewport can identify its actual graphics device.
    // Requests made while constructing the main window retain their identity.
    QTimer::singleShot(50, this, [this, scenePath, continuous, preserveView, forcePaged,
                                reservation, generation,
                                weakScene = std::weak_ptr<SceneState>(mScene)]() {
      const auto target = weakScene.lock();
      if (!target || target->mSceneGeneration != generation ||
          target->mRequestedScenePath != scenePath) return;
      const bool foreground = target == mScene;
      QScopedValueRollback<std::shared_ptr<SceneState>> scope(mScene, target);
      QScopedValueRollback<bool> background(mRenderingInactiveScene, !foreground);
      startSceneLoad(scenePath, continuous, preserveView, forcePaged, reservation);
    });
    return;
  }
  refreshResourceBudgets();
  if (!reservation) reservation = mResources->createReservation();
  mScene->pointEditPreviewUnavailable = false;
  mScene->mSceneLoadMessage = QCoreApplication::translate("Workbench", "正在读取 PLY 场景...");
  emit sceneLoadStarted(scenePath);

  auto *watcher = new QFutureWatcher<PointCloudData>(this);
  connect(watcher, &QFutureWatcher<PointCloudData>::finished, this,
          [this, watcher, scenePath, generation, continuous, preserveView, reservation,
           weakScene = std::weak_ptr<SceneState>(mScene)]() {
            const auto targetScene = weakScene.lock();
            if (!targetScene) { watcher->deleteLater(); return; }
            const bool foreground = targetScene == mScene;
            QScopedValueRollback<std::shared_ptr<SceneState>> sceneScope(mScene, targetScene);
            QScopedValueRollback<bool> backgroundScope(mRenderingInactiveScene, !foreground);
            QSignalBlocker sceneSignals(this);
            if (foreground) sceneSignals.unblock();
            PointCloudData data = watcher->result();
            watcher->deleteLater();
            // File attributes and the hash-verified Mip contract commit as one
            // snapshot below; stale path/generation results cannot replace it.
            if (scenePath != mScene->mRequestedScenePath ||
                generation != mScene->mSceneGeneration) {
              return;
            }
            mScene->resourceLoading = false;
            if (!foreground) QTimer::singleShot(0, this, [this] {
              // Report only collection metadata after restoring the active
              // state. sceneCoordinatesChanged also reapplies saved TRS, so
              // emitting it here could interrupt an in-progress user edit.
              notifyEditState();
              emit sceneCoordinateRelationshipChanged();
              update();
            });
            mScene->resourceResidentRamPeakBytes = data.residentRamPeakBytes;
            mScene->resourceResidentGpuBytes = data.residentGpuBytes;
            mScene->resourceResidentStorageSupported = data.residentStorageSupported;
            if (continuous) {
              mScene->previewLoadBusy = false;
              const auto queued = mScene->queuedPreviewPath;
              const auto count = mScene->queuedPreviewCount;
              const auto integrity = mScene->queuedPreviewIntegrity;
              mScene->queuedPreviewPath.clear();
              if (!queued.isEmpty()) QTimer::singleShot(0, this, [this, weakScene, queued, count, integrity, generation]() {
                const auto scene = weakScene.lock();
                if (!scene || scene->mSceneGeneration != generation) return;
                if (scene == mProcessingScene) {
                  setPreviewScene(queued, count, integrity);
                  return;
                }
                // Save As and a subsequent Open can rebind the same persistent
                // object to two different working files while the first load is
                // still in flight. It is not a training observation: dispatch
                // the latest queued file on the retained object, not the preview.
                if (!mSceneStates.contains(scene) || queued == scene->mRequestedScenePath) return;
                const bool active = scene == mScene;
                QSignalBlocker backgroundSignals(this);
                if (active) backgroundSignals.unblock();
                QScopedValueRollback<std::shared_ptr<SceneState>> scope(mScene, scene);
                QScopedValueRollback<bool> background(mRenderingInactiveScene, !active);
                loadContinuousScene(queued, count, integrity);
              });
            }
            if (!data.isValid()) {
              mScene->resourceRetryAfterMs = mResourceClock.elapsed() + 10000;
              mScene->resourceNeedsReload = data.resourceLimited;
              mScene->previewLoadFailed = continuous;
              mScene->mSceneLoadMessage = data.resourceLimited
                  ? QCoreApplication::translate("Workbench", "Insufficient memory for the mesh preview and texture.")
                  : data.error;
              emit sceneLoadFailed(scenePath, mScene->mSceneLoadMessage);
              notifyEditState();
              notifyModelInteractionState();
              update();
              return;
            }
            const auto savedCrop = targetScene->projectDeletionSource == scenePath
                ? targetScene->savedProjectDeletion : QBitArray();
            if ((data.previewOnly && data.appliedPagedDeletion!=savedCrop) ||
                (!savedCrop.isEmpty() && (data.hasMesh() || (!data.previewOnly && data.sourcePositions.size()!=savedCrop.size())))) {
              // An out-of-core/undersized representation cannot apply source
              // indices. Do not silently display the uncropped original.
              mScene->previewLoadFailed = true;
              mScene->pointEditPreviewUnavailable = true;
              mScene->resourceNeedsReload = data.previewOnly;
              mScene->resourceRetryAfterMs = mResourceClock.elapsed() + 10000;
              mScene->mSceneLoadMessage = QCoreApplication::translate(
                  "Workbench", "当前预览无法应用已保存的删点，将保留工程中的删点记录。");
              emit sceneLoadFailed(scenePath, mScene->mSceneLoadMessage);
              notifyEditState();
              notifyModelInteractionState();
              update();
              return;
            }
            const auto oldCoordinates = mScene->mSceneCoordinates;
            const auto oldTarget = mTarget;
            const auto oldDistance = mDistance;
            const bool keepCamera = preserveView || (continuous && (mProcessingHasFrame ||
                (mScene->mSceneCoordinates.valid && visibleModelAvailable())));
            mScene->resourceNeedsReload = false;
            mScene->resourceForcePagedRetry = false;
            mScene->resourceLoadReservation = reservation;
            mScene->resourceUploadDeferred = false;
             // Progressive task snapshots share one presentation stream. A
             // different persistent source must not inherit its old cadence.
             if (!mRenderingInactiveScene && targetScene != mProcessingScene &&
                 mScene->mScenePath != scenePath)
               resetPresentationMetrics();
             mScene->mScenePath = scenePath;
            mScene->metadataSourceSize=QFileInfo(scenePath).size();
            mScene->metadataSourceModified=QFileInfo(scenePath).lastModified().toMSecsSinceEpoch();
            if (continuous) {
              if (targetScene == mProcessingScene) {
                mScene->sourceTranslation = {};
                mScene->mModelRotation = {};
                mScene->mModelScale = QVector3D(1, 1, 1);
              }
              mScene->gaussianGpu.clear();
              mScene->indexedGaussians = false;
              mScene->sortDirectionValid = false;
              mScene->mGaussianCount = mScene->requestedPreviewCount > 0 ? mScene->requestedPreviewCount : data.sourceVertexCount;
              reloadCameraTrajectory(scenePath, false);
            }
            mScene->mSceneCoordinates = data.coordinates;
            mScene->mModelTranslation = mScene->sourceTranslation *
                static_cast<float>(data.coordinates.displayScale);
            mScene->mSceneCenter = data.center();
            if (!mRenderingInactiveScene && !keepCamera) mTarget = mScene->mSceneCenter;
            mScene->mSceneRadius = data.radius();
            rebuildCameraGeometry();
            const bool loadedHasMesh = data.hasMesh();
            mScene->mPreviewPointCount = data.previewPointCount();
            if (!continuous || targetScene != mProcessingScene || loadedHasMesh || data.hasGaussianAttributes) {
              mScene->sparseGridAnchor.reset();
            } else if (!mScene->sparseGridAnchor && data.coordinates.valid && mScene->mPreviewPointCount > 0) {
              // Pin only the preview grid. Point bounds, geometry, clipping and
              // camera navigation still use the current observation. Store both
              // the in-plane origin and base in source coordinates for rebasing.
              mScene->sparseGridAnchor = SceneState::SparseGridAnchor{
                  data.coordinates.globalFromLocal(QVector3D()), data.coordinates.globalMinimum};
            }
            mScene->mSourceVertexCount = data.sourceVertexCount;
            mScene->mSourceFaceCount = data.sourceFaceCount;
            mScene->mPreviewTriangleCount = data.meshCache.isValid()
                                        ? static_cast<qsizetype>(
                                              std::min<qint64>(
                                                  data.meshCache
                                                      .renderableTriangleCount,
                                                  std::numeric_limits<
                                                      qsizetype>::max()))
                                        : data.meshIndices.size() / 3;
            mScene->mRenderedMeshIndexCount = data.meshIndices.size();
            mScene->mSourcePositions = std::move(data.sourcePositions);
            mScene->mPreviewVertices = std::move(data.vertices);
            mScene->mSphericalHarmonics = std::move(data.sphericalHarmonics);
            mScene->mPreviewOnlyScene = data.previewOnly;
            mScene->mPointCache = std::move(data.pointCache);
            mScene->mMeshCache = std::move(data.meshCache);
            mScene->mMeshTexturePath = std::move(data.meshTexturePath);
            mScene->mMeshTextureError = std::move(data.meshTextureError);
            mScene->mPendingMeshTexture = std::move(data.meshTextureImage);
            mScene->mMeshHasTextureCoordinates =
                data.meshHasTextureCoordinates ||
                mScene->mMeshCache.hasTextureCoordinates;
            mScene->mMeshTextureUploadPending =
                mScene->mMeshHasTextureCoordinates && !mScene->mPendingMeshTexture.isNull();
            mScene->mMeshTextureClearPending = true;
            mScene->mMeshTextureReady = false;
            if (!mScene->mMeshTextureError.isEmpty()) {
              qWarning().noquote()
                  << QStringLiteral("[mesh-texture] %1")
                         .arg(mScene->mMeshTextureError);
            }
            mScene->mDesiredPointCacheNodes.clear();
            mScene->mPointCacheReadsInFlight.clear();
            ++mScene->mPointCacheReadEpoch;
            mScene->mPointCacheFailedNodes.clear();
            mScene->mPendingPointCachePages.clear();
            mScene->resourcePointPageReservations.clear();
            mScene->mFullResolutionPointCount =
                mScene->mPointCache.isValid() ? mScene->mPreviewPointCount : 0;
            mScene->mUploadedFullResolutionPointCount = 0;
            mScene->mFullResolutionPointClearPending = true;
            mScene->mDesiredMeshCacheNodes.clear();
            mScene->mMeshCacheReadsInFlight.clear();
            mScene->mMeshCacheFailedNodes.clear();
            mScene->mPendingMeshCachePages.clear();
            mScene->resourceMeshPageReservations.clear();
            mScene->mFullResolutionMeshTriangleCount =
                pagedMeshAvailable()
                    ? static_cast<qsizetype>(std::min<qint64>(
                          mScene->mMeshCache.renderableTriangleCount,
                          std::numeric_limits<qsizetype>::max()))
                    : 0;
            mScene->mUploadedFullResolutionMeshTriangleCount = 0;
            mScene->mFullResolutionMeshClearPending = true;
            mScene->mPendingMeshVertices = std::move(data.meshVertices);
            mScene->mPendingMeshIndices = std::move(data.meshIndices);
            mScene->mMeshUploadPending = true;
            mScene->mHasMesh = loadedHasMesh;
            forgetPointEdits(mScene.get());
            mScene->mEditModel.reset(
                mScene->mHasMesh || mScene->mPreviewOnlyScene ? 0 : mScene->mSourcePositions.size());
            if (!savedCrop.isEmpty()) {
              SceneEditModel::Deletion saved;
              if (mScene->mEditModel.restoreProjectDeletion(savedCrop, &saved))
                recordDeletion(std::move(saved));
            }
            mScene->refreshRetainedBounds();
            const bool wasAvailable = gaussianRenderingAvailable();
            // The out-of-core cache intentionally stores only exact XYZ/RGB
            // centers. Do not expose Gaussian mode until scale, rotation, and
            // opacity also have a paged representation.
            mScene->mHasGaussianAttributes =
                data.hasGaussianAttributes && !mScene->mPreviewOnlyScene;
            mScene->mHasSurfelAttributes =
                data.hasSurfelAttributes && mScene->mHasGaussianAttributes;
            mScene->mQualityMip = std::move(data.qualityMip);
            const bool isAvailable = gaussianRenderingAvailable();
            if (isAvailable != wasAvailable) {
              emit gaussianRenderingAvailabilityChanged(isAvailable);
            }
            const RenderMode loadedMode =
                mScene->mHasMesh && mMeshShaderReady
                    ? RenderMode::Mesh
                    : isAvailable ? RenderMode::Gaussians : RenderMode::Points;
            if (mScene->mRenderMode != loadedMode) {
              mScene->mRenderMode = loadedMode;
              emit renderModeChanged(mScene->mRenderMode);
            }
            mScene->mSceneLoadMessage.clear();
            if (!mRenderingInactiveScene) {
              if (!keepCamera) {
                resetCamera();
                // A hidden active layer can finish before the layers used to fit
                // the view. Finish that initial fit once, only if still untouched.
                const auto pending = [this] {
                  return std::any_of(mSceneStates.cbegin(), mSceneStates.cend(),
                      [](const auto &layer) { return layer->visible && layer->resourceLoading; });
                };
                if (!continuous && !mScene->visible && pending()) {
                  auto done = std::make_shared<QMetaObject::Connection>();
                  *done = connect(this, &NativeViewport::sceneCoordinateRelationshipChanged, this,
                      [this, done, pending, weakScene, generation, epoch = mSelectionRequestEpoch,
                       count = mSceneStates.size(), target = mTarget, distance = mDistance,
                       angles = viewOrbitAngles(), fov = mPerspectiveFovDegrees] {
                        const bool untouched = mScene == weakScene.lock() && !mScene->visible &&
                            mSceneStates.size() == count && mAxisView == NavigationAxis::None &&
                            mScene->mSceneGeneration == generation && mSelectionRequestEpoch == epoch &&
                            !mProcessingActive && !mCameraViewActive && !mOrthographic && !mOrbitLens &&
                            !mNavigationInteractionActive && !mObservationDragActive && !mModelDragActive &&
                            !mViewSnapTimer->isActive() && mTarget == target && mDistance == distance &&
                            viewOrbitAngles() == angles && mPerspectiveFovDegrees == fov;
                        if (untouched && pending()) return;
                        disconnect(*done);
                        if (untouched && std::all_of(mSceneStates.cbegin(), mSceneStates.cend(),
                                [this](const auto &layer) { return !layer->visible || collectionSourceReady(*layer); }))
                          resetCamera();
                      });
                }
              } else if (oldCoordinates.valid && data.coordinates.valid) {
                mTarget = data.coordinates.localFromGlobal(oldCoordinates.globalFromLocal(oldTarget));
                mDistance = oldDistance * static_cast<float>(data.coordinates.displayScale / oldCoordinates.displayScale);
              }
            }
            if (continuous && targetScene == mProcessingScene) {
              mProcessingHasFrame = true;
              mProcessingPreviewResumePending = false;
              mProcessingPausedImage = {};
              QTimer::singleShot(0, this, [this, weakScene, generation] {
                const auto scene = weakScene.lock();
                if (!scene || scene != mProcessingScene || scene->mSceneGeneration != generation) return;
                if (mProcessingPreviewVisible) setProcessingPreviewVisible(true);
                else emit processingPreviewChanged();
              });
            }
            rebuildRenderedVertices();
            deferHiddenResourceUpload();
            updateFrameRefreshPolicy();
            notifyEditState();
            notifyModelInteractionState();
            emit meshRenderingAvailabilityChanged(meshRenderingAvailable());
            if (targetScene == mProcessingScene && mProcessingPreviewVisible && !foreground)
              sceneSignals.unblock();
            emit sceneLoaded(data.sourceVertexCount, mScene->mPreviewPointCount,
                             data.sourceFaceCount, mScene->mPreviewTriangleCount);
            emit sceneCoordinatesChanged();
            if(!mScene->mSceneCoordinates.provenance.isEmpty() &&
                !mScene->mSceneCoordinates.provenance.value(QStringLiteral("native_hash_verified")).toBool())
              refreshActiveSceneMetadata();
            updateManagedResourceUsage();
            emit resourceBudgetStatusChanged();
          });
  const auto observation = continuous ? mScene->requestedPreviewIntegrity : ObservationFileIntegrity{};
  const auto pointDeletion=mScene->projectDeletionSource==scenePath?mScene->savedProjectDeletion:QBitArray{};
  watcher->setFuture(QtConcurrent::run(
      [scenePath, reservation, forcePaged, observation,pointDeletion]() {
        try {
          auto data = PlyPointCloudLoader::load(scenePath,
            PlyPointCloudLoader::DefaultMaximumPreviewPoints,
            PlyPointCloudLoader::DefaultMaximumEditablePoints,
            PlyPointCloudLoader::DefaultMaximumResidentMeshVertices,
            PlyPointCloudLoader::DefaultMaximumResidentMeshFaces,
            PlyPointCloudLoader::DefaultMaximumResidentMeshBytes,
            LoaderResourcePolicy{reservation, forcePaged, observation,pointDeletion});
          data.resourceLimited = !data.isValid() && reservation->admissionWasRefused();
          return data;
        } catch (const std::bad_alloc &) {
          PointCloudData result;
          result.resourceLimited = true;
          result.error = QCoreApplication::translate("Workbench", "Insufficient memory for the mesh preview and texture.");
          return result;
        }
      }));
}

void NativeViewport::startSelection(const ScreenSelectionRequest &request,
                                    const SelectionOperation operation) {
  if (mEditToolsLocked || mScene->mSelectionBusy || !hasEditableScene()) {
    return;
  }

  mScene->mSelectionBusy = true;
  emit selectionBusyChanged(true);
  notifyEditState();
  update();

  const int generation = mScene->mSceneGeneration;
  const QVector<PointPosition> positions = mScene->mSourcePositions;
  const QBitArray deleted = mScene->mEditModel.deletedBits();
  const QMatrix4x4 viewProjection = viewProjectionMatrix() * modelMatrix();
  const QSize viewportSize = size();
  ScreenSelectionRequest selection = request;
  selection.visibleOnly = mVisibleOnlySelection;

  auto *watcher = new QFutureWatcher<QVector<quint32>>(this);
  connect(watcher, &QFutureWatcher<QVector<quint32>>::finished, this,
          [this, watcher, generation, operation, epoch = mSelectionRequestEpoch,
           weakScene = std::weak_ptr<SceneState>(mScene)]() {
            const auto targetScene = weakScene.lock();
            if (!targetScene) { watcher->deleteLater(); return; }
            const bool foreground = targetScene == mScene;
            QScopedValueRollback<std::shared_ptr<SceneState>> sceneScope(mScene, targetScene);
            QScopedValueRollback<bool> backgroundScope(mRenderingInactiveScene, !foreground);
            QSignalBlocker sceneSignals(this);
            if (foreground) sceneSignals.unblock();
            const QVector<quint32> matches = watcher->result();
            watcher->deleteLater();
            if (generation != mScene->mSceneGeneration) {
              return;
            }
            mScene->mSelectionBusy = false;
            if (epoch == mSelectionRequestEpoch && !mEditToolsLocked && mScene->visible)
              mScene->mEditModel.applySelection(matches, operation);
            rebuildRenderedVertices();
            notifyEditState();
            emit selectionBusyChanged(false);
            update();
          });
  watcher->setFuture(QtConcurrent::run(
      [positions, deleted, viewProjection, viewportSize, selection]() {
        return selectSourcePoints(positions, deleted, viewProjection,
                                  viewportSize, selection);
      }));
}

void NativeViewport::finishSelectionGesture(
    const Qt::KeyboardModifiers modifiers) {
  if (!mSelectionGestureActive) {
    return;
  }
  mSelectionGestureActive = false;

  QRectF rectangle(mSelectionStart, mSelectionCurrent);
  rectangle = rectangle.normalized();
  QPolygonF path = mSelectionPath;
  mSelectionPath.clear();

  if (mMode == InteractionMode::Rectangle && rectangle.width() < 3.0 &&
      rectangle.height() < 3.0) {
    rectangle = QRectF(mSelectionCurrent - QPointF(4.0, 4.0), QSizeF(8.0, 8.0));
  }
  if (mMode == InteractionMode::Lasso && path.size() < 3) {
    update();
    return;
  }

  ScreenSelectionRequest request;
  if (mMode == InteractionMode::Rectangle) {
    request.shape = ScreenSelectionShape::Rectangle;
    request.rectangle = rectangle;
  } else if (mMode == InteractionMode::Lasso) {
    request.shape = ScreenSelectionShape::Lasso;
    request.path = path;
  } else if (mMode == InteractionMode::Brush) {
    request.shape = ScreenSelectionShape::Brush;
    request.path = path;
    request.brushRadius = mBrushRadius;
  } else {
    update();
    return;
  }

  SelectionOperation operation = SelectionOperation::Replace;
  if (modifiers.testFlag(Qt::ShiftModifier)) {
    operation = SelectionOperation::Add;
  } else if (modifiers.testFlag(Qt::AltModifier)) {
    operation = SelectionOperation::Subtract;
  }
  startSelection(request, operation);
}

void NativeViewport::rebuildRenderedVertices() {
  mScene->mPendingVertices.clear();
  mScene->mPendingVertices.reserve(mScene->mPreviewVertices.size());
  const QBitArray &selected = mScene->mEditModel.selectedBits();
  const QBitArray &deleted = mScene->mEditModel.deletedBits();
  for (const PointCloudVertex &sourceVertex : mScene->mPreviewVertices) {
    const qsizetype sourceIndex =
        static_cast<qsizetype>(sourceVertex.sourceIndex);
    if (sourceIndex >= deleted.size() || deleted.testBit(sourceIndex)) {
      continue;
    }
    PointCloudVertex renderedVertex = sourceVertex;
    if (selected.testBit(sourceIndex)) {
      renderedVertex.red = 1.0F;
      renderedVertex.green = 0.72F;
      renderedVertex.blue = 0.16F;
      renderedVertex.opacity = std::max(renderedVertex.opacity, 0.85F);
    }
    mScene->mPendingVertices.append(renderedVertex);
  }
  mScene->mRenderedPointCount = mScene->mPendingVertices.size();
  mScene->indexedGaussians = false;
  if (mScene->mRenderMode == RenderMode::Gaussians && gaussianRenderingAvailable()) {
    QVector3D forward = -viewMatrix().row(2).toVector3D();
    bool invertible = false;
    const QMatrix4x4 model = modelMatrix();
    (void)model.inverted(&invertible);
    if (invertible) {
      forward = model.transposed().mapVector(forward).normalized();
    }
    mScene->sortedForward = forward;
    mScene->sortDirectionValid = true;
    mScene->indexedGaussians = mScene->gaussianGpu.supports(mScene->mRenderedPointCount) &&
        !qEnvironmentVariableIsSet("GSW_DISABLE_INDEXED_GAUSSIANS");
    if (mScene->indexedGaussians) {
      mScene->gaussianGpu.setVertices(mScene->mPendingVertices, mScene->mSphericalHarmonics, selected);
      mScene->gaussianGpu.sort(forward);
    } else {
      mScene->depthSorter.sort(mScene->mPendingVertices, forward);
      if (mScene->gaussianGpu.supports(mScene->mRenderedPointCount))
        mScene->gaussianGpu.setVertices(mScene->mPendingVertices, mScene->mSphericalHarmonics, selected);
      else
        mScene->gaussianGpu.clear();
    }
  } else {
    mScene->gaussianGpu.clear();
  }
  // Surface picking (including double-click recentering of inactive layers)
  // still uses the point VAO. Refresh it on edits/load, never on camera motion.
  mScene->mPointUploadPending = true;
  updateFrameRefreshPolicy();
}

bool NativeViewport::hasPendingFrameUploads() const {
  const bool pointUploadAvailable = mPointProgram && mPointProgram->isLinked();
  const bool meshUploadAvailable = mMeshProgram && mMeshProgram->isLinked();
  const auto needsRefresh = [pointUploadAvailable, meshUploadAvailable](const auto &scene) {
    return scene->visible && !scene->resourceUploadDeferred && ((pointUploadAvailable && scene->mPointUploadPending) ||
        (meshUploadAvailable && scene->mMeshUploadPending) ||
        scene->mFullResolutionPointClearPending || scene->mFullResolutionMeshClearPending ||
        scene->mMeshTextureClearPending || (meshUploadAvailable && scene->mMeshTextureUploadPending) ||
        (pointUploadAvailable && !scene->mPendingPointCachePages.isEmpty()) ||
        (meshUploadAvailable && !scene->mPendingMeshCachePages.isEmpty()));
  };
  return needsRefresh(mScene) || std::any_of(mSceneStates.cbegin(), mSceneStates.cend(), needsRefresh);
}

bool NativeViewport::frameTimingBurstActive() const {
  return (mShowFrameRate && presentationCanBeSampled()) ||
      hasPendingFrameUploads() || mPressedButtons != Qt::NoButton ||
      mModelDragActive || mSelectionGestureActive || mObservationDragActive || mViewSnapTimer->isActive() ||
      (mProcessingActive && mProcessingPreviewVisible && !mProcessingPreviewPaused);
}

bool NativeViewport::presentationCanBeSampled() const {
  if (!isVisible() || !window() || window()->isMinimized() ||
      (mProcessingPreviewVisible &&
       (mProcessingPreviewPaused || mProcessingPreviewResumePending))) return false;
  if (mProcessingActive && mProcessingPreviewVisible && !hasProcessingPreview() &&
      mScene->processingGpuSuspended && !mProcessingReferenceImage.isNull()) return false;
  const auto hasGeometry = [](const auto &scene) {
    return scene->visible && (scene->mRenderedPointCount > 0 ||
        scene->mFullResolutionPointCount > 0 || scene->mRenderedMeshIndexCount > 0 ||
        scene->mFullResolutionMeshTriangleCount > 0);
  };
  if (hasGeometry(mScene)) return true;
  if (mScene == mProcessingScene)
    return trainingGpuPreviewForScene() && mTrainingGpuPreview.hasFrame();
  return std::any_of(mSceneStates.cbegin(), mSceneStates.cend(), hasGeometry);
}

bool NativeViewport::liveFrameRefreshAllowed() const {
  return mShowFrameRate && !mFrameRefreshTimer->isActive() &&
      !mTrainingGpuPreviewTimer->isActive() && presentationCanBeSampled();
}

void NativeViewport::pausePresentationMetrics() {
  if (mLiveFrameRefreshTimer) mLiveFrameRefreshTimer->stop();
  if (mPresentationIdleTimer) mPresentationIdleTimer->stop();
  mFrameRateCounter.pause();
  mPresentationIdle = true;
  mPresentationWaiting = false;
  refreshViewportPresentation();
  emit viewportPresentationChanged();
}

void NativeViewport::resetPresentationMetrics() {
  mFrameRateCounter = {};
  pausePresentationMetrics();
}

void NativeViewport::setShowFrameRate(const bool visible) {
  if (mShowFrameRate == visible) return;
  mShowFrameRate = visible;
  if (!visible) {
    mLiveFrameRefreshTimer->stop();
  } else if (liveFrameRefreshAllowed()) {
    // A settled on-demand viewport has no swap to restart the live loop.
    update();
  }
  refreshViewportPresentation();
  emit viewportPresentationChanged();
}

QString NativeViewport::frameRatePresentationText(const bool includeInterval) const {
  if (mProcessingPreviewVisible && mProcessingPreviewPaused)
    return QCoreApplication::translate("Workbench", "预览已暂停");
  if (!mShowFrameRate) return {};
  if (!isVisible() || (window() && window()->isMinimized()))
    return QCoreApplication::translate("Workbench", "空闲");
  if (mPresentationWaiting || (mProcessingPreviewVisible && mProcessingPreviewResumePending))
    return QCoreApplication::translate("Workbench", "等待新画面…");
  if (mPresentationIdle)
    return presentationCanBeSampled()
        ? QCoreApplication::translate("Workbench", "等待新画面…")
        : QCoreApplication::translate("Workbench", "空闲");
  if (!mFrameRateCounter.hasFreshInterval())
    return QCoreApplication::translate("Workbench", "帧率统计中…");
  const QString fps = QString::number(mFrameRateCounter.framesPerSecond(), 'f', 2);
  return includeInterval
      ? QCoreApplication::translate("Workbench", "%1 FPS (%2 ms)")
            .arg(fps, QString::number(mFrameRateCounter.averageFrameMilliseconds(), 'f', 2))
      : QCoreApplication::translate("Workbench", "%1 FPS").arg(fps);
}

QString NativeViewport::viewportPerformanceText() const {
  return frameRatePresentationText(true);
}

QString NativeViewport::viewportStatusText() const {
  const auto withPerformance = [this](const QString &mode) {
    const QString performance = viewportPerformanceText();
    return performance.isEmpty() ? mode : mode + QStringLiteral(" · ") + performance;
  };
  if (mReconstructionReviewOnly)
    return withPerformance(QCoreApplication::translate("Workbench", "重建质检（只读）"));
  if (!mProcessingPreviewVisible && visibleSceneObjectCount() == 0 && sceneObjectCount() > 0)
    return withPerformance(QCoreApplication::translate("Workbench", "模型已隐藏"));
  if (!visibleModelAvailable() && !mTrainingGpuPreview.attached() && mScene->mScenePath.isEmpty())
    return QCoreApplication::translate("Workbench", "未载入场景");
  const QString mode = mProcessingPreviewVisible && hasProcessingPreview()
      ? QCoreApplication::translate("Workbench", "任务预览")
      : mScene->mRenderMode == RenderMode::Mesh && meshRenderingAvailable()
          ? QCoreApplication::translate("Workbench", "网格预览")
          : mScene->mRenderMode == RenderMode::Gaussians && gaussianRenderingAvailable()
              ? QCoreApplication::translate("Workbench", "高斯预览")
              : QCoreApplication::translate("Workbench", "点预览");
  return withPerformance(mode);
}

QString NativeViewport::viewportDetailsText() const {
  QStringList rows{viewportStatusText(), QString()};
  if (!mEditToolsLocked && mModelSelected && selectableModelAvailable())
    rows << selectionHintText() << QString();
  rows << QCoreApplication::translate("Workbench", "网格模式：%1").arg(
      mViewportGridSettings.spacingMode == ViewportGridSettings::SpacingMode::Fixed
          ? QCoreApplication::translate("Workbench", "固定间距")
          : QCoreApplication::translate("Workbench", "自动（随缩放）"));
  if (mViewportGridSettings.spacingMode == ViewportGridSettings::SpacingMode::Fixed) {
    rows << QCoreApplication::translate("Workbench", "主网格间距：%1").arg(formatReferenceLength(mViewportGridSettings.majorSpacing));
    rows << QCoreApplication::translate("Workbench", "细网格间距：%1")
        .arg(formatReferenceLength(mViewportGridSettings.majorSpacing / mViewportGridSettings.subdivisions));
  } else if (const auto steps = displayGridSteps(mViewportGridSettings)) {
    const double worldPerPixel = (mOrthographic ? 2.0 : 2.0 * mDistance) /
        std::max(1e-12, static_cast<double>(std::abs(navigationProjection()(1, 1)))) /
        std::max(1.0, height() * devicePixelRatioF());
    const double resolution = worldPerPixel * 4.0 / mViewportGridSettings.density;
    int level = 7;
    for (int i = 6; i >= 0; --i) if (resolution < (*steps)[i]) level = i;
    rows << QCoreApplication::translate("Workbench", "自动主网格间距（中心参考）：%1")
        .arg(formatViewportDistance((*steps)[std::min(level + 2, 7)]));
  }
  if (!displayGridSteps(mViewportGridSettings))
    rows << QCoreApplication::translate("Workbench", "当前间距超出视口显示范围，请调整网格间距。");
  rows << QCoreApplication::translate("Workbench", "视点到观察中心的距离：%1").arg(formatViewportDistance(mDistance));
  rows << QCoreApplication::translate("Workbench", "基准面：%1").arg(referencePlaneDescription());
  rows << QCoreApplication::translate("Workbench", "场景单位：%1").arg(sceneLengthUnitDescription(sceneReferenceCoordinates()));
  if (mScene->mRenderMode == RenderMode::Gaussians && gaussianRenderingAvailable())
    rows << QCoreApplication::translate("Workbench", "球谐阶数：%1").arg(effectiveShDegree());
  if (mShowFrameRate && mFrameRateCounter.sampleCount() > 0) {
    rows << QString();
    rows << QCoreApplication::translate("Workbench", "最近测得帧率：%1 FPS")
        .arg(mFrameRateCounter.framesPerSecond(), 0, 'f', 2);
    rows << QCoreApplication::translate("Workbench", "平均帧间隔：%1 ms")
        .arg(mFrameRateCounter.averageFrameMilliseconds(), 0, 'f', 2);
  }
  rows << QString() << QCoreApplication::translate("Workbench", "网格和基准面仅用于显示参考，不代表重建精度。");
  if (mShowFrameRate)
    rows << QCoreApplication::translate("Workbench", "帧率只统计新绘制并完成显示的视口帧，不代表训练速度。")
         << QCoreApplication::translate("Workbench", "括号内为呈现帧的平均间隔，不是 GPU 执行时间或显示器刷新率。");
  return rows.join(QLatin1Char('\n'));
}

double NativeViewport::referenceCoordinateToLocalLength() const {
  const double unitScale = sourceToSceneUnitScale();
  const double display = mScene->mSceneCoordinates.valid ? mScene->mSceneCoordinates.displayScale : 1.0;
  return std::isfinite(unitScale) && unitScale > 0.0 && std::isfinite(display) && display > 0.0
      ? display / unitScale : 1.0;
}

std::optional<std::array<float, 8>> NativeViewport::displayGridSteps(const ViewportGridSettings &settings) const {
  static_assert(blender_grid::StepCount == 8);
  if (!settings.isValid()) return std::nullopt;
  const double localPerCoordinate = referenceCoordinateToLocalLength();
  if (!std::isfinite(localPerCoordinate) || localPerCoordinate <= 0.0) return std::nullopt;
  const auto asStep = [](double logValue) -> std::optional<float> {
    const double value = std::pow(10.0, logValue);
    if (!std::isfinite(value) || value < std::numeric_limits<float>::min() ||
        value > static_cast<double>(std::numeric_limits<float>::max()) / 8.0) return std::nullopt;
    const float narrowed = static_cast<float>(value);
    return std::isnormal(narrowed) && narrowed > 0.0F ? std::optional<float>(narrowed) : std::nullopt;
  };
  if (settings.spacingMode == ViewportGridSettings::SpacingMode::Fixed) {
    const double majorLog = std::log10(settings.majorSpacing) + std::log10(localPerCoordinate);
    const auto major = asStep(majorLog);
    const auto minor = asStep(majorLog - std::log10(settings.subdivisions));
    if (!major || !minor) return std::nullopt;
    std::array<float, 8> result;
    // Fixed mode uses only these two levels. Padding repeats the last valid
    // level, as in Blender's unit-table path; it is not an overflowing hierarchy.
    result.fill(*major);
    result[0] = *minor;
    return result;
  }
  const double worldPerPixel = (mOrthographic ? 2.0 : 2.0 * mDistance) /
      std::max(1e-12, static_cast<double>(std::abs(navigationProjection()(1, 1)))) /
      std::max(1.0, height() * devicePixelRatioF());
  if (!std::isfinite(worldPerPixel) || worldPerPixel <= 0.0) return std::nullopt;
  double unitLog = std::log10(localPerCoordinate);
  // A metre is a unit-table base only when a physical scale was declared.
  // Unknown/arbitrary coordinates use their own u base, never implicit metres.
  if (const auto metres = sceneMetresPerCoordinate(sceneReferenceCoordinates())) unitLog -= std::log10(*metres);
  const double level = std::floor(std::log10(worldPerPixel * 4.0 / settings.density) - unitLog) - 2.0;
  const auto first = asStep(unitLog + level);
  if (!first) return std::nullopt;
  const auto steps = blender_grid::subdivisionSteps(*first, 10);
  if (!steps || std::any_of(steps->begin(), steps->end(), [](float step) {
        return step > std::numeric_limits<float>::max() / 8.0F;
      })) return std::nullopt;
  return steps;
}

bool NativeViewport::validateViewportGridSettingsForDisplay(
    const ViewportGridSettings &settings, QString *error) const {
  if (!settings.isValid()) {
    if (error) *error = QCoreApplication::translate("Workbench", "视口网格设置无效。");
    return false;
  }
  if (settings.spacingMode == ViewportGridSettings::SpacingMode::Fixed && settings.gridVisible &&
      mScene->mSceneCoordinates.valid && !displayGridSteps(settings)) {
    if (error) *error = QCoreApplication::translate("Workbench", "当前间距超出视口显示范围，请调整网格间距。");
    return false;
  }
  return true;
}

bool NativeViewport::setViewportGridSettings(const ViewportGridSettings &settings, QString *error) {
  if (!settings.isValid()) {
    if (error) *error = QCoreApplication::translate("Workbench", "视口网格设置无效。");
    return false;
  }
  // Replay valid project preferences even if the current GPU coordinate range
  // cannot draw their periodic grid. Never leak the previous project's display
  // settings into a reopened project; drawInfiniteGrid omits unsafe levels and
  // details expose the limitation. Explicit UI Apply uses the display preflight.
  const bool changed = settings.toJson() != mViewportGridSettings.toJson();
  mViewportGridSettings = settings;
  refreshViewportPresentation();
  emit viewportPresentationChanged();
  if (changed) update();
  return true;
}

QString NativeViewport::formatReferenceLength(const double value) const {
  const auto coordinates = sceneReferenceCoordinates();
  const auto metres = sceneMetresPerCoordinate(coordinates);
  QString symbol = QStringLiteral("u");
  double shown = value;
  if (mViewportGridSettings.displayUnit == ViewportGridSettings::DisplayUnit::Scene) {
    if (metres && coordinates.unit != SceneLengthUnit::Unknown) {
      const double nominal = coordinates.unit == SceneLengthUnit::Millimetres ? 0.001 :
          coordinates.unit == SceneLengthUnit::Centimetres ? 0.01 : 1.0;
      if (std::abs(*metres / nominal - 1.0) < 1e-10) symbol = sceneLengthUnitSymbol(coordinates.unit);
    }
  } else if (metres) {
    double target = 1.0;
    if (mViewportGridSettings.displayUnit == ViewportGridSettings::DisplayUnit::Millimetres) { target = 0.001; symbol = QStringLiteral("mm"); }
    else if (mViewportGridSettings.displayUnit == ViewportGridSettings::DisplayUnit::Centimetres) { target = 0.01; symbol = QStringLiteral("cm"); }
    else symbol = QStringLiteral("m");
    if (value != 0.0) {
      int a = 0, b = 0, c = 0;
      const double mantissa = std::frexp(value, &a) * std::frexp(*metres, &b) / std::frexp(target, &c);
      shown = std::ldexp(mantissa, a + b - c);
      if (!std::isfinite(shown) || shown == 0.0)
        return QCoreApplication::translate("Workbench", "超出显示范围");
    }
  }
  return QStringLiteral("%1 %2").arg(QString::number(shown, 'g', 7), symbol);
}

void NativeViewport::refreshViewportPresentation() {
  if (!mViewportStatusLabel || !mViewportDetailsButton) return;
  const int scale = qApp->property("gswUiScalePercent").toInt();
  const auto fontHeight = QFontMetricsF(font()).height();
  const auto hud = viewportHudLayout(size(), fontHeight);
  const int margin = hud.compact ? 3 : AppTheme::scaled(10, scale);
  const int buttonEdge = hud.compact ? 32 : std::max(32, AppTheme::scaled(28, scale));
  const int iconEdge = AppTheme::scaled(17, scale);
  if (mViewportStatusLabel->font() != font()) mViewportStatusLabel->setFont(font());
  const auto colors = viewportColors();
  if (mPresentationInk != colors.muted) {
    mPresentationInk = colors.muted;
    mViewportStatusLabel->setStyleSheet(QStringLiteral(
        "QLabel#viewportStatusLabel{background:transparent;color:%1;border:0;padding:0;}")
        .arg(colors.muted.name(QColor::HexRgb)));
    QPalette ink = palette();
    for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
      ink.setColor(role, colors.muted);
    mViewportDetailsButton->setIcon(workbenchIcon(WorkbenchIconId::Info, ink));
    mViewportDetailsButton->setStyleSheet(QStringLiteral(
        "QToolButton#viewportDetailsButton{background:transparent;border:0;padding:0;}"
        "QToolButton#viewportDetailsButton:hover{background:%1;border-radius:4px;}")
        .arg(lightViewport() ? QStringLiteral("rgba(0,0,0,18)") : QStringLiteral("rgba(255,255,255,24)")));
  }
  mViewportDetailsButton->setIconSize(QSize(iconEdge, iconEdge));
  const QRect buttonRect(margin, std::max(0, height() - margin - buttonEdge), buttonEdge, buttonEdge);
  if (mViewportDetailsButton->geometry() != buttonRect) mViewportDetailsButton->setGeometry(buttonRect);
  const QFontMetrics metrics(mViewportStatusLabel->font());
  const int gap = hud.compact ? 4 : AppTheme::scaled(5, scale);
  const int labelX = std::min(width(), buttonRect.right() + 1 + gap);
  const int labelHeight = std::min(height(), metrics.height() + 4);
  const int labelY = std::clamp(buttonRect.center().y() - labelHeight / 2, 0, height() - labelHeight);
  int labelRight = width() - margin;
  // The direction controls are top-right. Their horizontal footprint is
  // only reserved when their vertical band overlaps this bottom status row.
  // The bounds don't depend on camera orientation; no view calculation is needed.
  const auto nav = navigationGizmoLayout(QMatrix4x4{}, size(), fontHeight);
  for (const auto &part : {nav.rotateBounds, nav.projectionLabel, nav.zoomButton,
                           nav.panButton, nav.cameraButton, nav.projectionButton}) {
    if (part.bottom() > labelY && part.top() < labelY + labelHeight)
      labelRight = std::min(labelRight, static_cast<int>(std::floor(part.left())) - gap);
  }
  const int available = std::max(0, labelRight - labelX);
  const QString full = viewportStatusText();
  QString shown = full;
  if (metrics.horizontalAdvance(shown) > available) {
    const QString performance = viewportPerformanceText();
    if (!performance.isEmpty()) {
      shown = performance;
      if (metrics.horizontalAdvance(shown) > available) {
        shown = frameRatePresentationText(false);
        if (shown != performance && metrics.horizontalAdvance(shown) > available)
          shown.clear(); // Keep the details button instead of drawing an incomplete FPS value.
      }
    }
  }
  shown = metrics.elidedText(shown, Qt::ElideRight, available);
  if (mViewportStatusLabel->text() != shown) mViewportStatusLabel->setText(shown);
  if (mViewportStatusLabel->accessibleName() != full) mViewportStatusLabel->setAccessibleName(full);
  const QRect labelRect(labelX, labelY, available, labelHeight);
  if (mViewportStatusLabel->geometry() != labelRect) mViewportStatusLabel->setGeometry(labelRect);
}

void NativeViewport::updateFrameRefreshPolicy() {
  // The optimizer has priority while a task is running. This changes actual
  // drawing cadence only; FrameRateCounter still counts completed frames.
  mFrameRefreshTimer->setInterval(mProcessingActive ? kProcessingRefreshIntervalMs : 0);
  // Only a live worker mapping requires polling. Resident scenes and snapshots
  // are event-driven, including async completion and navigation update() calls.
  const bool exposed = isVisible() && window() && !window()->isMinimized();
  const bool pollTraining = exposed && mProcessingActive && mProcessingPreviewVisible &&
      !mProcessingPreviewPaused && (mPendingTrainingGpuPreviewDescriptor.has_value() ||
                                   mTrainingGpuPreview.attached());
  if (pollTraining && !mTrainingGpuPreviewTimer->isActive()) mTrainingGpuPreviewTimer->start();
  else if (!pollTraining && mTrainingGpuPreviewTimer->isActive()) mTrainingGpuPreviewTimer->stop();
  // Pending clears need a working GL widget. Leave them queued until Qt
  // supplies a context. showEvent and paintGL re-evaluate this policy.
  const bool shouldRefreshContinuously =
      exposed && isValid() && !(mProcessingPreviewPaused && mProcessingPreviewVisible) &&
      hasPendingFrameUploads();
  if (shouldRefreshContinuously && !mFrameRefreshTimer->isActive()) {
    mFrameRefreshTimer->start();
  } else if (!shouldRefreshContinuously && mFrameRefreshTimer->isActive()) {
    mFrameRefreshTimer->stop();
  }
  if (mLiveFrameRefreshTimer->isActive() && !liveFrameRefreshAllowed())
    mLiveFrameRefreshTimer->stop();
}

void NativeViewport::notifyEditState() {
  emit editStateChanged(mScene->mEditModel.selectedCount(), mScene->mEditModel.deletedCount(),
                        canReplayEdit(mEditCursor - 1), canReplayEdit(mEditCursor),
                        hasEditableScene(), hasUnsavedSceneEdits());
}

bool NativeViewport::canReplayEdit(qsizetype index) const {
  if (index < 0 || index >= mEditHistory.size() || mProcessingActive ||
      mScene == mProcessingScene || mApplyingHistory || mScene->mSelectionBusy) return false;
  const auto &command = mEditHistory.at(index);
  const auto ready = [](const auto &state) {
    return state && state->visible && !state->mSelectionBusy && !state->resourceLoading &&
           !state->previewLoadBusy && !state->previewLoadFailed &&
           state->mScenePath == state->mRequestedScenePath;
  };
  if (command.deletion.count()) {
    const auto state = command.layer.lock();
    return ready(state) && mSceneStates.contains(state) && state->mEditModel.pointCount() > 0;
  }
  return !command.before.isEmpty() &&
      std::all_of(command.before.cbegin(), command.before.cend(), [&](const auto &object) {
        return std::any_of(mSceneStates.cbegin(), mSceneStates.cend(), [&](const auto &state) {
          return state->id == object.id && state->mScenePath == object.path && ready(state);
        });
      });
}

QList<NativeViewport::EditSummary> NativeViewport::editHistory() const {
  QList<EditSummary> result;
  result.reserve(mEditHistory.size());
  for (const auto &command : mEditHistory) {
    const bool available = canReplayEdit(result.size());
    result.append(command.summary);
    result.last().available = available;
  }
  return result;
}

QString NativeViewport::editObjectLabel(const QString &id, const QString &path) const {
  const auto name = QFileInfo(path).fileName();
  for (const auto &other : mSceneStates) {
    if (other->id != id && QFileInfo(other->mScenePath).fileName() == name)
      return name + QStringLiteral(" [") + id.left(8) + QLatin1Char(']');
  }
  return name;
}

void NativeViewport::removeEdit(qsizetype index) {
  mEditHistory.removeAt(index);
  if (index < mEditCursor) --mEditCursor;
}

void NativeViewport::forgetPointEdits(const SceneState *layer) {
  for (auto i = mEditHistory.size(); i > 0; --i) {
    const auto &command = mEditHistory.at(i - 1);
    if (command.deletion.count() && command.layer.lock().get() == layer)
      removeEdit(i - 1);
  }
}

void NativeViewport::resetModelTransformHistory() {
  // Replacing a collection or applying external TRS invalidates transform
  // snapshots, but retained objects still own their previous point deltas.
  for (auto i = mEditHistory.size(); i > 0; --i)
    if (!mEditHistory.at(i - 1).deletion.count()) removeEdit(i - 1);
}

void NativeViewport::recordEdit(EditCommand command) {
  constexpr qsizetype capacity = 64;
  if (command.deletion.fromProject()) {
    // Async loads can finish after an edit in another layer. Restored masks
    // belong before live operations and must not cut off an existing redo.
    if (mEditHistory.size() >= capacity) return;
    const auto layerIndex = mSceneStates.indexOf(command.layer.lock());
    qsizetype at = 0;
    while (at < mEditCursor && mEditHistory.at(at).deletion.fromProject() &&
           mSceneStates.indexOf(mEditHistory.at(at).layer.lock()) < layerIndex)
      ++at;
    mEditHistory.insert(at, std::move(command));
    ++mEditCursor;
    return;
  }
  mEditHistory.resize(mEditCursor);
  if (command.deletion.count()) {
    // Keep the original per-layer point-edit limit. Retire a prefix, never
    // a hole in the middle of the timeline that a later jump could cross.
    const auto layer = command.layer.lock();
    qsizetype retained = 1;
    for (auto i = mEditCursor; i > 0; --i) {
      const auto &previous = mEditHistory.at(i - 1);
      if (previous.deletion.count() && previous.layer.lock() == layer &&
          ++retained > SceneEditModel::MaximumHistoryEntries) {
        mEditHistory.remove(0, i);
        break;
      }
    }
  }
  mEditHistory.append(std::move(command));
  if (mEditHistory.size() > capacity) mEditHistory.removeFirst();
  mEditCursor = mEditHistory.size();
}

void NativeViewport::recordDeletion(SceneEditModel::Deletion deletion) {
  if (!deletion.count() || mScene == mProcessingScene) return;
  EditCommand command;
  command.summary = {deletion.fromProject() ? EditKind::SavedDeletion : EditKind::DeletePoints,
                     {editObjectLabel(mScene->id, mScene->mScenePath)}, deletion.count()};
  command.layer = mScene;
  command.deletion = std::move(deletion);
  recordEdit(std::move(command));
}

void NativeViewport::commitModelTransform(InteractionMode operation) {
  const auto after = selectedTransforms();
  if (mApplyingHistory || after.isEmpty() || after.size() != mTransformDragBefore.size()) return;
  bool changed = false;
  for (qsizetype i = 0; i < after.size(); ++i) {
    const auto &before = mTransformDragBefore.at(i);
    const auto &next = after.at(i);
    const ModelTransform transform{next.translation, next.rotation, next.scale};
    if (!transform.isValid()) {
      applySceneTransforms(mTransformDragBefore, false);
      return;
    }
    changed |= !sameSceneTransform(before.translation, before.rotation, before.scale,
                                   next.translation, next.rotation, next.scale);
  }
  if (!changed) {
    // An ignored preview must not survive in the export snapshot.
    applySceneTransforms(mTransformDragBefore, false);
    return;
  }
  EditCommand command;
  command.summary.kind = operation == InteractionMode::Move ? EditKind::Move :
                         operation == InteractionMode::Rotate ? EditKind::Rotate : EditKind::Scale;
  for (const auto &object : after)
    command.summary.models.append(editObjectLabel(object.id, object.path));
  command.before = mTransformDragBefore;
  command.after = after;
  recordEdit(std::move(command));
  applySceneTransforms(after, true);
  notifyEditState();
  notifyModelInteractionState();
}

QList<SceneObject> NativeViewport::selectedTransforms() const {
  QList<SceneObject> result;
  for (const auto &state : mSceneStates) {
    if (!state->visible || !mSelectedSceneIds.contains(state->id)) continue;
    result.append({state->id, state->mScenePath,
        state->mModelTranslation / static_cast<float>(state->mSceneCoordinates.displayScale),
        state->mModelRotation, state->mModelScale, state->mGaussianCount, state->visible});
  }
  return result;
}

void NativeViewport::applySceneTransforms(const QList<SceneObject> &objects, const bool notify) {
  for (const auto &object : objects) {
    const auto found = std::find_if(mSceneStates.cbegin(), mSceneStates.cend(),
        [&](const auto &state) { return state->id == object.id && state->mScenePath == object.path; });
    if (found == mSceneStates.cend()) continue;
    auto &state = **found;
    state.sourceTranslation = object.translation;
    state.mModelTranslation = object.translation * static_cast<float>(state.mSceneCoordinates.displayScale);
    state.mModelRotation = object.rotation;
    state.mModelScale = object.scale;
    state.sortDirectionValid = false;
  }
  if (notify) {
    if (objects.size() == 1 && objects[0].id == mScene->id) {
      emit modelTransformCommitted(mScene->mModelTranslation, mScene->mModelRotation, mScene->mModelScale);
    } else {
      emit sceneTransformsCommitted(objects);
    }
  }
  update();
}

QVector<QVector3D> NativeViewport::selectionBoundsCorners() const {
  QVector<QVector3D> result;
  for (const auto &state : mSceneStates) {
    if (!state->visible || !mSelectedSceneIds.contains(state->id) || state->emptyAfterTrim()) continue;
    const auto [low, high] = state->localBounds();
    const QMatrix4x4 matrix = sceneDisplayTransform(*state, *mScene) *
        ModelTransform{state->mModelTranslation, state->mModelRotation, state->mModelScale}.matrix(state->mSceneCenter);
    for (int i = 0; i < 8; ++i) result.append(matrix.map(QVector3D(
        i & 1 ? high.x() : low.x(), i & 2 ? high.y() : low.y(), i & 4 ? high.z() : low.z())));
  }
  return result;
}

QVector3D NativeViewport::selectionPivot() const {
  if (mSelectedSceneIds.size() <= 1) return transformedSceneCenter();
  if (mModelDragActive && mTransformDragBefore.size() > 1) return mGroupPreviewPivot;
  const auto corners = selectionBoundsCorners();
  if (corners.isEmpty()) return transformedSceneCenter();
  return boundsCenter(corners);
}

void NativeViewport::applyGroupTransform(const QVector3D &translation,
                                         const QQuaternion &rotation, const float factor) {
  // Clamp the common factor, not each member separately: preserve the group's
  // proportions even when one member reaches the supported scale limits.
  double minimumFactor = 0.0, maximumFactor = 1.0e12;
  for (const auto &before : mTransformDragBefore) {
    for (int axis = 0; axis < 3; ++axis) {
      const double magnitude = std::abs(static_cast<double>(before.scale[axis]));
      minimumFactor = std::max(minimumFactor, static_cast<double>(1.0e-4F) / magnitude);
      maximumFactor = std::min(maximumFactor, 1.0e4 / magnitude);
    }
  }
  float lower = static_cast<float>(minimumFactor), upper = static_cast<float>(maximumFactor);
  if (lower < minimumFactor) lower = std::nextafter(lower, std::numeric_limits<float>::infinity());
  if (upper > maximumFactor) upper = std::nextafter(upper, 0.0F);
  const float commonFactor = std::copysign(std::clamp(std::abs(factor), lower, upper), factor);
  for (const auto &before : mTransformDragBefore) {
    const auto found = std::find_if(mSceneStates.cbegin(), mSceneStates.cend(),
        [&](const auto &state) { return state->id == before.id; });
    if (found == mSceneStates.cend()) continue;
    auto &state = **found;
    // A pure move is a vector. Going through a distant group pivot can
    // round a millimetre delta away or move different layers by different amounts.
    if (rotation.isIdentity() && commonFactor == 1.0F) {
      state.mModelTranslation = before.translation * static_cast<float>(state.mSceneCoordinates.displayScale) +
          sceneDisplayTransform(*mScene, state).mapVector(translation);
      state.mModelRotation = before.rotation;
      state.mModelScale = before.scale;
      state.sortDirectionValid = false;
      continue;
    }
    const QMatrix4x4 mapping = sceneDisplayTransform(state, *mScene);
    const QVector3D oldCenter = mapping.map(state.mSceneCenter + before.translation *
        static_cast<float>(state.mSceneCoordinates.displayScale));
    const QVector3D newCenter = mGroupPivot + translation +
        rotation.rotatedVector((oldCenter - mGroupPivot) * commonFactor);
    state.mModelTranslation = mapping.inverted().map(newCenter) - state.mSceneCenter;
    QMatrix3x3 basis;
    for(int column=0;column<3;++column) {
      const auto axis=mapping.mapVector(column==0?QVector3D(1,0,0):column==1?QVector3D(0,1,0):QVector3D(0,0,1)).normalized();
      for(int row=0;row<3;++row)basis(row,column)=axis[row];
    }
    const auto frameRotation=QQuaternion::fromRotationMatrix(basis).normalized();
    state.mModelRotation = normalizedModelRotation(frameRotation.conjugated()*rotation*frameRotation*before.rotation);
    state.mModelScale = normalizedModelScale(before.scale * commonFactor);
    state.sortDirectionValid = false;
  }
  mGroupPreviewPivot = mGroupPivot + translation;
}

void NativeViewport::notifyModelInteractionState() {
  emit modelInteractionStateChanged(
      selectableModelAvailable(), mModelSelected, canReplayEdit(mEditCursor - 1),
      canReplayEdit(mEditCursor), mScene->mModelTranslation, mScene->mModelRotation, mScene->mModelScale);
}

void NativeViewport::uploadPendingPointCloud() {
  if (!mScene->mPointUploadPending || !mScene->mPointBuffer.isCreated()) {
    return;
  }
  QOpenGLVertexArrayObject::Binder vertexArrayBinder(&mScene->mPointVertexArray);
  while (glGetError() != GL_NO_ERROR) {}
  mScene->mPointBuffer.bind();
  const qsizetype byteCount = mScene->mPendingVertices.size() *
                              static_cast<qsizetype>(sizeof(PointCloudVertex));
  mScene->mPointBuffer.allocate(
      mScene->mPendingVertices.isEmpty() ? nullptr : mScene->mPendingVertices.constData(),
      static_cast<int>(byteCount));
  mScene->resourcePointGpuBytes = std::max(0, mScene->mPointBuffer.size());
  const GLenum uploadError = glGetError();
  mScene->mPointBuffer.release();
  if (mScene->mHasMesh && (uploadError != GL_NO_ERROR ||
                         mScene->resourcePointGpuBytes != byteCount)) {
    mScene->resourceNeedsReload = true;
    mScene->resourceForcePagedRetry = true;
    mScene->resourceResidentUploadFailed = true;
    mScene->resourceRetryAfterMs = mResourceClock.elapsed();
    mScene->mRenderedPointCount = 0;
  }
  // Indexed Gaussians retain the shared vertices. Assigning {} here can
  // allocate a second, empty vector with the entire reserved capacity.
  mScene->mPendingVertices = QVector<PointCloudVertex>{};
  mScene->mPointUploadPending = false;
}

void NativeViewport::releaseFullResolutionPointCloud() {
  mScene->mDisplayedPointPages.clear();
  for (const FullResolutionGpuChunk &chunk :
       std::as_const(mScene->mFullResolutionPointGpuChunks)) {
    if (chunk.buffer != 0) {
      glDeleteBuffers(1, &chunk.buffer);
    }
    if (chunk.vertexArray != 0) {
      glDeleteVertexArrays(1, &chunk.vertexArray);
    }
  }
  mScene->mFullResolutionPointGpuChunks.clear();
  mScene->mPointCacheResidentBytes = 0;
  mScene->mUploadedFullResolutionPointCount = 0;
}

void NativeViewport::updatePointCacheSelection(
    const QMatrix4x4 &viewProjection) {
  if (!mScene->mPreviewOnlyScene || !mScene->mPointCache.isValid()) {
    mScene->mDesiredPointCacheNodes.clear();
    return;
  }
  ++mScene->mPointCacheFrameSerial;
  const bool interacting =
      mPressedButtons != Qt::NoButton || mNavigationInteractionActive ||
      mViewSnapTimer->isActive();
  const float refinementThresholdPixels = interacting ? 140.0F : 28.0F;
  const qsizetype pointBudget = sharedPageGpuBudget() / sizeof(PointPreviewVertex);
  const QVector3D eye = cameraPosition();
  const float viewportHeight =
      std::max(1.0F, static_cast<float>(height() * devicePixelRatioF()));
  const auto projectedPixels = [&](const PointCloudCacheNode &node) {
    const QVector3D center = modelMatrix().map(
        (node.boundsMinimum + node.boundsMaximum) * 0.5F);
    const float maximumScale =
        std::max({std::abs(mScene->mModelScale.x()), std::abs(mScene->mModelScale.y()),
                  std::abs(mScene->mModelScale.z())});
    const float radius = maximumScale *
        std::max((node.boundsMaximum - node.boundsMinimum).length() * 0.5F,
                 mScene->mSceneRadius * 1.0e-6F);
    if (mOrthographic) {
      return radius / std::max(mDistance, 1.0e-5F) * viewportHeight * 2.0F;
    }
    const float distance =
        std::max((center - eye).length() - radius, mScene->mSceneRadius * 1.0e-5F);
    return radius / distance * viewportHeight / std::tan(radians(22.5F));
  };
  const auto visible = [&](const PointCloudCacheNode &node) {
    return node.sourcePointCount > 0 &&
           boundsIntersectView(node.boundsMinimum, node.boundsMaximum,
                               viewProjection);
  };

  QSet<int> selected;
  QVector<int> refinable;
  const PointCloudCacheNode &root =
      mScene->mPointCache.nodes.at(mScene->mPointCache.rootNode);
  qsizetype selectedPoints = 0;
  if (visible(root) && root.pointCount <= pointBudget) {
    selected.insert(root.id);
    refinable.append(root.id);
    selectedPoints = static_cast<qsizetype>(root.pointCount);
  }
  while (!refinable.isEmpty()) {
    qsizetype bestPosition = -1;
    float bestPriority = refinementThresholdPixels;
    for (qsizetype position = 0; position < refinable.size(); ++position) {
      const PointCloudCacheNode &candidate =
          mScene->mPointCache.nodes.at(refinable.at(position));
      const float priority = projectedPixels(candidate);
      if (priority > bestPriority) {
        bestPriority = priority;
        bestPosition = position;
      }
    }
    if (bestPosition < 0) {
      break;
    }
    const int nodeId = refinable.takeAt(bestPosition);
    const PointCloudCacheNode &node = mScene->mPointCache.nodes.at(nodeId);
    QVector<int> visibleChildren;
    qsizetype childPoints = 0;
    for (const int childId : node.children) {
      const PointCloudCacheNode &child = mScene->mPointCache.nodes.at(childId);
      if (!visible(child) || child.pointCount <= 0) {
        continue;
      }
      visibleChildren.append(childId);
      childPoints += static_cast<qsizetype>(child.pointCount);
    }
    if (visibleChildren.isEmpty()) {
      continue;
    }
    const qsizetype withoutParent =
        selectedPoints - static_cast<qsizetype>(node.pointCount);
    if (withoutParent + childPoints > pointBudget) {
      continue;
    }
    selected.remove(nodeId);
    selectedPoints = withoutParent + childPoints;
    for (const int childId : std::as_const(visibleChildren)) {
      selected.insert(childId);
      if (!mScene->mPointCache.nodes.at(childId).isLeaf()) {
        refinable.append(childId);
      }
    }
  }
  mScene->mDesiredPointCacheNodes = std::move(selected);
  requestMissingPointCachePages();
}

void NativeViewport::requestMissingPointCachePages() {
  if (!mScene->visible || !mScene->mPointCache.isValid()) {
    return;
  }
  const auto isResident = [this](const int nodeId) {
    return std::any_of(mScene->mFullResolutionPointGpuChunks.cbegin(),
                       mScene->mFullResolutionPointGpuChunks.cend(),
                       [nodeId](const FullResolutionGpuChunk &chunk) {
                         return chunk.nodeId == nodeId;
                       });
  };
  QSet<int> needed;
  QSet<int> queued;
  for (const auto &page : mScene->mPendingPointCachePages) queued.insert(page.nodeId);
  for (const int desired : std::as_const(mScene->mDesiredPointCacheNodes)) {
    int nodeId = desired;
    while (nodeId >= 0 && !isResident(nodeId)) {
      if (!mScene->mPointCacheReadsInFlight.contains(nodeId) &&
          !queued.contains(nodeId) &&
          !mScene->mPointCacheFailedNodes.contains(nodeId)) {
        needed.insert(nodeId);
      }
      nodeId = mScene->mPointCache.nodes.at(nodeId).parent;
    }
  }
  QVector<int> ordered = needed.values();
  std::sort(ordered.begin(), ordered.end(), [this](const int left,
                                                   const int right) {
    const PointCloudCacheNode &a = mScene->mPointCache.nodes.at(left);
    const PointCloudCacheNode &b = mScene->mPointCache.nodes.at(right);
    if (a.depth != b.depth) {
      return a.depth < b.depth;
    }
    return a.pointCount < b.pointCount;
  });
  // Keep two physical read jobs, not two single-page GUI handoffs. Slow
  // software-rendered frames must not starve the existing eight-page drain.
  // Each job is immutable after admission and retains every per-page lease.
  // Old-generation jobs keep their lanes until actual completion, even when
  // cache queues are cleared, so reloads cannot increase I/O concurrency.
  constexpr qsizetype kMaximumQueuedPages = 16;
  qsizetype stagedPages = mScene->mPendingPointCachePages.size();
  for (const auto &activeLane : mScene->mPointCacheReadLanes) {
    if (const auto activeBatch = activeLane.lock())
      stagedPages += activeBatch->nodeIds.size();
  }
  qsizetype nextNode = 0;
  for (auto &lane : mScene->mPointCacheReadLanes) {
    if (!lane.expired()) continue;
    auto work = std::make_shared<PointCacheReadBatch>();
    work->generation = mScene->mSceneGeneration;
    work->cacheEpoch = mScene->mPointCacheReadEpoch;
    lichtfeld::UploadDrainBudget readBatch(8ULL * 1024 * 1024, 8, 0);
    while (nextNode < ordered.size() && stagedPages < kMaximumQueuedPages) {
      const int nodeId = ordered.at(nextNode++);
      const qint64 count = mScene->mPointCache.nodes.at(nodeId).pointCount;
      if (count <= 0 || count > std::numeric_limits<qint64>::max() /
                                   (3 * qint64(sizeof(PointPreviewVertex)))) {
        mScene->mPointCacheFailedNodes.insert(nodeId);
        mScene->mPointCacheError = QCoreApplication::translate(
            "Workbench", "Invalid point-cache node request.");
        continue;
      }
      const qint64 pageBytes = count * qint64(sizeof(PointPreviewVertex));
      if (pageBytes > sharedPageGpuBudget()) continue;
      if (!readBatch.permits(static_cast<std::uint64_t>(pageBytes), 0)) {
        --nextNode;
        break;
      }
      auto reservation = mResources->createReservation();
      if (!reservation->tryResize(pageBytes * 3, 0)) continue;
      work->nodeIds.append(nodeId);
      work->reservations.insert(nodeId, std::move(reservation));
      mScene->mPointCacheReadsInFlight.insert(nodeId, work);
      ++stagedPages;
      readBatch.recordPage(static_cast<std::uint64_t>(pageBytes));
    }
    if (work->nodeIds.isEmpty()) continue;
    const std::shared_ptr<const PointCacheReadBatch> batch = std::move(work);
    lane = batch;
    const PointCloudCacheIndex cache = mScene->mPointCache;
    auto *watcher = new QFutureWatcher<QVector<PointCloudCachePage>>(this);
    connect(watcher, &QFutureWatcher<QVector<PointCloudCachePage>>::finished, this,
            [this, watcher, batch,
             weakScene = std::weak_ptr<SceneState>(mScene)]() {
            const auto targetScene = weakScene.lock();
            if (!targetScene) { watcher->deleteLater(); return; }
            const bool foreground = targetScene == mScene;
            QScopedValueRollback<std::shared_ptr<SceneState>> sceneScope(mScene, targetScene);
            QScopedValueRollback<bool> backgroundScope(mRenderingInactiveScene, !foreground);
            QSignalBlocker sceneSignals(this);
            if (foreground) sceneSignals.unblock();
              auto pages = watcher->result();
              watcher->deleteLater();
              for (auto &activeLane : mScene->mPointCacheReadLanes) {
                if (activeLane.lock() == batch) activeLane.reset();
              }
              for (const int nodeId : batch->nodeIds) {
                if (mScene->mPointCacheReadsInFlight.value(nodeId).lock() == batch)
                  mScene->mPointCacheReadsInFlight.remove(nodeId);
              }
              if (batch->generation != mScene->mSceneGeneration ||
                  batch->cacheEpoch != mScene->mPointCacheReadEpoch) {
                updateFrameRefreshPolicy();
                update();
                return;
              }
              if (!mScene->visible) { updateFrameRefreshPolicy(); return; }
              for (auto &page : pages) {
                if (page.isValid()) {
                  mScene->resourcePointPageReservations.insert(
                      page.nodeId, batch->reservations.value(page.nodeId));
                  mScene->mPendingPointCachePages.append(std::move(page));
                } else {
                  mScene->mPointCacheFailedNodes.insert(page.nodeId);
                  mScene->mPointCacheError = page.error;
                }
              }
              requestMissingPointCachePages();
              updateFrameRefreshPolicy();
              update();
            });
    watcher->setFuture(QtConcurrent::run(
        [cache, batch]() {
          QVector<PointCloudCachePage> pages;
          pages.reserve(batch->nodeIds.size());
          for (const int nodeId : batch->nodeIds)
            pages.append(PointCloudCache::readNode(cache, nodeId));
          return pages;
        }));
  }
}

void NativeViewport::evictPointCacheUntilFits(const qsizetype requiredBytes) {
  // No victim is needed when the page already fits. Computing the protected
  // set walks every desired node and searches the resident chunks.
  if (mScene->mFullResolutionPointGpuChunks.isEmpty() ||
      requiredBytes <= sharedPageGpuBudget() - mScene->mPointCacheResidentBytes)
    return;

  const auto isResident = [this](const int nodeId) {
    return std::any_of(mScene->mFullResolutionPointGpuChunks.cbegin(),
                       mScene->mFullResolutionPointGpuChunks.cend(),
                       [nodeId](const FullResolutionGpuChunk &chunk) {
                         return chunk.nodeId == nodeId;
                       });
  };
  QSet<int> protectedNodes;
  for (const int desired : std::as_const(mScene->mDesiredPointCacheNodes)) {
    int nodeId = desired;
    while (nodeId >= 0) {
      if (isResident(nodeId)) {
        protectedNodes.insert(nodeId);
        break;
      }
      nodeId = mScene->mPointCache.nodes.at(nodeId).parent;
    }
  }
  while (!mScene->mFullResolutionPointGpuChunks.isEmpty() &&
         mScene->mPointCacheResidentBytes + requiredBytes >
             sharedPageGpuBudget()) {
    qsizetype victim = -1;
    quint64 oldest = std::numeric_limits<quint64>::max();
    for (qsizetype index = 0;
         index < mScene->mFullResolutionPointGpuChunks.size(); ++index) {
      const FullResolutionGpuChunk &chunk =
          mScene->mFullResolutionPointGpuChunks.at(index);
      if (!protectedNodes.contains(chunk.nodeId) &&
          chunk.lastUsedFrame < oldest) {
        victim = index;
        oldest = chunk.lastUsedFrame;
      }
    }
    if (victim < 0) {
      for (qsizetype index = 0;
           index < mScene->mFullResolutionPointGpuChunks.size(); ++index) {
        const FullResolutionGpuChunk &chunk =
            mScene->mFullResolutionPointGpuChunks.at(index);
        if (chunk.lastUsedFrame < oldest) {
          victim = index;
          oldest = chunk.lastUsedFrame;
        }
      }
    }
    if (victim < 0) {
      break;
    }
    const FullResolutionGpuChunk chunk =
        mScene->mFullResolutionPointGpuChunks.takeAt(victim);
    if (chunk.buffer != 0) {
      glDeleteBuffers(1, &chunk.buffer);
    }
    if (chunk.vertexArray != 0) {
      glDeleteVertexArrays(1, &chunk.vertexArray);
    }
    mScene->mPointCacheResidentBytes -= chunk.byteCount;
    updateManagedResourceUsage();
  }
}

void NativeViewport::uploadPendingPointCachePages() {
  if (mScene->mFullResolutionPointClearPending) {
    releaseFullResolutionPointCloud();
    mScene->mFullResolutionPointClearPending = false;
  }
  if (mScene->mPendingPointCachePages.isEmpty() || mPointProgram == nullptr ||
      !mPointProgram->isLinked()) {
    return;
  }
  QElapsedTimer uploadTime;
  uploadTime.start();
  lichtfeld::UploadDrainBudget batch;
  while (!mScene->mPendingPointCachePages.isEmpty()) {
    const auto nextBytes = static_cast<std::uint64_t>(mScene->mPendingPointCachePages.constFirst().vertices.size()) * sizeof(PointPreviewVertex);
    if (!batch.permits(nextBytes, static_cast<std::uint64_t>(uploadTime.nsecsElapsed()))) break;
    PointCloudCachePage page = mScene->mPendingPointCachePages.takeFirst();
    batch.recordPage(nextBytes);
    auto ramReservation = mScene->resourcePointPageReservations.take(page.nodeId);
    const bool alreadyResident = std::any_of(
        mScene->mFullResolutionPointGpuChunks.cbegin(),
        mScene->mFullResolutionPointGpuChunks.cend(),
        [&page](const FullResolutionGpuChunk &chunk) {
          return chunk.nodeId == page.nodeId;
        });
    if (!alreadyResident && page.nodeId >= 0 &&
        page.nodeId < mScene->mPointCache.nodes.size()) {
      const qsizetype byteCount =
          page.vertices.size() * static_cast<qsizetype>(sizeof(PointPreviewVertex));
      trimHiddenPageCaches(byteCount);
      evictPointCacheUntilFits(byteCount);
      updateManagedResourceUsage();
      auto gpuReservation = mResources->createReservation();
      if (byteCount > sharedPageGpuBudget() - mScene->mPointCacheResidentBytes ||
          !gpuReservation->tryResize(0, byteCount)) {
        mScene->mPointCacheFailedNodes.insert(page.nodeId);
        continue;
      }
      FullResolutionGpuChunk gpuChunk;
      gpuChunk.nodeId = page.nodeId;
      gpuChunk.pointCount = static_cast<GLsizei>(page.vertices.size());
      gpuChunk.byteCount = byteCount;
      gpuChunk.lastUsedFrame = mScene->mPointCacheFrameSerial;
      const PointCloudCacheNode &node = mScene->mPointCache.nodes.at(page.nodeId);
      gpuChunk.boundsMinimum = node.boundsMinimum;
      gpuChunk.boundsMaximum = node.boundsMaximum;
      while (glGetError() != GL_NO_ERROR) {
      }
      glGenVertexArrays(1, &gpuChunk.vertexArray);
      glGenBuffers(1, &gpuChunk.buffer);
      glBindVertexArray(gpuChunk.vertexArray);
      glBindBuffer(GL_ARRAY_BUFFER, gpuChunk.buffer);
      glBufferData(GL_ARRAY_BUFFER, byteCount, page.vertices.constData(),
                   GL_STATIC_DRAW);
      const GLenum uploadError = glGetError();
      if (uploadError == GL_NO_ERROR) {
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE,
                              sizeof(PointPreviewVertex), nullptr);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(
            1, 3, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(PointPreviewVertex),
            reinterpret_cast<const void *>(offsetof(PointPreviewVertex, red)));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2,1,GL_UNSIGNED_BYTE,GL_TRUE,sizeof(PointPreviewVertex),
            reinterpret_cast<const void *>(offsetof(PointPreviewVertex,intensityCode)));
        mScene->mPointCacheResidentBytes += byteCount;
        mScene->mFullResolutionPointGpuChunks.append(gpuChunk);
        updateManagedResourceUsage();
      } else {
        glDeleteBuffers(1, &gpuChunk.buffer);
        glDeleteVertexArrays(1, &gpuChunk.vertexArray);
        mScene->mPointCacheFailedNodes.insert(page.nodeId);
        mScene->mPointCacheError = QCoreApplication::translate("Workbench", "GPU memory could not accept point-cache node %1.")
                               .arg(page.nodeId);
      }
      glBindBuffer(GL_ARRAY_BUFFER, 0);
      glBindVertexArray(0);
    }
  }
  updateManagedResourceUsage(); // all dequeued pages and temporary leases are now released
  mScene->mUploadedFullResolutionPointCount = 0;
  for (const FullResolutionGpuChunk &chunk :
       std::as_const(mScene->mFullResolutionPointGpuChunks)) {
    mScene->mUploadedFullResolutionPointCount += chunk.pointCount;
  }
  requestMissingPointCachePages();
  updateFrameRefreshPolicy();
  update();
}

void NativeViewport::releaseFullResolutionMesh() {
  for (const FullResolutionMeshGpuChunk &chunk :
       std::as_const(mScene->mFullResolutionMeshGpuChunks)) {
    if (chunk.indexBuffer != 0) {
      glDeleteBuffers(1, &chunk.indexBuffer);
    }
    if (chunk.vertexBuffer != 0) {
      glDeleteBuffers(1, &chunk.vertexBuffer);
    }
    if (chunk.vertexArray != 0) {
      glDeleteVertexArrays(1, &chunk.vertexArray);
    }
  }
  mScene->mFullResolutionMeshGpuChunks.clear();
  mScene->mMeshCacheResidentBytes = 0;
  mScene->mUploadedFullResolutionMeshTriangleCount = 0;
  mScene->mDrawnFullResolutionMeshTriangleCount = 0;
}

void NativeViewport::releaseMeshTexture() {
  mScene->resourceTextureGpuBytes = 0;
  if (mScene->mMeshTexture != 0) {
    glDeleteTextures(1, &mScene->mMeshTexture);
    mScene->mMeshTexture = 0;
  }
  mScene->mMeshTextureReady = false;
  mScene->mMeshTextureSize = {};
}

void NativeViewport::uploadPendingMeshTexture() {
  if (mScene->mMeshTextureClearPending) {
    releaseMeshTexture();
    mScene->mMeshTextureClearPending = false;
  }
  if (!mScene->mMeshTextureUploadPending) {
    return;
  }
  mScene->mMeshTextureUploadPending = false;
  if (!mScene->mMeshHasTextureCoordinates || mScene->mPendingMeshTexture.isNull()) {
    mScene->mPendingMeshTexture = {};
    return;
  }

  GLint maximumTextureSize = 0;
  glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maximumTextureSize);
  QImage image = mScene->mPendingMeshTexture;
  if (maximumTextureSize > 0 &&
      (image.width() > maximumTextureSize ||
       image.height() > maximumTextureSize)) {
    image = image.scaled(maximumTextureSize, maximumTextureSize,
                         Qt::KeepAspectRatio, Qt::SmoothTransformation);
    mScene->mMeshTextureError =
        QCoreApplication::translate("Workbench", "Texture was reduced to the GPU limit of %1 px.")
            .arg(maximumTextureSize);
  }
  image = image.convertToFormat(QImage::Format_RGBA8888)
              .mirrored(false, true);
  mScene->mPendingMeshTexture = {};
  if (image.isNull()) {
    mScene->mMeshTextureError = QCoreApplication::translate("Workbench", "The mesh texture could not be converted for OpenGL.");
    return;
  }

  while (glGetError() != GL_NO_ERROR) {
  }
  glGenTextures(1, &mScene->mMeshTexture);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, mScene->mMeshTexture);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                  GL_LINEAR_MIPMAP_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  constexpr GLenum kMaximumTextureAnisotropy = 0x84FF;
  constexpr GLenum kTextureAnisotropy = 0x84FE;
  if (QOpenGLContext::currentContext()->hasExtension(
          QByteArrayLiteral("GL_EXT_texture_filter_anisotropic"))) {
    GLfloat maximumAnisotropy = 1.0F;
    glGetFloatv(kMaximumTextureAnisotropy, &maximumAnisotropy);
    glTexParameterf(GL_TEXTURE_2D, kTextureAnisotropy,
                    std::min(maximumAnisotropy, 8.0F));
  }
  // The context is shared with QPainter. Qt's 8-bit glyph rows are padded to
  // four bytes, so leaking alignment 1 corrupts newly uploaded text glyphs.
  GLint previousUnpackAlignment = 4;
  glGetIntegerv(GL_UNPACK_ALIGNMENT, &previousUnpackAlignment);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, image.width(), image.height(), 0,
               GL_RGBA, GL_UNSIGNED_BYTE, image.constBits());
  glPixelStorei(GL_UNPACK_ALIGNMENT, previousUnpackAlignment);
  glGenerateMipmap(GL_TEXTURE_2D);
  const GLenum uploadError = glGetError();
  glBindTexture(GL_TEXTURE_2D, 0);
  if (uploadError != GL_NO_ERROR || mScene->mMeshTexture == 0) {
    glDeleteTextures(1, &mScene->mMeshTexture);
    mScene->mMeshTexture = 0;
    mScene->mMeshTextureError = QCoreApplication::translate("Workbench", "GPU memory could not accept the mesh texture.");
    return;
  }
  mScene->mMeshTextureSize = image.size();
  mScene->resourceTextureGpuBytes = 0;
  for (QSize level = image.size(); level.width() > 0 && level.height() > 0;) {
    mScene->resourceTextureGpuBytes += qint64(level.width()) * level.height() * 4;
    if (level.width() == 1 && level.height() == 1) break;
    level = QSize(std::max(1, level.width() / 2), std::max(1, level.height() / 2));
  }
  mScene->mMeshTextureReady = true;
  updateFrameRefreshPolicy();
}

void NativeViewport::updateMeshCacheSelection(
    const QMatrix4x4 &viewProjection) {
  if (!pagedMeshAvailable()) {
    mScene->mDesiredMeshCacheNodes.clear();
    return;
  }
  ++mScene->mMeshCacheFrameSerial;
  const bool interacting =
      mPressedButtons != Qt::NoButton || mNavigationInteractionActive ||
      mViewSnapTimer->isActive();
  // Ancestor pages contain sampled original triangles, not a continuous
  // simplified surface. Never stop at them just because their projected size
  // is small or navigation is active; refine to exact pages when budget allows.
  // Point previews keep their existing prefetch policy instead of loading
  // full triangle pages that they do not draw.
  const float refinementThresholdPixels = mScene->mRenderMode == RenderMode::Mesh
      ? 0.0F : (interacting ? 180.0F : 34.0F);
  const qsizetype byteBudget = sharedPageGpuBudget();
  const QVector3D eye = cameraPosition();
  const float viewportHeight =
      std::max(1.0F, static_cast<float>(height() * devicePixelRatioF()));
  const auto projectedPixels = [&](const MeshCacheNode &node) {
    const QVector3D center = modelMatrix().map(
        (node.boundsMinimum + node.boundsMaximum) * 0.5F);
    const float maximumScale =
        std::max({std::abs(mScene->mModelScale.x()), std::abs(mScene->mModelScale.y()),
                  std::abs(mScene->mModelScale.z())});
    const float radius = maximumScale *
        std::max((node.boundsMaximum - node.boundsMinimum).length() * 0.5F,
                 mScene->mSceneRadius * 1.0e-6F);
    if (mOrthographic) {
      return radius / std::max(mDistance, 1.0e-5F) * viewportHeight * 2.0F;
    }
    const float distance =
        std::max((center - eye).length() - radius, mScene->mSceneRadius * 1.0e-5F);
    return radius / distance * viewportHeight / std::tan(radians(22.5F));
  };
  const auto visible = [&](const MeshCacheNode &node) {
    return node.isValid() &&
           boundsIntersectView(node.boundsMinimum, node.boundsMaximum,
                               viewProjection);
  };
  const auto pageBytes = [](const MeshCacheNode &node) {
    return static_cast<qsizetype>(std::min<qint64>(
        node.byteCount(), std::numeric_limits<qsizetype>::max()));
  };

  QSet<int> selected;
  QVector<int> refinable;
  const MeshCacheNode &root = mScene->mMeshCache.nodes.at(mScene->mMeshCache.rootNode);
  qsizetype selectedBytes = 0;
  if (visible(root) && pageBytes(root) <= byteBudget) {
    selected.insert(root.id);
    refinable.append(root.id);
    selectedBytes = pageBytes(root);
  }
  while (!refinable.isEmpty()) {
    qsizetype bestPosition = -1;
    float bestPriority = refinementThresholdPixels;
    for (qsizetype position = 0; position < refinable.size(); ++position) {
      const MeshCacheNode &candidate =
          mScene->mMeshCache.nodes.at(refinable.at(position));
      const float priority = projectedPixels(candidate);
      if (priority > bestPriority) {
        bestPriority = priority;
        bestPosition = position;
      }
    }
    if (bestPosition < 0) {
      break;
    }
    const int nodeId = refinable.takeAt(bestPosition);
    const MeshCacheNode &node = mScene->mMeshCache.nodes.at(nodeId);
    // A reservoir below its sample limit is already the complete surface.
    // Refining that exact parent would only fetch and upload the same triangles
    // again across hundreds of tiny octree children.
    if (mScene->mRenderMode == RenderMode::Mesh &&
        node.indexCount / 3 == node.sourceTriangleCount) {
      continue;
    }
    QVector<int> visibleChildren;
    qsizetype childBytes = 0;
    for (const int childId : node.children) {
      const MeshCacheNode &child = mScene->mMeshCache.nodes.at(childId);
      if (!visible(child)) {
        continue;
      }
      visibleChildren.append(childId);
      childBytes += pageBytes(child);
    }
    if (visibleChildren.isEmpty()) {
      continue;
    }
    const qsizetype withoutParent = selectedBytes - pageBytes(node);
    if (withoutParent + childBytes > byteBudget) {
      continue;
    }
    selected.remove(nodeId);
    selectedBytes = withoutParent + childBytes;
    for (const int childId : std::as_const(visibleChildren)) {
      selected.insert(childId);
      if (!mScene->mMeshCache.nodes.at(childId).isLeaf()) {
        refinable.append(childId);
      }
    }
  }
  mScene->mDesiredMeshCacheNodes = std::move(selected);
  requestMissingMeshCachePages();
}

void NativeViewport::requestMissingMeshCachePages() {
  if (!mScene->visible) return;
  if (!pagedMeshAvailable() || mScene->resourceLoading) {
    return;
  }
  const auto isResident = [this](const int nodeId) {
    return std::any_of(mScene->mFullResolutionMeshGpuChunks.cbegin(),
                       mScene->mFullResolutionMeshGpuChunks.cend(),
                       [nodeId](const FullResolutionMeshGpuChunk &chunk) {
                         return chunk.nodeId == nodeId;
                       });
  };
  // Finished reads leave the in-flight set before GPU upload. Treat their
  // queued pages as scheduled too, or repeated ancestor reads starve leaf pages.
  QSet<int> queuedNodes;
  for (const auto &page : std::as_const(mScene->mPendingMeshCachePages)) {
    queuedNodes.insert(page.nodeId);
  }
  QSet<int> needed;
  const auto needsRead = [&](const int nodeId) {
    return !isResident(nodeId) &&
        !mScene->mMeshCacheReadsInFlight.contains(nodeId) &&
        !queuedNodes.contains(nodeId) &&
        !mScene->mMeshCacheFailedNodes.contains(nodeId);
  };
  bool drawableCoverage = false;
  for (const int desired : std::as_const(mScene->mDesiredMeshCacheNodes)) {
    if (needsRead(desired)) needed.insert(desired);
    int nodeId = desired;
    while (nodeId >= 0) {
      if (isResident(nodeId)) {
        drawableCoverage = true;
        break;
      }
      nodeId = mScene->mMeshCache.nodes.at(nodeId).parent;
    }
  }
  // The desired cut is admitted against the shared page pool. Reading every
  // missing intermediate ancestor adds storage outside that cut and can evict
  // its endpoints repeatedly, even in a static view. Existing closest-resident
  // ancestors remain drawable; only fetch one initial root if no desired chain
  // has resident coverage yet.
  if (!drawableCoverage && !mScene->mDesiredMeshCacheNodes.isEmpty() &&
      needsRead(mScene->mMeshCache.rootNode)) {
    needed.insert(mScene->mMeshCache.rootNode);
  }
  QVector<int> ordered = needed.values();
  std::sort(ordered.begin(), ordered.end(), [this](const int left,
                                                   const int right) {
    const MeshCacheNode &a = mScene->mMeshCache.nodes.at(left);
    const MeshCacheNode &b = mScene->mMeshCache.nodes.at(right);
    if (a.depth != b.depth) {
      return a.depth < b.depth;
    }
    return a.byteCount() < b.byteCount();
  });
  constexpr qsizetype kMaximumReadsInFlight = 16;
  const qint64 pageBudget = sharedPageGpuBudget();
  const qint64 maximumQueuedBytes = std::min<qint64>(128LL * 1024 * 1024,
      pageBudget / 4);
  qint64 queuedBytes = 0;
  for (const MeshCachePage &page : std::as_const(mScene->mPendingMeshCachePages))
    queuedBytes += page.vertices.size() * qint64(sizeof(MeshVertex)) +
                   page.indices.size() * qint64(sizeof(quint32));
  const auto &inFlight = mScene->mMeshCacheReadsInFlight;
  for (auto it = inFlight.cbegin(); it != inFlight.cend(); ++it)
    queuedBytes += mScene->mMeshCache.nodes.at(it.key()).byteCount();
  for (const int nodeId : std::as_const(ordered)) {
    if (mScene->mMeshCacheReadsInFlight.size() >= kMaximumReadsInFlight) {
      break;
    }
    const qint64 bytes = mScene->mMeshCache.nodes.at(nodeId).byteCount();
    // One indivisible page may exceed the prefetch quarter, but never the
    // real shared geometry allowance. Otherwise a large atlas can leave enough
    // GPU room for a root page while the read queue starves it forever.
    if (bytes > pageBudget ||
        (queuedBytes > 0 && bytes > maximumQueuedBytes - queuedBytes)) continue;
    auto reservation = mResources->createReservation();
    if (!reservation->tryResize(bytes * 3, 0)) continue;
    queuedBytes += bytes;
    mScene->mMeshCacheReadsInFlight.insert(nodeId, reservation);
    if (meshPagingQaEnabled())
      logMeshPagingQa(MeshPagingQaEvent::Read, mScene->mMeshCache, mScene->mDesiredMeshCacheNodes,
                      nodeId, bytes, mScene->mMeshCacheResidentBytes, pageBudget);
    const int generation = mScene->mSceneGeneration;
    const MeshCacheIndex cache = mScene->mMeshCache;
    auto *watcher = new QFutureWatcher<MeshCachePage>(this);
    connect(watcher, &QFutureWatcher<MeshCachePage>::finished, this,
            [this, watcher, generation, nodeId, reservation,
             weakScene = std::weak_ptr<SceneState>(mScene)]() {
            const auto targetScene = weakScene.lock();
            if (!targetScene) { watcher->deleteLater(); return; }
            const bool foreground = targetScene == mScene;
            QScopedValueRollback<std::shared_ptr<SceneState>> sceneScope(mScene, targetScene);
            QScopedValueRollback<bool> backgroundScope(mRenderingInactiveScene, !foreground);
            QSignalBlocker sceneSignals(this);
            if (foreground) sceneSignals.unblock();
              MeshCachePage page = watcher->result();
              watcher->deleteLater();
              // A failed scene replacement keeps the old cache. Retire this
              // request even then, without erasing a newer read of the same ID.
              if (mScene->mMeshCacheReadsInFlight.value(nodeId).lock() != reservation) return;
              mScene->mMeshCacheReadsInFlight.remove(nodeId);
              if (generation != mScene->mSceneGeneration) {
                updateFrameRefreshPolicy();
                update();
                return;
              }
              if (!mScene->visible) { updateFrameRefreshPolicy(); return; }
              if (page.isValid()) {
                if (meshPagingQaEnabled())
                  logMeshPagingQa(MeshPagingQaEvent::Enqueue, mScene->mMeshCache, mScene->mDesiredMeshCacheNodes,
                                  nodeId, mScene->mMeshCache.nodes.at(nodeId).byteCount(),
                                  mScene->mMeshCacheResidentBytes, sharedPageGpuBudget());
                mScene->resourceMeshPageReservations.insert(nodeId, reservation);
                mScene->mPendingMeshCachePages.append(std::move(page));
              } else {
                if (meshPagingQaEnabled())
                  logMeshPagingQa(MeshPagingQaEvent::Reject, mScene->mMeshCache, mScene->mDesiredMeshCacheNodes,
                                  nodeId, mScene->mMeshCache.nodes.at(nodeId).byteCount(),
                                  mScene->mMeshCacheResidentBytes, sharedPageGpuBudget(), "read-error");
                mScene->mMeshCacheFailedNodes.insert(nodeId);
                mScene->mMeshCacheError = page.error;
              }
              updateFrameRefreshPolicy();
              update();
            });
    watcher->setFuture(QtConcurrent::run(
        [cache, nodeId, reservation]() { return MeshCache::readNode(cache, nodeId); }));
  }
}

void NativeViewport::evictMeshCacheUntilFits(const qsizetype requiredBytes) {
  const auto isResident = [this](const int nodeId) {
    return std::any_of(mScene->mFullResolutionMeshGpuChunks.cbegin(),
                       mScene->mFullResolutionMeshGpuChunks.cend(),
                       [nodeId](const FullResolutionMeshGpuChunk &chunk) {
                         return chunk.nodeId == nodeId;
                       });
  };
  QSet<int> protectedNodes;
  for (const int desired : std::as_const(mScene->mDesiredMeshCacheNodes)) {
    int nodeId = desired;
    while (nodeId >= 0) {
      if (isResident(nodeId)) {
        protectedNodes.insert(nodeId);
        break;
      }
      nodeId = mScene->mMeshCache.nodes.at(nodeId).parent;
    }
  }
  while (!mScene->mFullResolutionMeshGpuChunks.isEmpty() &&
         mScene->mMeshCacheResidentBytes + requiredBytes >
             sharedPageGpuBudget()) {
    qsizetype victim = -1;
    quint64 oldest = std::numeric_limits<quint64>::max();
    for (qsizetype index = 0;
         index < mScene->mFullResolutionMeshGpuChunks.size(); ++index) {
      const FullResolutionMeshGpuChunk &chunk =
          mScene->mFullResolutionMeshGpuChunks.at(index);
      if (!protectedNodes.contains(chunk.nodeId) &&
          chunk.lastUsedFrame < oldest) {
        victim = index;
        oldest = chunk.lastUsedFrame;
      }
    }
    if (victim < 0) {
      for (qsizetype index = 0;
           index < mScene->mFullResolutionMeshGpuChunks.size(); ++index) {
        const FullResolutionMeshGpuChunk &chunk =
            mScene->mFullResolutionMeshGpuChunks.at(index);
        if (chunk.lastUsedFrame < oldest) {
          victim = index;
          oldest = chunk.lastUsedFrame;
        }
      }
    }
    if (victim < 0) {
      break;
    }
    const FullResolutionMeshGpuChunk chunk =
        mScene->mFullResolutionMeshGpuChunks.takeAt(victim);
    if (chunk.indexBuffer != 0) {
      glDeleteBuffers(1, &chunk.indexBuffer);
    }
    if (chunk.vertexBuffer != 0) {
      glDeleteBuffers(1, &chunk.vertexBuffer);
    }
    if (chunk.vertexArray != 0) {
      glDeleteVertexArrays(1, &chunk.vertexArray);
    }
    mScene->mMeshCacheResidentBytes -= chunk.byteCount;
    updateManagedResourceUsage();
    if (meshPagingQaEnabled())
      logMeshPagingQa(MeshPagingQaEvent::Evict, mScene->mMeshCache, mScene->mDesiredMeshCacheNodes,
                      chunk.nodeId, chunk.byteCount, mScene->mMeshCacheResidentBytes, sharedPageGpuBudget());
  }
}

void NativeViewport::uploadPendingMeshCachePages() {
  if (mScene->mFullResolutionMeshClearPending) {
    releaseFullResolutionMesh();
    mScene->mFullResolutionMeshClearPending = false;
  }
  if (mScene->mPendingMeshCachePages.isEmpty() || mMeshProgram == nullptr ||
      !mMeshProgram->isLinked()) {
    return;
  }
  // Drain small completed pages together, bounded by both work and wall time,
  // rather than leaving the upload queue limited to one page per painted frame.
  QElapsedTimer uploadBudget;
  uploadBudget.start();
  lichtfeld::UploadDrainBudget batch;
  while (!mScene->mPendingMeshCachePages.isEmpty()) {
    const auto &next = mScene->mPendingMeshCachePages.constFirst();
    const auto nextBytes = static_cast<std::uint64_t>(next.vertices.size()) * sizeof(MeshVertex) +
        static_cast<std::uint64_t>(next.indices.size()) * sizeof(quint32);
    if (!batch.permits(nextBytes, static_cast<std::uint64_t>(uploadBudget.nsecsElapsed()))) break;
    MeshCachePage page = mScene->mPendingMeshCachePages.takeFirst();
    batch.recordPage(nextBytes);
    auto ramReservation = mScene->resourceMeshPageReservations.take(page.nodeId);
    const bool alreadyResident = std::any_of(
        mScene->mFullResolutionMeshGpuChunks.cbegin(),
        mScene->mFullResolutionMeshGpuChunks.cend(),
        [&page](const FullResolutionMeshGpuChunk &chunk) {
          return chunk.nodeId == page.nodeId;
        });
    if (!alreadyResident && page.nodeId >= 0 &&
        page.nodeId < mScene->mMeshCache.nodes.size()) {
      const qsizetype vertexBytes =
          page.vertices.size() * static_cast<qsizetype>(sizeof(MeshVertex));
      const qsizetype indexBytes =
          page.indices.size() * static_cast<qsizetype>(sizeof(quint32));
      const qsizetype byteCount = vertexBytes + indexBytes;
      trimHiddenPageCaches(byteCount);
      evictMeshCacheUntilFits(byteCount);
      updateManagedResourceUsage();
      auto gpuReservation = mResources->createReservation();
      if (byteCount > sharedPageGpuBudget() - mScene->mMeshCacheResidentBytes ||
          !gpuReservation->tryResize(0, byteCount)) {
        if (meshPagingQaEnabled())
          logMeshPagingQa(MeshPagingQaEvent::Reject, mScene->mMeshCache, mScene->mDesiredMeshCacheNodes,
                          page.nodeId, byteCount, mScene->mMeshCacheResidentBytes, sharedPageGpuBudget(), "budget");
        mScene->mMeshCacheFailedNodes.insert(page.nodeId);
        continue;
      }
      FullResolutionMeshGpuChunk gpuChunk;
      gpuChunk.nodeId = page.nodeId;
      gpuChunk.indexCount = static_cast<GLsizei>(page.indices.size());
      gpuChunk.byteCount = byteCount;
      gpuChunk.lastUsedFrame = mScene->mMeshCacheFrameSerial;
      const MeshCacheNode &node = mScene->mMeshCache.nodes.at(page.nodeId);
      gpuChunk.boundsMinimum = node.boundsMinimum;
      gpuChunk.boundsMaximum = node.boundsMaximum;
      while (glGetError() != GL_NO_ERROR) {
      }
      glGenVertexArrays(1, &gpuChunk.vertexArray);
      glGenBuffers(1, &gpuChunk.vertexBuffer);
      glGenBuffers(1, &gpuChunk.indexBuffer);
      glBindVertexArray(gpuChunk.vertexArray);
      glBindBuffer(GL_ARRAY_BUFFER, gpuChunk.vertexBuffer);
      glBufferData(GL_ARRAY_BUFFER, vertexBytes, page.vertices.constData(),
                   GL_STATIC_DRAW);
      glEnableVertexAttribArray(0);
      glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(MeshVertex),
                            nullptr);
      glEnableVertexAttribArray(1);
      glVertexAttribPointer(
          1, 3, GL_FLOAT, GL_FALSE, sizeof(MeshVertex),
          reinterpret_cast<const void *>(offsetof(MeshVertex, red)));
      glEnableVertexAttribArray(2);
      glVertexAttribPointer(
          2, 3, GL_FLOAT, GL_FALSE, sizeof(MeshVertex),
          reinterpret_cast<const void *>(offsetof(MeshVertex, normalX)));
      glEnableVertexAttribArray(3);
      glVertexAttribPointer(
          3, 2, GL_FLOAT, GL_FALSE, sizeof(MeshVertex),
          reinterpret_cast<const void *>(offsetof(MeshVertex, textureU)));
      glEnableVertexAttribArray(4);
      glVertexAttribPointer(
          4, 1, GL_FLOAT, GL_FALSE, sizeof(MeshVertex),
          reinterpret_cast<const void *>(offsetof(MeshVertex, textureWeight)));
      glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gpuChunk.indexBuffer);
      glBufferData(GL_ELEMENT_ARRAY_BUFFER, indexBytes, page.indices.constData(),
                   GL_STATIC_DRAW);
      const GLenum uploadError = glGetError();
      if (uploadError == GL_NO_ERROR) {
        mScene->mMeshCacheResidentBytes += byteCount;
        mScene->mFullResolutionMeshGpuChunks.append(gpuChunk);
      } else {
        if (meshPagingQaEnabled())
          logMeshPagingQa(MeshPagingQaEvent::Reject, mScene->mMeshCache, mScene->mDesiredMeshCacheNodes,
                          page.nodeId, byteCount, mScene->mMeshCacheResidentBytes, sharedPageGpuBudget(), "gl-error");
        glDeleteBuffers(1, &gpuChunk.indexBuffer);
        glDeleteBuffers(1, &gpuChunk.vertexBuffer);
        glDeleteVertexArrays(1, &gpuChunk.vertexArray);
        mScene->mMeshCacheFailedNodes.insert(page.nodeId);
        mScene->mMeshCacheError =
            QCoreApplication::translate("Workbench", "GPU memory could not accept mesh-cache node %1.")
                .arg(page.nodeId);
      }
      glBindBuffer(GL_ARRAY_BUFFER, 0);
      glBindVertexArray(0);
      updateManagedResourceUsage();
      if (meshPagingQaEnabled() && uploadError == GL_NO_ERROR)
        logMeshPagingQa(MeshPagingQaEvent::Upload, mScene->mMeshCache, mScene->mDesiredMeshCacheNodes,
                        page.nodeId, byteCount, mScene->mMeshCacheResidentBytes, sharedPageGpuBudget());
    }
  }
  updateManagedResourceUsage(); // include trailing rejected/duplicate/invalid page releases
  mScene->mUploadedFullResolutionMeshTriangleCount = 0;
  for (const FullResolutionMeshGpuChunk &chunk :
       std::as_const(mScene->mFullResolutionMeshGpuChunks)) {
    mScene->mUploadedFullResolutionMeshTriangleCount += chunk.indexCount / 3;
  }
  requestMissingMeshCachePages();
  updateFrameRefreshPolicy();
  update();
}

void NativeViewport::uploadPendingMesh() {
  if (!mScene->mMeshUploadPending || !mScene->mMeshVertexBuffer.isCreated() ||
      !mScene->mMeshIndexBuffer.isCreated()) {
    return;
  }

  QOpenGLVertexArrayObject::Binder vertexArrayBinder(&mScene->mMeshVertexArray);
  while (glGetError() != GL_NO_ERROR) {}
  mScene->mMeshVertexBuffer.bind();
  const qsizetype vertexBytes =
      mScene->mPendingMeshVertices.size() * static_cast<qsizetype>(sizeof(MeshVertex));
  mScene->mMeshVertexBuffer.allocate(
      mScene->mPendingMeshVertices.isEmpty() ? nullptr
                                     : mScene->mPendingMeshVertices.constData(),
      static_cast<int>(vertexBytes));
  const qint64 allocatedVertexBytes = std::max(0, mScene->mMeshVertexBuffer.size());
  mScene->mMeshVertexBuffer.release();

  mScene->mMeshIndexBuffer.bind();
  const qsizetype indexBytes =
      mScene->mPendingMeshIndices.size() * static_cast<qsizetype>(sizeof(quint32));
  mScene->mMeshIndexBuffer.allocate(
      mScene->mPendingMeshIndices.isEmpty() ? nullptr : mScene->mPendingMeshIndices.constData(),
      static_cast<int>(indexBytes));
  mScene->resourceMeshGpuBytes = allocatedVertexBytes +
      std::max(0, mScene->mMeshIndexBuffer.size());
  const GLenum uploadError = glGetError();
  mScene->mMeshIndexBuffer.release();

  if (uploadError != GL_NO_ERROR || mScene->resourceMeshGpuBytes != vertexBytes + indexBytes) {
    mScene->resourceNeedsReload = true;
    mScene->resourceForcePagedRetry = true;
    mScene->resourceResidentUploadFailed = true;
    mScene->resourceRetryAfterMs = mResourceClock.elapsed();
    mScene->mRenderedMeshIndexCount = 0;
    qWarning().noquote() << QCoreApplication::translate(
        "Workbench", "Insufficient memory for the mesh preview and texture.");
  }

  mScene->mPendingMeshVertices = QVector<MeshVertex>{};
  mScene->mPendingMeshIndices = QVector<quint32>{};
  mScene->mMeshUploadPending = false;
}

void NativeViewport::synchronizeGaussianRenderingAvailability(
    const bool previousAvailability) {
  const bool available = gaussianRenderingAvailable();
  if (available != previousAvailability) {
    emit gaussianRenderingAvailabilityChanged(available);
  }
  if (!available && mScene->mRenderMode == RenderMode::Gaussians) {
    mScene->mRenderMode = RenderMode::Points;
    rebuildRenderedVertices();
    emit renderModeChanged(mScene->mRenderMode);
  }
}

void NativeViewport::drawPointCloud(const QMatrix4x4 &viewProjection, const PhotoDepthPass pass,
                                    const float pixelRatio) {
  const bool depthOnly = pass != PhotoDepthPass::None;
  if (!depthOnly) {
    mInteractionLodActive = false;
    mScene->mProgressiveUploadActive = false;
  }
  if ((mScene->mRenderedPointCount <= 0 &&
       mScene->mFullResolutionPointGpuChunks.isEmpty()) ||
      mPointProgram == nullptr ||
      !mPointProgram->isLinked()) {
    return;
  }

  glEnable(GL_DEPTH_TEST);
  if (depthOnly) {
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
  } else {
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  }
  mPointProgram->bind();
  mPointProgram->setUniformValue("photoDepthPass", int(pass));
  mPointProgram->setUniformValue("viewProjection", viewProjection);
  mPointProgram->setUniformValue("displayScanIntensity", mScene->e57IntensityView?1:0);
  mPointProgram->setUniformValue("selected", mModelSelected ? 1.0F : 0.0F);
  mPointProgram->setUniformValue(
      "pointSize",
      mReviewSupportColors ? 6.0F * float(pixelRatio) : pointPreviewDiameterPixels(pixelRatio));
  {
    QOpenGLVertexArrayObject::Binder vertexArrayBinder(&mScene->mPointVertexArray);
    if (mScene->mRenderedPointCount > 0) {
      if (!depthOnly) noteRenderDiagnosticDraw("draw-points-base", mScene->mRenderedPointCount);
      glDrawArrays(GL_POINTS, 0, static_cast<GLsizei>(mScene->mRenderedPointCount));
    }
  }
  const auto residentChunk = [this](const int nodeId)
      -> FullResolutionGpuChunk * {
    const auto iterator = std::find_if(
        mScene->mFullResolutionPointGpuChunks.begin(),
        mScene->mFullResolutionPointGpuChunks.end(),
        [nodeId](const FullResolutionGpuChunk &chunk) {
          return chunk.nodeId == nodeId;
        });
    return iterator == mScene->mFullResolutionPointGpuChunks.end() ? nullptr
                                                            : &(*iterator);
  };
  // isValid() checks the backing file and the entire octree. The index is
  // fixed for this draw pass. Revalidate on the next pass and on each read.
  const bool cacheValid = !mScene->mDesiredPointCacheNodes.isEmpty() &&
                          mScene->mPointCache.isValid();
  QSet<int> drawNodes;
  bool desiredMissing = false;
  for (const int desired : std::as_const(mScene->mDesiredPointCacheNodes)) {
    int nodeId = desired;
    FullResolutionGpuChunk *chunk = residentChunk(nodeId);
    if (chunk == nullptr) {
      desiredMissing = true;
    }
    while (chunk == nullptr && nodeId >= 0 && cacheValid) {
      nodeId = mScene->mPointCache.nodes.at(nodeId).parent;
      chunk = nodeId >= 0 ? residentChunk(nodeId) : nullptr;
    }
    if (chunk != nullptr) {
      drawNodes.insert(chunk->nodeId);
    }
  }
  if(!depthOnly)mScene->mDisplayedPointPages=drawNodes;
  bool hierarchicalLod = false;
  for (const int nodeId : std::as_const(drawNodes)) {
    FullResolutionGpuChunk *chunk = residentChunk(nodeId);
    if (chunk == nullptr) {
      continue;
    }
    chunk->lastUsedFrame = mScene->mPointCacheFrameSerial;
    hierarchicalLod =
        hierarchicalLod ||
        (cacheValid &&
         mScene->mPointCache.nodes.at(nodeId).depth < PointCloudCacheIndex::OctreeDepth);
    glBindVertexArray(chunk->vertexArray);
    if (!depthOnly) noteRenderDiagnosticDraw("draw-points-chunk", chunk->pointCount);
    glDrawArrays(GL_POINTS, 0, chunk->pointCount);
  }
  if (!depthOnly) {
    mInteractionLodActive = hierarchicalLod;
    mScene->mProgressiveUploadActive =
        desiredMissing || mScene->pointReadsActive() || !mScene->mPointCacheReadsInFlight.isEmpty() ||
        !mScene->mPendingPointCachePages.isEmpty();
  }
  glBindVertexArray(0);
  mPointProgram->release();
  glDisable(GL_BLEND);
}

void NativeViewport::drawMesh(const QMatrix4x4 &viewProjection, const PhotoDepthPass pass) {
  const bool depthOnly = pass != PhotoDepthPass::None;
  if (!depthOnly) {
    mInteractionLodActive = false;
    mScene->mProgressiveUploadActive = false;
    mScene->mDrawnFullResolutionMeshTriangleCount = 0;
  }
  if ((mScene->mRenderedMeshIndexCount < 3 &&
       mScene->mFullResolutionMeshGpuChunks.isEmpty()) ||
      mMeshProgram == nullptr || !mMeshProgram->isLinked()) {
    return;
  }

  glEnable(GL_DEPTH_TEST);
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
  glDisable(GL_CULL_FACE);
  mMeshProgram->bind();
  mMeshProgram->setUniformValue("photoDepthPass", int(pass));
  mMeshProgram->setUniformValue("viewProjection", viewProjection);
  mMeshProgram->setUniformValue("model", modelMatrix());
  mMeshProgram->setUniformValue("selected", mModelSelected ? 1.0F : 0.0F);
  mMeshProgram->setUniformValue("cameraPosition", cameraPosition());
  const bool textureEnabled = !depthOnly &&
      mScene->mMeshHasTextureCoordinates && mScene->mMeshTextureReady && mScene->mMeshTexture != 0;
  mMeshProgram->setUniformValue("albedoTexture", 0);
  mMeshProgram->setUniformValue("textureEnabled", textureEnabled);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, textureEnabled ? mScene->mMeshTexture : 0);
  if (mScene->mRenderedMeshIndexCount >= 3 && mScene->mMeshIndexBuffer.isCreated()) {
    QOpenGLVertexArrayObject::Binder vertexArrayBinder(&mScene->mMeshVertexArray);
    mScene->mMeshIndexBuffer.bind();
    if (!depthOnly) noteRenderDiagnosticDraw("draw-mesh-base", mScene->mRenderedMeshIndexCount);
    glDrawElements(GL_TRIANGLES,
                   static_cast<GLsizei>(mScene->mRenderedMeshIndexCount),
                   GL_UNSIGNED_INT, nullptr);
    mScene->mMeshIndexBuffer.release();
  }
  const auto residentChunk = [this](const int nodeId)
      -> FullResolutionMeshGpuChunk * {
    const auto iterator = std::find_if(
        mScene->mFullResolutionMeshGpuChunks.begin(),
        mScene->mFullResolutionMeshGpuChunks.end(),
        [nodeId](const FullResolutionMeshGpuChunk &chunk) {
          return chunk.nodeId == nodeId;
        });
    return iterator == mScene->mFullResolutionMeshGpuChunks.end() ? nullptr
                                                           : &(*iterator);
  };
  QSet<int> drawNodes;
  bool desiredMissing = false;
  for (const int desired : std::as_const(mScene->mDesiredMeshCacheNodes)) {
    int nodeId = desired;
    FullResolutionMeshGpuChunk *chunk = residentChunk(nodeId);
    if (chunk == nullptr) {
      desiredMissing = true;
    }
    while (chunk == nullptr && nodeId >= 0 && pagedMeshAvailable()) {
      nodeId = mScene->mMeshCache.nodes.at(nodeId).parent;
      chunk = nodeId >= 0 ? residentChunk(nodeId) : nullptr;
    }
    if (chunk != nullptr) {
      drawNodes.insert(chunk->nodeId);
    }
  }
  bool hierarchicalLod = false;
  for (const int nodeId : std::as_const(drawNodes)) {
    FullResolutionMeshGpuChunk *chunk = residentChunk(nodeId);
    if (chunk == nullptr) {
      continue;
    }
    chunk->lastUsedFrame = mScene->mMeshCacheFrameSerial;
    hierarchicalLod =
        hierarchicalLod ||
        (pagedMeshAvailable() && !mScene->mMeshCache.nodes.at(nodeId).isLeaf());
    glBindVertexArray(chunk->vertexArray);
    if (!depthOnly) noteRenderDiagnosticDraw("draw-mesh-chunk", chunk->indexCount);
    glDrawElements(GL_TRIANGLES, chunk->indexCount, GL_UNSIGNED_INT, nullptr);
    if (!depthOnly) mScene->mDrawnFullResolutionMeshTriangleCount += chunk->indexCount / 3;
  }
  glBindVertexArray(0);
  if (!depthOnly) {
    mInteractionLodActive = hierarchicalLod;
    mScene->mProgressiveUploadActive =
        desiredMissing || !mScene->mMeshCacheReadsInFlight.isEmpty() ||
        !mScene->mPendingMeshCachePages.isEmpty();
  }
  glBindTexture(GL_TEXTURE_2D, 0);
  mMeshProgram->release();
}

void NativeViewport::drawTrainingPointCloud(
    const QMatrix4x4 &viewProjection, const PhotoDepthPass pass, const float pixelRatio) {
  const GLsizei drawCount = mTrainingGpuPreview.pointCount();
  const GLuint vertexArray = mTrainingGpuPreview.activeVertexArray();
  if (drawCount <= 0 || vertexArray == 0 || mPointProgram == nullptr ||
      !mPointProgram->isLinked()) {
    return;
  }

  glEnable(GL_DEPTH_TEST);
  glDepthMask(GL_TRUE);
  if (pass == PhotoDepthPass::None) {
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  } else {
    glDisable(GL_BLEND);
  }
  mPointProgram->bind();
  mPointProgram->setUniformValue("photoDepthPass", int(pass));
  mPointProgram->setUniformValue("viewProjection", viewProjection);
  mPointProgram->setUniformValue("displayScanIntensity", mScene->e57IntensityView?1:0);
  mPointProgram->setUniformValue("selected", mModelSelected ? 1.0F : 0.0F);
  mPointProgram->setUniformValue(
      "pointSize",
      pointPreviewDiameterPixels(pixelRatio));
  glBindVertexArray(vertexArray);
  // The shared VAO advances its attributes per Gaussian instance for the
  // splat renderer. Point rendering consumes the same GPU memory per vertex,
  // so temporarily switch position/color back to a per-vertex rate.
  glVertexAttribDivisor(0, 0);
  glVertexAttribDivisor(1, 0);
  if (pass == PhotoDepthPass::None) noteRenderDiagnosticDraw("draw-training-points", drawCount);
  glDrawArrays(GL_POINTS, 0, drawCount);
  glVertexAttribDivisor(0, 1);
  glVertexAttribDivisor(1, 1);
  glBindVertexArray(0);
  mPointProgram->release();
  glDisable(GL_BLEND);
}

int NativeViewport::effectiveShDegree() const {
  if (trainingGpuPreviewForScene() && mTrainingGpuPreview.hasFrame()) return -1;
  const int available = mScene->gaussianGpu.shDegree();
  return mMaximumShDegree < 0 ? available : std::min(available, mMaximumShDegree);
}

void NativeViewport::setMaximumShDegree(int degree) {
  mMaximumShDegree = std::clamp(degree, -1, 4);
  update(); // uniforms only: no worker reset, vertex rebuild, or SH upload
}

void NativeViewport::setLichtFeldTrainingPreviewEnabled(bool enabled) {
  if (mLichtFeldTrainingPreviewEnabled == enabled) return;
  mLichtFeldTrainingPreviewEnabled = enabled;
  // This choice is process-local and never reaches the optimizer or a model.
  update();
  emit viewportPresentationChanged();
}

NativeViewport::TrainingProjection NativeViewport::trainingProjection(
    const QMatrix4x4 &projection, bool ipc) const {
  if (!mLichtFeldTrainingPreviewEnabled || !mProcessingActive ||
      mProcessingStage != QStringLiteral("train") || !mProcessingPreviewVisible ||
      mScene != mProcessingScene || mProcessingPreviewPaused || mRenderingInactiveScene ||
      mCapturingProcessingReferenceImage) return TrainingProjection::Native;
  if (mScene->mRenderMode != RenderMode::Gaussians ||
      (!ipc && (!mScene->mHasGaussianAttributes || mScene->mRenderedPointCount <= 0)))
    return TrainingProjection::Waiting;
  if (!ipc && mScene->mHasSurfelAttributes) return TrainingProjection::Surfel;
  if (mScene->mQualityMip.enabled) return TrainingProjection::FullMip;
  // Only an axis-aligned pinhole or orthographic projection is in this port's
  // contract. In particular, keep the native path for calibrated skew rather
  // than silently substituting a diagonal K. Off-centre cx/cy are supported.
  const bool projectiveRow = projection(3, 0) == 0.F && projection(3, 1) == 0.F &&
      (mOrthographic ? projection(3, 2) == 0.F && projection(3, 3) == 1.F
                     : projection(3, 2) == -1.F && projection(3, 3) == 0.F &&
                           projection(0, 3) == 0.F && projection(1, 3) == 0.F);
  if (!projectiveRow || projection(0, 1) != 0.F || projection(1, 0) != 0.F ||
      !std::isfinite(projection(0, 0)) || projection(0, 0) <= 0.F ||
      !std::isfinite(projection(1, 1)) || projection(1, 1) <= 0.F ||
      !std::isfinite(projection(0, 2)) || !std::isfinite(projection(1, 2)) ||
      (mOrthographic && (projection(0, 2) != 0.F || projection(1, 2) != 0.F)))
    return TrainingProjection::Unsupported;
  return TrainingProjection::LichtFeld;
}

QString NativeViewport::trainingProjectionDetail() const {
  if (!mLichtFeldTrainingPreviewEnabled) return {};
  const bool ipc = trainingGpuPreviewForScene() && mTrainingGpuPreview.hasFrame();
  switch (trainingProjection(projectionMatrix(), ipc)) {
    case TrainingProjection::Native: return {};
    case TrainingProjection::Surfel:
      return QCoreApplication::translate("Workbench", "原生 2DGS 表面元投影 · 周期快照");
    case TrainingProjection::FullMip:
      return QCoreApplication::translate("Workbench", "保留原生 Full Mip-Splatting 预览");
    case TrainingProjection::Unsupported:
      return QCoreApplication::translate("Workbench", "此相机投影不支持实验路径 · 使用原生预览");
    case TrainingProjection::LichtFeld:
      if (mLichtFeldTrainingProgramFailed)
        return QCoreApplication::translate("Workbench", "LichtFeld 着色器不可用 · 使用原生预览");
      if (mLichtFeldTrainingProgram)
        return QCoreApplication::translate("Workbench", ipc
            ? AppLanguage::source("LichtFeld 投影（实验） · GPU 共享预览")
            : AppLanguage::source("LichtFeld 投影（实验） · 周期快照"));
      [[fallthrough]];
    case TrainingProjection::Waiting:
      return QCoreApplication::translate("Workbench", "等待兼容的 3DGS 高斯训练画面");
  }
  return {};
}

QOpenGLShaderProgram *NativeViewport::lichtFeldTrainingProgram() {
  // Called on the viewport's GL thread and only after an explicit opt-in. A
  // missing or rejected experimental shader cannot invalidate the legacy one.
  if (mLichtFeldTrainingProgramFailed) return nullptr;
  if (mLichtFeldTrainingProgram) return mLichtFeldTrainingProgram.get();
  QFile source(QStringLiteral(":/shaders/lichtfeld_preview_footprint.glsl"));
  auto candidate = std::make_unique<QOpenGLShaderProgram>();
  if (!source.open(QIODevice::ReadOnly) ||
      !candidate->addShaderFromSourceCode(QOpenGLShader::Vertex,
          QByteArray("#version 330 core\n#define GSW_LICHTFELD_TRAINING_FOOTPRINT\n") +
          source.readAll() + '\n' + mGaussianVertexBody) ||
      !candidate->addShaderFromSourceCode(QOpenGLShader::Fragment, mGaussianFragmentSource) ||
      !candidate->link()) {
    mLichtFeldTrainingProgramFailed = true;
    qWarning() << "LichtFeld training projection shader unavailable:" << candidate->log().left(2048);
    return nullptr;
  }
  mLichtFeldTrainingProgram = std::move(candidate);
  return mLichtFeldTrainingProgram.get();
}

void NativeViewport::releaseLichtFeldTrainingProgram() {
  if (!mLichtFeldTrainingProgram) return;
  auto *previous = QOpenGLContext::currentContext();
  auto *previousSurface = previous ? previous->surface() : nullptr;
  auto *owner = context();
  if (owner && owner->isValid() && previous != owner) makeCurrent();
  mLichtFeldTrainingProgram.reset();
  if (owner && previous != owner && QOpenGLContext::currentContext() == owner) {
    doneCurrent();
    if (previous && previous->isValid() && previousSurface) previous->makeCurrent(previousSurface);
  }
}

void NativeViewport::drawGaussianCloud(const QMatrix4x4 &view,
    const QMatrix4x4 &projection, const PhotoDepthPass pass, const QSize &raster,
    const bool orthographic, const GLuint exterior) {
  // File-based live previews use the same validated per-snapshot attributes as
  // saved scenes. Only an actual IPC frame bypasses that file-owned contract.
  const bool ipcPreview = (trainingGpuPreviewForScene() && mTrainingGpuPreview.hasFrame());
  const bool depthOnly = pass != PhotoDepthPass::None;
  const qsizetype drawCount =
      ipcPreview ? mTrainingGpuPreview.pointCount() : mScene->mRenderedPointCount;
  if (drawCount <= 0 || mGaussianProgram == nullptr ||
      !mGaussianProgram->isLinked()) {
    return;
  }

  QOpenGLShaderProgram *program = mGaussianProgram;
  if (trainingProjection(projection, ipcPreview) == TrainingProjection::LichtFeld) {
    if (auto *candidate = lichtFeldTrainingProgram()) program = candidate;
  }
  if (!program->bind()) {
    if (program == mGaussianProgram) return;
    mLichtFeldTrainingProgramFailed = true;
    mLichtFeldTrainingProgram.reset();
    program = mGaussianProgram;
    if (!program->bind()) return;
  }
  const bool lichtFeld = program != mGaussianProgram;
  const qreal ratio = devicePixelRatioF();
  // Keep sorted Gaussian blending, but respect depth already written by the
  // physical reference axes and opaque models. Gaussian fragments still do
  // not write depth, so their back-to-front compositing remains unchanged.
  glEnable(GL_DEPTH_TEST);
  glDepthMask(depthOnly ? GL_TRUE : GL_FALSE);
  if (pass == PhotoDepthPass::WeakSupport) {
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_ONE, GL_ONE);
  } else if (depthOnly) {
    glDisable(GL_BLEND);
  } else {
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  }
  const bool indexed = !ipcPreview && mScene->indexedGaussians;
  program->setUniformValue("photoDepthPass", int(pass));
  program->setUniformValue("photoStrongDepth", 6);
  program->setUniformValue("photoWeakSeed", 7);
  program->setUniformValue("photoExterior", 0);
  program->setUniformValue("exteriorPixel", exterior
      ? QVector2D(1.F / raster.width(), 1.F / raster.height()) : QVector2D());
  if (exterior) {
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, exterior);
  }
  program->setUniformValue("indexedAttributes", indexed);
  program->setUniformValue("surfelRendering", !ipcPreview && mScene->mHasSurfelAttributes);
  program->setUniformValue("fullMipFilter",
      mScene->mQualityMip.appliesToRasterFrame(ipcPreview, mScene->mHasSurfelAttributes));
  program->setUniformValue("gaussianAttributes", 2);
  program->setUniformValue("gaussianOrder", 3);
  program->setUniformValue("gaussianSh", 4);
  program->setUniformValue("shDegree", depthOnly ? -1 : effectiveShDegree());
  program->setUniformValue("shCoefficientCount", mScene->gaussianGpu.shCoefficientCount());
  const QMatrix4x4 inverseView = view.inverted();
  program->setUniformValue("shCameraPosition", inverseView.map(QVector3D()));
  program->setUniformValue("shParallelDirection", inverseView.mapVector(QVector3D(0, 0, -1)).normalized());
  program->setUniformValue("shOrthographic", orthographic);
  program->setUniformValue("view", view);
  program->setUniformValue("selected",
                                    mModelSelected ? 1.0F : 0.0F);
  program->setUniformValue("projection", projection);
  program->setUniformValue("viewportPixels", depthOnly ? QVector2D(raster.width(), raster.height())
      : QVector2D(float(width() * ratio), float(height() * ratio)));
  if (ipcPreview) {
    glBindVertexArray(mTrainingGpuPreview.activeVertexArray());
    if (!depthOnly)
      noteRenderDiagnosticDraw(lichtFeld ? "draw-lichtfeld-ipc-gaussians" : "draw-ipc-gaussians", drawCount);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4,
                          static_cast<GLsizei>(drawCount));
    glBindVertexArray(0);
  } else if (indexed) {
    mScene->gaussianGpu.bind();
    if (!depthOnly)
      noteRenderDiagnosticDraw(lichtFeld ? "draw-lichtfeld-indexed-gaussians" : "draw-indexed-gaussians", drawCount);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(drawCount));
    mScene->gaussianGpu.unbind();
  } else {
    mScene->gaussianGpu.bindTextures();
    QOpenGLVertexArrayObject::Binder vertexArrayBinder(&mScene->mGaussianVertexArray);
    if (!depthOnly)
      noteRenderDiagnosticDraw(lichtFeld ? "draw-lichtfeld-compatibility-gaussians" : "draw-compatibility-gaussians", drawCount);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4,
                          static_cast<GLsizei>(drawCount));
    mScene->gaussianGpu.unbindTextures();
  }
  if (exterior) glBindTexture(GL_TEXTURE_2D, 0);
  program->release();
  glDisable(GL_BLEND);
  glDepthMask(GL_TRUE);
  glEnable(GL_DEPTH_TEST);
}

void NativeViewport::drawInfiniteGrid(const QMatrix4x4 &viewProjection) {
  if (!mViewportGridSettings.gridVisible && !mViewportGridSettings.axesVisible) return;
  if (!mGridShaderReady || mGridProgram == nullptr ||
      !mGridProgram->isLinked() || !mGridVertexArray.isCreated()) {
    return;
  }

  glDisable(GL_DEPTH_TEST);
  glDepthMask(GL_FALSE);
  glEnable(GL_BLEND);
  glEnable(GL_MULTISAMPLE);
  // These shaders emit straight RGB, but the QOpenGLWidget framebuffer is
  // presented/captured as premultiplied RGBA. Keep the opaque backdrop alpha
  // opaque: applying SRC_ALPHA to alpha as well would produce 1-a+a*a and
  // make Qt unpremultiply bright day-grid pixels into saturated colours.
  // RGB blending is unchanged; only the alpha-channel source factor differs.
  glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA,
                      GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  glLineWidth(1.0F);
  mGridProgram->bind();
  const auto referenceMapping=sceneDisplayTransform(coordinateReferenceScene(),*mScene);
  const auto referenceOffset=referenceMapping.inverted().mapVector(viewMatrix().row(2).toVector3D()).normalized();
  const ReferenceGridPlane plane = referenceGridPlane({std::atan2(referenceOffset.x(),referenceOffset.y())*180.F/kPi,
      std::asin(std::clamp(referenceOffset.z(),-1.F,1.F))*180.F/kPi},mOrthographic);
  auto grid = referenceGridFrame(plane);
  grid.axisU=referenceMapping.mapVector(grid.axisU).normalized();
  grid.axisV=referenceMapping.mapVector(grid.axisV).normalized();
  grid.normal=referenceMapping.mapVector(grid.normal).normalized();
  const QVector3D gridPlaneOrigin = gridOrigin(plane);
  const QVector3D relativeCamera = cameraPosition() - gridPlaneOrigin;
  Q_UNUSED(viewProjection);
  bool invertible = false;
  const QMatrix4x4 projection = projectionMatrix();
  const QMatrix4x4 inverseProjection = projection.inverted(&invertible);
  if (!invertible) {
    mGridProgram->release();
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    return;
  }
  const QMatrix4x4 inverseView = viewMatrix().inverted();
  QMatrix3x3 inverseRotation;
  QMatrix3x3 planeBasis;
  for (int row = 0; row < 3; ++row) {
    for (int column = 0; column < 3; ++column)
      inverseRotation(row, column) = inverseView(row, column);
    planeBasis(row, 0) = grid.axisU[row];
    planeBasis(row, 1) = grid.axisV[row];
    planeBasis(row, 2) = grid.normal[row];
  }
  const QVector3D cameraInPlane(
      QVector3D::dotProduct(relativeCamera, grid.axisU),
      QVector3D::dotProduct(relativeCamera, grid.axisV),
      QVector3D::dotProduct(relativeCamera, grid.normal));
  const auto configuredSteps = displayGridSteps(mViewportGridSettings);
  std::array<GLfloat, blender_grid::StepCount> steps;
  if (configuredSteps) steps = *configuredSteps;
  else steps.fill(1.0F); // Axes remain safe; an invalid periodic grid is not drawn.
  std::array<QVector2D, blender_grid::StepCount> phases;
  for (int level = 0; level < blender_grid::StepCount; ++level) {
    phases[level] = QVector2D(
        static_cast<float>(std::remainder(static_cast<double>(cameraInPlane.x()), static_cast<double>(steps[level]))),
        static_cast<float>(std::remainder(static_cast<double>(cameraInPlane.y()), static_cast<double>(steps[level]))));
  }
  mGridProgram->setUniformValue("inverseProjection", inverseProjection);
  mGridProgram->setUniformValue("inverseViewRotation", inverseRotation);
  mGridProgram->setUniformValue("planeBasis", planeBasis);
  mGridProgram->setUniformValue("cameraPlanePosition", cameraInPlane);
  mGridProgram->setUniformValueArray("gridSteps", steps.data(), blender_grid::StepCount, 1);
  mGridProgram->setUniformValueArray("gridPhase", phases.data(), blender_grid::StepCount);
  mGridProgram->setUniformValue("gridDistance", static_cast<float>(std::min(
      static_cast<double>(mDistance) * 8.0, static_cast<double>(std::numeric_limits<float>::max()) / 16.0)));
  mGridProgram->setUniformValue("gridLineSize", static_cast<float>(std::max(devicePixelRatioF() - 1.0, 0.0) * 0.5));
  mGridProgram->setUniformValue("isOrthographic", mOrthographic ? 1 : 0);
  mGridProgram->setUniformValue("showGrid", mViewportGridSettings.gridVisible && configuredSteps ? 1 : 0);
  mGridProgram->setUniformValue("showAxes", mViewportGridSettings.axesVisible ? 1 : 0);
  mGridProgram->setUniformValue("fixedGrid", mViewportGridSettings.spacingMode == ViewportGridSettings::SpacingMode::Fixed ? 1 : 0);
  mGridProgram->setUniformValue("gridDensity", static_cast<float>(mViewportGridSettings.density));
  mGridProgram->setUniformValue("gridSubdivisions", mViewportGridSettings.subdivisions);
  mGridProgram->setUniformValue("gridColor", lightViewport()
      ? QVector4D(0.33F, 0.33F, 0.33F, 0.18F)
      : QVector4D(0.50F, 0.50F, 0.50F, 0.28F));
  mGridProgram->setUniformValue("gridEmphasisColor", lightViewport()
      ? QVector4D(0.26F, 0.26F, 0.26F, 0.28F)
      : QVector4D(0.62F, 0.62F, 0.62F, 0.45F));
  mGridProgram->setUniformValue("axisUColor", QVector4D(grid.axisUColor, 0.72F));
  mGridProgram->setUniformValue("axisVColor", QVector4D(grid.axisVColor, 0.72F));
  QOpenGLVertexArrayObject::Binder vertexArrayBinder(&mGridVertexArray);
  glDrawArrays(GL_TRIANGLES, 0, 3);
  mGridProgram->release();
  glDisable(GL_BLEND);
  glDepthMask(GL_TRUE);
  glEnable(GL_DEPTH_TEST);
}

void NativeViewport::enterEvent(QEnterEvent *event) {
  mPointerPosition = event->position();
  if (mMode == InteractionMode::Brush && !mTemporaryOrbitActive) {
    mBrushCursorPosition = event->position();
    mBrushCursorVisible = true;
    update();
  }
  QOpenGLWidget::enterEvent(event);
}

void NativeViewport::leaveEvent(QEvent *event) {
  if (mBrushCursorVisible) {
    mBrushCursorVisible = false;
    update();
  }
  if (!mNavigationInteractionActive &&
      mNavigationHover.part != NavigationGizmoPart::None) {
    mNavigationHover = {};
    setToolTip({});
    setCursor(defaultInteractionCursor(mMode));
    update();
  }
  if (!mModelDragActive &&
      (mTransformGizmoHover.isValid() || mTransformToolHover >= 0)) {
    mTransformGizmoHover = {};
    mTransformToolHover = -1;
    setToolTip({});
    setCursor(defaultInteractionCursor(mMode));
    update();
  }
  QOpenGLWidget::leaveEvent(event);
}

void NativeViewport::mouseDoubleClickEvent(QMouseEvent *event) {
  if (mEditToolsLocked && event->button() == Qt::LeftButton && event->modifiers() == Qt::NoModifier) {
    mObservationDragActive = false;
    mPressedButtons = Qt::NoButton;
    const auto navigationHit = hitTestNavigationGizmo(navigationGizmo(), event->position());
    mCameraCardPress = -1;
    if (navigationHit.part == NavigationGizmoPart::None && !mNavigationInteractionActive) {
      const auto index = cameraCardAt(event->position());
      if (highlightCameraPhoto(index)) emit cameraCardActivated(index, true);
      else (void)centerObservationAt(event->position());
    }
    event->accept();
    return;
  }
  QOpenGLWidget::mouseDoubleClickEvent(event);
}

void NativeViewport::mousePressEvent(QMouseEvent *event) {
  mBlankClickPending = false;
  mPointerPosition = event->position();
  if (mModelDragActive) {
    if (event->button() == Qt::LeftButton) {
      updateModelTransform(event->position(), event->modifiers());
      finishModelTransform(true);
      event->accept();
      return;
    }
    if (event->button() == Qt::RightButton) {
      finishModelTransform(false);
      event->accept();
      return;
    }
    if (event->button() == Qt::MiddleButton && !mTrackballRotation) {
      const QVector3D pivot = mGroupPivot;
      const auto center = projectPoint(pivot, viewProjectionMatrix());
      int closestAxis = -1;
      qreal closestDistance = std::numeric_limits<qreal>::max();
      if (center.has_value()) {
        for (int axisIndex = 0; axisIndex < 3; ++axisIndex) {
          QVector3D axis;
          axis[axisIndex] = 1.0F;
          const auto endpoint = projectPoint(
              pivot + axis * std::max(mScene->editRadius(), 1.0F),
              viewProjectionMatrix());
          if (!endpoint.has_value()) {
            continue;
          }
          const QPointF direction = *endpoint - *center;
          const qreal lengthSquared = direction.x() * direction.x() +
                                      direction.y() * direction.y();
          if (lengthSquared <= 1.0e-8) {
            continue;
          }
          const QPointF offset = event->position() - *center;
          const qreal projection =
              (offset.x() * direction.x() + offset.y() * direction.y()) /
              lengthSquared;
          const QPointF nearest = *center + direction * projection;
          const qreal distance = QLineF(nearest, event->position()).length();
          if (distance < closestDistance) {
            closestDistance = distance;
            closestAxis = axisIndex;
          }
        }
      }
      if (closestAxis >= 0) {
        applyTransformConstraint(
            closestAxis, event->modifiers().testFlag(Qt::ShiftModifier));
      }
      event->accept();
      return;
    }
  }
  if (!mEditToolsLocked && event->button() == Qt::LeftButton && selectableModelAvailable()) {
    const int tool = hitTestTransformToolStrip(transformToolStrip(),
                                               event->position());
    if (tool >= 0) {
      activateTransformToolAt(tool);
      event->accept();
      return;
    }
    if (mModelSelected &&
        hitTestNavigationGizmo(navigationGizmo(), event->position()).part == NavigationGizmoPart::None &&
        !event->modifiers().testFlag(Qt::ControlModifier) &&
        !event->modifiers().testFlag(Qt::ShiftModifier)) {
      const TransformGizmoHandle handle = hitTestTransformGizmo(
          modelTransformGizmo(), event->position(), mTransformGizmoMode);
      if (handle.isValid()) {
        beginTransformGizmoDrag(handle, event->position(), event->modifiers());
        event->accept();
        return;
      }
    }
  }
  updateNavigationGizmoHover(event->position());
  if (isTrimInteractionMode(mMode) &&
      isTemporaryOrbitShortcut(event->button(), event->modifiers())) {
    mTemporaryOrbitActive = true;
    mSelectionGestureActive = false;
    mSelectionPath.clear();
    mBrushCursorVisible = false;
    mPressedButtons = event->buttons();
    mLastMousePosition = event->position().toPoint();
    setCursor(Qt::ClosedHandCursor);
    setToolTip(QCoreApplication::translate("Workbench", "Ctrl + 左键：旋转视角"));
    update();
    event->accept();
    return;
  }
  if (event->button() == Qt::LeftButton) {
    mTemporaryOrbitActive = false;
  }
  if (event->button() == Qt::LeftButton &&
      mNavigationHover.part != NavigationGizmoPart::None) {
    mNavigationInteractionActive = true;
    mNavigationDragging = false;
    mNavigationPress = mNavigationHover;
    mNavigationPressPosition = event->position().toPoint();
    mLastMousePosition = mNavigationPressPosition;
    mPressedButtons = Qt::NoButton;
    if (mNavigationPress.part == NavigationGizmoPart::Zoom) {
      setCursor(Qt::SizeVerCursor);
    } else {
      setCursor(Qt::ClosedHandCursor);
    }
    update();
    event->accept();
    return;
  }

  if (!mEditToolsLocked && event->button() == Qt::LeftButton &&
      mMode == InteractionMode::Inspect &&
      (selectableModelAvailable() || mSceneStates.size() > 1)) {
    const QString id = mSceneStates.size() > 1 ? sceneObjectAt(event->position()) :
        modelHitAt(event->position()) ? mScene->id : QString();
    const bool toggle = event->modifiers().testFlag(Qt::ControlModifier);
    const bool extend = event->modifiers().testFlag(Qt::ShiftModifier);
    if (!id.isEmpty() || (mSceneStates.size() == 1 && modelHitAt(event->position()))) {
      QStringList ids = (toggle || extend) ? selectedSceneIds() : QStringList();
      if (toggle && ids.contains(id)) ids.removeAll(id);
      else if (!ids.contains(id)) ids.append(id);
      setSceneSelection(ids, id);
      event->accept();
      return;
    }
    // An empty press can still become an orbit. Do not transiently clear
    // the model, the tree selection or selected points while deciding.
    mBlankClickPending = event->modifiers() == Qt::NoModifier &&
        event->buttons() == Qt::LeftButton &&
        (mModelSelected || mScene->mEditModel.selectedCount() > 0);
  }

  if (mEditToolsLocked && mMode == InteractionMode::Inspect &&
      event->button() == Qt::LeftButton && event->buttons() == Qt::LeftButton &&
      event->modifiers() == Qt::NoModifier) {
    mCameraCardPress = cameraCardAt(event->position());
    if (mCameraCardPress >= 0) {
      mCameraCardPressPosition = event->position();
      event->accept();
      return;
    }
  }
  mPressedButtons = event->buttons();
  mLastMousePosition = event->position().toPoint();
  if (mEditToolsLocked && mMode == InteractionMode::Inspect &&
      event->button() == Qt::LeftButton && event->modifiers() == Qt::NoModifier) {
    // In a calibrated scene the arcs are guides; only Alt deliberately
    // constrains a drag. Free orbit uses the same screen axes at both poles.
    beginObservationRotation(event->position(), !hasPhotoOrbitRig());
  } else if (mEditToolsLocked && mMode == InteractionMode::Inspect &&
             event->button() == Qt::LeftButton && event->modifiers() == Qt::AltModifier) {
    beginObservationRotation(event->position(), true);
  }
  if (mMode == InteractionMode::Brush && !mTemporaryOrbitActive) {
    mBrushCursorPosition = event->position();
    mBrushCursorVisible = true;
  }
  if (event->button() == Qt::LeftButton && !mScene->mSelectionBusy &&
      (mMode == InteractionMode::Rectangle || mMode == InteractionMode::Lasso ||
       mMode == InteractionMode::Brush) &&
      hasEditableScene()) {
    mSelectionGestureActive = true;
    mSelectionStart = event->position();
    mSelectionCurrent = event->position();
    mSelectionPath.clear();
    if (mMode == InteractionMode::Lasso || mMode == InteractionMode::Brush) {
      mSelectionPath.append(event->position());
    }
    update();
  }
  event->accept();
}

void NativeViewport::mouseMoveEvent(QMouseEvent *event) {
  mPointerPosition = event->position();
  if (mBlankClickPending) {
    // Keep the press position until the threshold is crossed, so the
    // first orbit delta includes the whole drag, including small moves.
    if (event->buttons() == Qt::LeftButton && event->modifiers() == Qt::NoModifier &&
        (event->position().toPoint() - mLastMousePosition).manhattanLength() < std::max(1, QApplication::startDragDistance())) {
      event->accept();
      return;
    }
    if (event->buttons() == Qt::NoButton) mPressedButtons = Qt::NoButton;
    mBlankClickPending = false;
  }
  if (mCameraCardPress >= 0) {
    if (event->buttons() == Qt::LeftButton && event->modifiers() == Qt::NoModifier &&
        (event->position() - mCameraCardPressPosition).manhattanLength() < QApplication::startDragDistance()) {
      event->accept();
      return;
    }
    mCameraCardPress = -1;
    mPressedButtons = event->buttons();
    mLastMousePosition = mCameraCardPressPosition.toPoint();
    if (mEditToolsLocked && event->buttons() == Qt::LeftButton && event->modifiers() == Qt::NoModifier)
      beginObservationRotation(mCameraCardPressPosition, !hasPhotoOrbitRig());
  }
  if (mModelDragActive) {
    updateModelTransform(event->position(), event->modifiers());
    event->accept();
    return;
  }
  if (mNavigationInteractionActive) {
    updateNavigationGizmoInteraction(event->position().toPoint());
    event->accept();
    return;
  }

  if (mMode == InteractionMode::Brush && !mTemporaryOrbitActive) {
    mBrushCursorPosition = event->position();
    mBrushCursorVisible = true;
  }
  if (mSelectionGestureActive) {
    mSelectionCurrent = event->position();
    if ((mMode == InteractionMode::Lasso || mMode == InteractionMode::Brush) &&
        (mSelectionPath.isEmpty() ||
         QLineF(mSelectionPath.last(), event->position()).length() >= 2.0)) {
      mSelectionPath.append(event->position());
    }
    update();
    event->accept();
    return;
  }
  if (mPressedButtons == Qt::NoButton) {
    updateTransformGizmoHover(event->position());
    if (mTransformToolHover >= 0 || mTransformGizmoHover.isValid()) {
      if (mNavigationHover.part != NavigationGizmoPart::None) {
        mNavigationHover = {};
        update();
      }
    } else {
      // Help belongs to the specific control under the pointer. The model
      // and background deliberately have no viewport-wide hover instructions.
      updateNavigationGizmoHover(event->position());
    }
    if (mMode == InteractionMode::Brush) {
      update();
      event->accept();
      return;
    }
    QOpenGLWidget::mouseMoveEvent(event);
    return;
  }

  const QPoint current = event->position().toPoint();
  const QPoint delta = current - mLastMousePosition;
  mLastMousePosition = current;
  if (!delta.isNull()) {
    mCameraManipulated = true;
    if (mShowCalibratedPhoto && scenePhotoActive()) mPhotoRevealUntilMs = 0;
    leaveCameraView();
  }

  if (mPressedButtons == Qt::RightButton && event->modifiers() == Qt::NoModifier &&
      mMode == InteractionMode::Inspect && registeredNavigationActive()) {
    mViewSnapTimer->stop();
    if (mPhotoNavigation == PhotoNavigation::Terrain) {
      orbitRegisteredPhoto(QPointF(delta.x(),0));
    } else {
      const float angle = .32F * delta.x();
      mRollDegrees = std::remainder(mRollDegrees + angle,360.F);
    }
    update();
    event->accept();
    return;
  }

  if (mEditToolsLocked && mMode == InteractionMode::Inspect) {
    const bool left = mPressedButtons.testFlag(Qt::LeftButton);
    const bool pan = mPressedButtons.testFlag(Qt::MiddleButton) ||
                     mPressedButtons.testFlag(Qt::RightButton) ||
                     (left && event->modifiers().testFlag(Qt::ControlModifier));
    const bool zoom = left && event->modifiers().testFlag(Qt::ShiftModifier);
    mViewSnapTimer->stop();
    if (pan || zoom) {
      // Modifiers take priority even during a drag. Discard the rotation
      // anchor so resuming orbit cannot jump back to the pre-pan camera.
      mObservationDragActive = false;
      if (pan) panCamera(delta);
      else mDistance = clampViewportDistance(
          mDistance * std::pow(1.008F, static_cast<float>(delta.y())), transformedSceneRadius());
    } else if (left) {
      // Only a fresh press may capture an axis. Crossing an arc or releasing
      // Ctrl/Shift mid-drag must not unexpectedly constrain free navigation.
      if (!mObservationDragActive)
        beginObservationRotation(event->position() - QPointF(delta), false);
      updateObservationRotation(event->position());
    }
    update();
    event->accept();
    return;
  }

  const bool pan =
      !mTemporaryOrbitActive &&
      (mPressedButtons.testFlag(Qt::MiddleButton) ||
       mPressedButtons.testFlag(Qt::RightButton) ||
       (mEditToolsLocked ? event->modifiers().testFlag(Qt::ControlModifier)
                         : event->modifiers().testFlag(Qt::ShiftModifier)));
  if (pan) {
    panCamera(delta);
  } else if (mPressedButtons.testFlag(Qt::LeftButton)) {
    orbitCamera(delta);
  }

  update();
  event->accept();
}

void NativeViewport::mouseReleaseEvent(QMouseEvent *event) {
  if (std::exchange(mBlankClickPending, false) && event->button() == Qt::LeftButton &&
      event->buttons() == Qt::NoButton && event->modifiers() == Qt::NoModifier &&
      mPressedButtons == Qt::LeftButton && mMode == InteractionMode::Inspect &&
      !mEditToolsLocked && !mModelDragActive &&
      (event->position().toPoint() - mLastMousePosition).manhattanLength() < std::max(1, QApplication::startDragDistance())) {
    clearSelection();
  }
  if (event->button() == Qt::LeftButton && mCameraCardPress >= 0) {
    const auto index = std::exchange(mCameraCardPress, qsizetype(-1));
    if (mEditToolsLocked && mMode == InteractionMode::Inspect && event->modifiers() == Qt::NoModifier &&
        index == cameraCardAt(event->position()) &&
        highlightCameraPhoto(index)) emit cameraCardActivated(index, false);
    mPressedButtons = event->buttons();
    event->accept();
    return;
  }
  if (event->button() == Qt::LeftButton && mObservationDragActive) {
    if (!event->modifiers().testFlag(Qt::ControlModifier) &&
        !event->modifiers().testFlag(Qt::ShiftModifier) &&
        !event->buttons().testFlag(Qt::MiddleButton) &&
        !event->buttons().testFlag(Qt::RightButton))
      updateObservationRotation(event->position());
    mObservationDragActive = false;
    update();
  }
  if (event->button() == Qt::LeftButton && mTransformGizmoDragActive) {
    updateModelTransform(event->position(), event->modifiers());
    finishModelTransform(true);
    updateTransformGizmoHover(event->position());
    mPressedButtons = event->buttons();
    event->accept();
    return;
  }
  if (event->button() == Qt::LeftButton && mNavigationInteractionActive) {
    finishNavigationGizmoInteraction();
    mPressedButtons = event->buttons();
    event->accept();
    return;
  }

  if (event->button() == Qt::LeftButton && mSelectionGestureActive) {
    mSelectionCurrent = event->position();
    if ((mMode == InteractionMode::Lasso || mMode == InteractionMode::Brush) &&
        (mSelectionPath.isEmpty() ||
         mSelectionPath.last() != event->position())) {
      mSelectionPath.append(event->position());
    }
    finishSelectionGesture(event->modifiers());
  }
  const bool finishedTemporaryOrbit =
      event->button() == Qt::LeftButton && mTemporaryOrbitActive;
  if (finishedTemporaryOrbit) {
    mTemporaryOrbitActive = false;
  }
  mPressedButtons = event->buttons();
  if (mCameraManipulated && mPressedButtons == Qt::NoButton) {
    mCameraManipulated = false;
    update(); // direction changes are sorted once, immediately before drawing
  }
  if (finishedTemporaryOrbit) {
    if (mMode == InteractionMode::Brush) {
      mBrushCursorPosition = event->position();
      mBrushCursorVisible = true;
    }
    setCursor(defaultInteractionCursor(mMode));
    setToolTip({});
    mNavigationHover = {};
    updateNavigationGizmoHover(event->position());
    update();
  }
  event->accept();
}

void NativeViewport::wheelEvent(QWheelEvent *event) {
  mBlankClickPending = false;
  if (event->modifiers() == Qt::ShiftModifier && mShowCameras && mScene->visible && camerasAvailable()) {
    // Some platforms report a horizontal delta when Shift is held. Accumulate
    // fractional touchpad steps; do not change the orbit, zoom or source view.
    const auto component = [](QPoint d) { return d.y() ? d.y() : d.x(); };
    const int angle = component(event->angleDelta());
    const double ticks = angle ? angle/120. : component(event->pixelDelta())/40.;
    mCameraSizeWheelRemainder += ticks * 5.;
    const int pixels = int(mCameraSizeWheelRemainder);
    mCameraSizeWheelRemainder -= pixels;
    auto &settings = CameraMarkerSettings::instance();
    settings.setSize(settings.size() + pixels);
    event->accept();
    return;
  }
  mCameraSizeWheelRemainder = 0.;
  const float steps = event->angleDelta().y() != 0
      ? static_cast<float>(event->angleDelta().y()) / 120.0F
      : static_cast<float>(event->pixelDelta().y()) / 120.0F;
  zoomCamera(std::pow(0.84F, steps), event->position());
  event->accept();
}

void NativeViewport::zoomCamera(const float factor, const QPointF &cursor) {
  if (!std::isfinite(factor) || factor <= 0 ||
      !std::isfinite(cursor.x()) || !std::isfinite(cursor.y())) return;
  leaveCameraView();
  mViewSnapTimer->stop();
  const auto beforeView = navigationView();
  const auto beforeProjection = navigationProjection();
  mDistance = clampViewportDistance(mDistance * factor, transformedSceneRadius());
  if (mZoomToCursorEnabled) {
    if (const auto target = blenderViewZoomTarget(mTarget, beforeView, beforeProjection,
            navigationView(), navigationProjection(), size(), cursor)) mTarget = *target;
  }
  update();
}

NavigationGizmoLayout NativeViewport::navigationGizmo() const {
  return navigationGizmoLayout(
      viewMatrix(),
      QSizeF(static_cast<qreal>(width()), static_cast<qreal>(height())),
      QFontMetricsF(font()).height());
}

void NativeViewport::updateNavigationGizmoHover(const QPointF &position) {
  const NavigationGizmoHit hit =
      hitTestNavigationGizmo(navigationGizmo(), position);
  const bool hoverChanged = hit != mNavigationHover;
  if (!hoverChanged && hit.part == NavigationGizmoPart::None) {
    return;
  }

  mNavigationHover = hit;
  const auto navigationCursor = [&](const Qt::CursorShape cursor) {
    if (!mNavigationInteractionActive && !mObservationDragActive) setCursor(cursor);
  };
  QString tooltip;
  switch (hit.part) {
  case NavigationGizmoPart::Rotate:
    tooltip = hit.axis == NavigationAxis::None
                  ? QCoreApplication::translate("Workbench", "拖动环绕视图")
                  : QCoreApplication::translate("Workbench", "单击切到 %1 轴正交视图\n拖动环绕，离轴恢复透视")
                        .arg(navigationAxisLabel(hit.axis));
    navigationCursor(Qt::OpenHandCursor);
    break;
  case NavigationGizmoPart::Zoom:
    {
      const ViewportZoomLimits limits =
          viewportZoomLimits(transformedSceneRadius());
      tooltip = QCoreApplication::translate("Workbench", "上下拖动缩放视图\n%1 – %2")
                    .arg(formatViewportDistance(limits.minimumDistance),
                         formatViewportDistance(limits.maximumDistance));
    }
    navigationCursor(Qt::SizeVerCursor);
    break;
  case NavigationGizmoPart::Pan:
    tooltip = QCoreApplication::translate("Workbench", "拖动平移视图");
    navigationCursor(Qt::OpenHandCursor);
    break;
  case NavigationGizmoPart::Camera:
    tooltip = camerasAvailable()
                  ? (mCameraViewActive ? QCoreApplication::translate("Workbench", "返回用户视图")
                                       : QCoreApplication::translate("Workbench", "切换到场景相机视图"))
                  : QCoreApplication::translate("Workbench", "当前场景没有可用相机");
    navigationCursor(camerasAvailable() ? Qt::PointingHandCursor
                                        : Qt::ForbiddenCursor);
    break;
  case NavigationGizmoPart::Projection:
    tooltip =
        mOrthographic
            ? QCoreApplication::translate("Workbench", "切换到透视投影")
            : QCoreApplication::translate("Workbench", "切换到正交投影");
    navigationCursor(Qt::PointingHandCursor);
    break;
  case NavigationGizmoPart::None:
    if (hoverChanged) QToolTip::hideText();
    navigationCursor(defaultInteractionCursor(mMode));
    break;
  }
  setToolTip(tooltip);
  if (hoverChanged) update();
}

void NativeViewport::updateNavigationGizmoInteraction(const QPoint &current) {
  const QPoint totalDelta = current - mNavigationPressPosition;
  if (!mNavigationDragging &&
      totalDelta.manhattanLength() < QApplication::startDragDistance()) {
    return;
  }
  if (!mNavigationDragging) {
    mNavigationDragging = true;
    mViewSnapTimer->stop();
    if (mNavigationPress.part == NavigationGizmoPart::Rotate ||
        mNavigationPress.part == NavigationGizmoPart::Zoom ||
        mNavigationPress.part == NavigationGizmoPart::Pan) {
      leaveCameraView();
    }
  }

  const QPoint delta = current - mLastMousePosition;
  mLastMousePosition = current;
  if (delta.isNull()) {
    return;
  }

  switch (mNavigationPress.part) {
  case NavigationGizmoPart::Rotate: {
    orbitCamera(delta);
    break;
  }
  case NavigationGizmoPart::Zoom:
    mDistance = clampViewportDistance(
        mDistance * std::pow(1.008F, static_cast<float>(delta.y())),
        transformedSceneRadius());
    break;
  case NavigationGizmoPart::Pan:
    panCamera(delta);
    break;
  case NavigationGizmoPart::Camera:
  case NavigationGizmoPart::Projection:
  case NavigationGizmoPart::None:
    break;
  }
  update();
}

void NativeViewport::finishNavigationGizmoInteraction() {
  const NavigationGizmoHit pressed = mNavigationPress;
  const bool dragged = mNavigationDragging;
  mNavigationInteractionActive = false;
  mNavigationDragging = false;
  mNavigationPress = {};

  if (!dragged) {
    if (pressed.part == NavigationGizmoPart::Rotate) {
      setAxisView(pressed.axis);
    } else if (pressed.part == NavigationGizmoPart::Camera) {
      toggleCameraView();
    } else if (pressed.part == NavigationGizmoPart::Projection) {
      leaveCameraView();
      mOrthographic = !mOrthographic;
      update();
    }
  }

  updateNavigationGizmoHover(QPointF(mLastMousePosition));
}

void NativeViewport::setAxisView(const NavigationAxis axis) {
  mObservationDragActive = false;
  const std::optional<OrbitAngles> target = navigationAxisViewAngles(axis);
  if (!target.has_value()) {
    return;
  }

  mViewSnapTimer->stop();
  leaveCameraView();
  // Adapted axis_set_view (Blender v4.5.0 view3d_navigate.cc): with Auto
  // Perspective enabled, a named axis view uses orthographic projection.
  mOrthographic = true;
  mAxisView = axis;
  const float targetYaw =
      shortestEquivalentAngle(mYawDegrees, target->yawDegrees);
  mSnapStartAngles = viewOrbitAngles();
  mSnapTargetAngles = {targetYaw, target->pitchDegrees, 0.0F};
  mViewSnapClock.start();
  mViewSnapTimer->start();
}

bool NativeViewport::prepareCameraOrbit() {
  const bool before = mOrthographic;
  mOrthographic = blenderViewOrbitOrthographic(
      mOrthographic, mAxisView != NavigationAxis::None);
  mAxisView = NavigationAxis::None;
  return before != mOrthographic;
}

void NativeViewport::orbitCamera(const QPoint &delta) {
  if (delta.isNull()) return;
  mViewSnapTimer->stop();
  (void)prepareCameraOrbit();
  if (uprightPhotoOrbit()) {
    orbitRegisteredPhoto(QPointF(delta));
    return;
  }
  // Editing and the navigation gizmo must follow the current screen axes,
  // just like locked observation. World yaw/pitch reverses drags after a
  // rolled/upside-down view and collapses horizontal orbit at the poles.
  const OrbitAngles angles =
      orbitAnglesAfterScreenDrag(viewOrbitAngles(), QPointF(delta));
  mYawDegrees = angles.yawDegrees;
  mPitchDegrees = angles.pitchDegrees;
  mRollDegrees = angles.rollDegrees;
}

void NativeViewport::panCamera(const QPoint &delta) {
  mViewSnapTimer->stop();
  if (const auto target = blenderViewPanTarget(mTarget, navigationView(), navigationProjection(),
          size(), QPointF(delta))) mTarget = *target;
}

void NativeViewport::toggleCameraView() {
  if (mReconstructionReviewOnly) {
    if (mReviewOriginalView) restoreSourceCameraView();
    return;
  }
  if (mCameraViewActive && mStoredCameraView.has_value()) {
    mTarget = mStoredCameraView->target;
    mYawDegrees = mStoredCameraView->yawDegrees;
    mPitchDegrees = mStoredCameraView->pitchDegrees;
    mRollDegrees = mStoredCameraView->rollDegrees;
    mPerspectiveFovDegrees = mStoredCameraView->fovDegrees;
    mFocalAspectCorrection = mStoredCameraView->focalAspectCorrection;
    mDistance =
        clampViewportDistance(mStoredCameraView->distance,
                              transformedSceneRadius());
    mOrthographic = mStoredCameraView->orthographic;
    mAxisView = mStoredCameraView->axisView;
    mOrbitLens = mStoredCameraView->orbitLens;
    mCameraViewActive = false;
    mStoredCameraView.reset();
    update();
    return;
  }
  (void)setSourceCameraView(0);
}

bool NativeViewport::setReconstructionReviewData(const QJsonObject &report) {
  // Never repurpose a viewport containing a user's project/model. The caller
  // creates a separate observation-only instance owned by the review dialog.
  if (!mReconstructionReviewOnly && (!mScene->mScenePath.isEmpty() || !mSceneStates.isEmpty())) return false;
  const auto points = report.value(QStringLiteral("points")).toArray();
  if (points.size() > 12000) return false;
  const auto support = report.value(QStringLiteral("reviewSupport")).toArray();
  if (!support.isEmpty() && (support.size()!=points.size() ||
      std::any_of(support.cbegin(),support.cend(),[](const QJsonValue &v){return v.toInt(-1)<0;})))return false;
  auto cameras = CameraTrajectory::fromReconstructionReview(report);
  if (!cameras.metadataVerified() || cameras.invalidCameraCount() != 0) return false;
  QVector<SceneCoordinate3D> positions;
  for (const auto &value : points) {
    const auto p = value.toArray();
    if (p.size()!=3 || !p[0].isDouble() || !p[1].isDouble() || !p[2].isDouble()) return false;
    SceneCoordinate3D point{p[0].toDouble(), p[1].toDouble(), p[2].toDouble()};
    if (!point.isFinite()) return false;
    positions.append(point);
  }
  mScene->mRequestedScenePath = QStringLiteral("review-reset");
  setScene({}, 0);
  mReconstructionReviewOnly = true;
  mReviewSupportColors = !support.isEmpty();
  mReviewOriginalView.reset();
  mProjectLabel = report.value(QStringLiteral("selectedGroup")).toString();
  mScene->mCameraTrajectory = std::move(cameras);
  ++mScene->mPublishedCameraTrajectoryRevision;
  mScene->mPreviewOnlyScene = true;
  SceneCoordinateInfo coordinates; coordinates.valid = true;
  QList<SceneCoordinate3D> bounds;
  for (const auto &p : positions) bounds.append(p);
  if (!mReviewSupportColors)
    for (const auto &camera : mScene->mCameraTrajectory.cameras()) bounds.append(camera.globalPosition);
  if (!bounds.isEmpty()) {
    coordinates.globalMinimum = coordinates.globalMaximum = bounds.first();
    for (const auto &p : bounds) {
      coordinates.globalMinimum.x=std::min(coordinates.globalMinimum.x,p.x); coordinates.globalMaximum.x=std::max(coordinates.globalMaximum.x,p.x);
      coordinates.globalMinimum.y=std::min(coordinates.globalMinimum.y,p.y); coordinates.globalMaximum.y=std::max(coordinates.globalMaximum.y,p.y);
      coordinates.globalMinimum.z=std::min(coordinates.globalMinimum.z,p.z); coordinates.globalMaximum.z=std::max(coordinates.globalMaximum.z,p.z);
    }
    coordinates.displayShift = coordinates.globalCenter();
  }
  if (!coordinates.displayShift.isFinite() || !std::isfinite(coordinates.globalDiagonal()) ||
      coordinates.globalDiagonal() > double(std::numeric_limits<float>::max()) / 100.) return false;
  mScene->mSceneCoordinates = coordinates;
  for (const auto &p : positions) {
    const auto local=coordinates.localFromGlobal(p); PointCloudVertex vertex;
    vertex.x=local.x();vertex.y=local.y();vertex.z=local.z();
    vertex.sourceIndex=quint32(mScene->mPreviewVertices.size());
    if (mReviewSupportColors) {
      const int views=support.at(vertex.sourceIndex).toInt();
      const QColor color=views==0 ? QColor(196,51,114) : views<3 ? QColor(230,116,16) :
                         views<5 ? QColor(25,147,123) : QColor(40,107,210);
      vertex.red=color.redF(); vertex.green=color.greenF(); vertex.blue=color.blueF();
    }
    mScene->mPreviewVertices.append(vertex);
  }
  mScene->mPreviewPointCount = mScene->mSourceVertexCount = positions.size();
  mScene->mSceneCenter = coordinates.localCenter();
  mScene->mSceneRadius = float(std::max(coordinates.globalDiagonal()*.5, .01));
  forgetPointEdits(mScene.get());
  mScene->mEditModel.reset(positions.size());
  mScene->retainedBounds.reset();
  setEditToolsLocked(true); setShowCameras(true);
  rebuildCameraGeometry(); rebuildRenderedVertices(); resetCamera(); update();
  return true;
}

bool NativeViewport::focusReviewRegion(const QJsonObject &region) {
  if (!mReconstructionReviewOnly || !mReviewSupportColors) return false;
  const auto center=region["center"].toArray();
  const double radius=region["radius"].toDouble(-1.);
  if (center.size()!=3 || !std::isfinite(radius) || radius<0. ||
      !std::all_of(center.cbegin(),center.cend(),[](const QJsonValue &v){return v.isDouble();})) return false;
  const auto local=mScene->mSceneCoordinates.localFromGlobal(
      {center[0].toDouble(),center[1].toDouble(),center[2].toDouble()});
  if (!std::isfinite(local.lengthSquared())) return false;
  restoreSourceCameraView();
  mViewSnapTimer->stop();
  mTarget=local;
  const float size=float(radius*mScene->mSceneCoordinates.displayScale);
  mDistance=clampViewportDistance(std::max(.55F*mScene->mSceneRadius, 4.2F*size),mScene->mSceneRadius);
  update();
  return true;
}

bool NativeViewport::setReviewCameraView(const QString &rowId) {
  if (!mReconstructionReviewOnly) return false;
  const auto &cameras = mScene->mCameraTrajectory.cameras();
  for (qsizetype i=0;i<cameras.size();++i) if(cameras[i].viewId==rowId) {
    beginReviewNavigation();
    QScopedValueRollback<bool> authorized(mReviewCameraAuthorized,true);
    return setSourceCameraView(i);
  }
  return false;
}

void NativeViewport::beginReviewNavigation() {
  if (!mReconstructionReviewOnly) return;
  mViewSnapTimer->stop();
  if (!mReviewOriginalView) mReviewOriginalView=currentProcessingView();
}

void NativeViewport::restoreSourceCameraView() {
  if (mReconstructionReviewOnly && mReviewOriginalView) {
    mViewSnapTimer->stop(); restoreProcessingView(*mReviewOriginalView);
    mReviewOriginalView.reset(); mCameraViewActive=false; mStoredCameraView.reset();
    mSourceCameraIntrinsics.reset(); mSourceCameraClipping.reset(); update(); return;
  }
  if (mCameraViewActive && mStoredCameraView) toggleCameraView();
}

bool NativeViewport::setSourceCameraView(const qsizetype index) {
  if (mReconstructionReviewOnly && !mReviewCameraAuthorized) return false;
  if (!camerasAvailable() || index < 0 || index >= cameraCount()) return false;
  const CameraPose &camera = mScene->mCameraTrajectory.cameras().at(index);
  mSourceCameraIntrinsics.reset();
  mSourceCameraClipping.reset();
  const auto clipping=mScene->mCameraTrajectory.clipping();
  const double sourceNear=std::max(clipping.value(QStringLiteral("znear")).toDouble(),
      clipping.value(QStringLiteral("backend_near")).toDouble());
  const double sourceFar=clipping.value(QStringLiteral("zfar")).toDouble();
  if(std::isfinite(sourceNear)&&std::isfinite(sourceFar)&&sourceNear>0.&&sourceFar>sourceNear) {
    const double localScale=mScene->mSceneCoordinates.displayScale*modelMatrix().mapVector(camera.forward).length();
    mSourceCameraClipping=std::array<double,2>{sourceNear*localScale,sourceFar*localScale};
  }
  if(camera.intrinsics.size()==3 && camera.width>0 && camera.height>0) {
    const auto row0=camera.intrinsics[0].toArray(),row1=camera.intrinsics[1].toArray();
    if(row0.size()==3 && row1.size()==3) {
      const double offset=camera.pixelCoordinates==QStringLiteral("opencv_integer")?.5:0.;
      mSourceCameraIntrinsics=std::array<double,7>{row0[0].toDouble(),row1[1].toDouble(),
          row0[2].toDouble()+offset,row1[2].toDouble()+offset,row0[1].toDouble(),double(camera.width),double(camera.height)};
    }
  }
  // A legacy cameras.json may have only raster size, field of view and
  // focal ratio. Use the verified lens when available. Otherwise retain
  // the existing centred projection, but also fit its width on tall views.
  // Never change a live lens later when an asynchronous photo arrives.
  if (!mSourceCameraIntrinsics && !mReconstructionReviewOnly) {
    const auto photo = mCalibratedPhotos.constFind(index);
    if (cameraPhotoContextMatches() && photo != mCalibratedPhotos.cend()) {
      mSourceCameraIntrinsics = photo->intrinsics;
    } else if (camera.width > 0 && camera.height > 0) {
      const double fy = .5*camera.height/std::tan(radians(.5F*camera.verticalFovDegrees));
      const double fx = fy*camera.focalAspectCorrection;
      if (fx > 0. && fy > 0. && std::isfinite(fx) && std::isfinite(fy))
        mSourceCameraIntrinsics = std::array<double,7>{fx,fy,.5*camera.width,.5*camera.height,0.,
                                                      double(camera.width),double(camera.height)};
    }
  }
  const auto mapping = modelMatrix();
  const QVector3D forward = mapping.mapVector(camera.forward).normalized();
  QVector3D up = mapping.mapVector(-camera.imageDown);
  up = (up - forward * QVector3D::dotProduct(up, forward)).normalized();
  if (forward.lengthSquared() < 1.0e-6F) {
    return false;
  }
  if (up.lengthSquared() < 1.0e-6F) return false;
  if (!mCameraViewActive)
    mStoredCameraView = StoredCameraView{mTarget, mYawDegrees, mPitchDegrees,
        mDistance, mOrthographic, mRollDegrees, mPerspectiveFovDegrees,
        mFocalAspectCorrection, mAxisView, mOrbitLens};
  mViewSnapTimer->stop();
  mRollDegrees = 0.0F;
  const QVector3D cameraOffset = -forward;
  // Near vertical, float Z can round to +/-1 while XY still carries the tilt.
  mPitchDegrees = std::atan2(cameraOffset.z(),
                             std::hypot(cameraOffset.x(), cameraOffset.y())) * 180.0F / kPi;
  mYawDegrees = std::atan2(cameraOffset.x(), cameraOffset.y()) * 180.0F / kPi;
  const QVector3D baseUp = orbitFrame(viewOrbitAngles()).upDirection;
  mRollDegrees = std::atan2(QVector3D::dotProduct(cameraOffset,
      QVector3D::crossProduct(baseUp, up)), QVector3D::dotProduct(baseUp, up)) * 180.0F / kPi;
  // The optical centre is prescribed. An unrelated previous zoom is not a
  // subject distance: it can put the orbit pivot far behind the entire rig.
  if (!mReconstructionReviewOnly) {
    if (const auto depth = captureSubjectDistance(index)) mDistance = *depth;
  }
  mTarget = mapping.map(mScene->mSceneCoordinates.localFromGlobal(camera.globalPosition)) + forward * mDistance;
  mPerspectiveFovDegrees = camera.verticalFovDegrees;
  mFocalAspectCorrection = camera.focalAspectCorrection;
  mOrthographic = false;
  mAxisView = NavigationAxis::None;
  mLocatedPhotoKey = calibratedPhotoKey(index);
  mCameraViewActive = true;
  update();
  return true;
}

void NativeViewport::leaveCameraView() {
  if (mShowCalibratedPhoto && !mCalibratedPhotoLocked) {
    mCalibratedPhotoRequestedKey.clear();
    mCalibratedPhotoKeyUnavailable = false;
  }
  if (!mCameraViewActive) {
    return;
  }
  // Keep the located lens (not its pose) on the first orbit/pan/zoom.
  // In particular a narrow viewport must not jump from fit-width to crop.
  mOrbitLens = mReconstructionReviewOnly ? std::nullopt : mSourceCameraIntrinsics;
  mCameraViewActive = false;
  mStoredCameraView.reset();
}

QVector3D NativeViewport::cameraPosition() const {
  return navigationEye();
}

QVector3D NativeViewport::navigationEye() const {
  const OrbitFrame frame = orbitFrame(viewOrbitAngles());
  return mTarget + frame.cameraOffsetDirection * mDistance;
}

void NativeViewport::keyPressEvent(QKeyEvent *event) {
  if (mRenderDiagnostics && event->key() == Qt::Key_F12 &&
      event->modifiers() == Qt::NoModifier && !event->isAutoRepeat()) {
    mRenderDiagnosticActiveId = mScene->id;
    // request() must save desktop pixels before any GL access; update only
    // after that request has finished capturing the existing frame.
    if (mRenderDiagnostics->request(this, mRenderedFrameSerial,
                                    mPresentedFrameSerial, renderDiagnosticMetadata()))
      update();
    event->accept();
    return;
  }
  if (mEditToolsLocked) {
    // Do not let edit shortcuts change mode, selection, or transform state.
    // Unhandled keys still reach window-level navigation and lock actions.
    QOpenGLWidget::keyPressEvent(event);
    return;
  }
  if (!mModelDragActive) {
    if (event->key() == Qt::Key_A && event->modifiers().testFlag(Qt::ControlModifier) &&
        mMode == InteractionMode::Inspect) {
      selectAllModels();
      event->accept();
      return;
    }
    if (event->key() == Qt::Key_Escape && mModelSelected) {
      clearSelection();
      event->accept();
      return;
    }
    if (event->key() == Qt::Key_G && mModelSelected) {
      beginModelTransform(InteractionMode::Move);
      event->accept();
      return;
    }
    if (event->key() == Qt::Key_R && mModelSelected) {
      beginModelTransform(InteractionMode::Rotate);
      event->accept();
      return;
    }
    if (event->key() == Qt::Key_S && mModelSelected) {
      beginModelTransform(InteractionMode::Scale);
      event->accept();
      return;
    }
    if (event->key() == Qt::Key_Comma && mModelSelected) {
      toggleTransformGizmoOrientation();
      event->accept();
      return;
    }
    QOpenGLWidget::keyPressEvent(event);
    return;
  }

  mTransformModifiers = event->modifiers();
  switch (event->key()) {
  case Qt::Key_Escape:
    finishModelTransform(false);
    event->accept();
    return;
  case Qt::Key_Return:
  case Qt::Key_Enter:
    finishModelTransform(true);
    event->accept();
    return;
  case Qt::Key_G:
    if (mMode != InteractionMode::Move) {
      finishModelTransform(false);
      beginModelTransform(InteractionMode::Move);
    }
    event->accept();
    return;
  case Qt::Key_R:
    if (mMode != InteractionMode::Rotate) {
      finishModelTransform(false);
      beginModelTransform(InteractionMode::Rotate);
    } else if (!mTrackballRotation) {
      mScene->mModelRotation = mModelDragStartTransform.rotation;
      mTrackballRotation = true;
      mTransformConstraint = {};
      mTransformNumericInput.clear();
      updateModelTransform(mModelTransformCurrentPosition,
                           mTransformModifiers);
    }
    event->accept();
    return;
  case Qt::Key_S:
    if (mMode != InteractionMode::Scale) {
      finishModelTransform(false);
      beginModelTransform(InteractionMode::Scale);
    }
    event->accept();
    return;
  case Qt::Key_X:
  case Qt::Key_Y:
  case Qt::Key_Z:
    applyTransformConstraint(
        event->key() == Qt::Key_X ? 0 : event->key() == Qt::Key_Y ? 1 : 2,
        event->modifiers().testFlag(Qt::ShiftModifier));
    event->accept();
    return;
  case Qt::Key_0:
  case Qt::Key_1:
  case Qt::Key_2:
  case Qt::Key_3:
  case Qt::Key_4:
  case Qt::Key_5:
  case Qt::Key_6:
  case Qt::Key_7:
  case Qt::Key_8:
  case Qt::Key_9:
  case Qt::Key_Minus:
  case Qt::Key_Period:
  case Qt::Key_Comma:
  case Qt::Key_Backspace:
  case Qt::Key_Delete:
    updateTransformNumericInput(event->key(), event->text());
    event->accept();
    return;
  case Qt::Key_Control:
  case Qt::Key_Shift:
    updateModelTransform(mModelTransformCurrentPosition, event->modifiers());
    event->accept();
    return;
  default:
    break;
  }
  QOpenGLWidget::keyPressEvent(event);
}

void NativeViewport::keyReleaseEvent(QKeyEvent *event) {
  if (mModelDragActive &&
      (event->key() == Qt::Key_Control || event->key() == Qt::Key_Shift)) {
    updateModelTransform(mModelTransformCurrentPosition, event->modifiers());
    event->accept();
    return;
  }
  QOpenGLWidget::keyReleaseEvent(event);
}

QVector3D NativeViewport::gridOrigin(const ReferenceGridPlane plane) const {
  const auto &reference = coordinateReferenceScene();
  const auto &coordinates = reference.mSceneCoordinates;
  if (!coordinates.valid) {
    return referenceGridOrigin();
  }
  const auto mapping = sceneDisplayTransform(reference, *mScene);
  if (mReferencePlaneMode == ReferencePlaneMode::WorldZero) {
    return mapping.map(coordinates.localFromGlobal({0.0, 0.0, 0.0}));
  }
  if (mScene == mProcessingScene && mScene->sparseGridAnchor) {
    const auto &anchor = *mScene->sparseGridAnchor;
    auto origin = anchor.origin;
    switch (plane) {
    case ReferenceGridPlane::XY: origin.z = anchor.minimum.z; break;
    case ReferenceGridPlane::XZ: origin.y = anchor.minimum.y; break;
    case ReferenceGridPlane::YZ: origin.x = anchor.minimum.x; break;
    }
    return coordinates.localFromGlobal(origin);
  }
  QVector3D minimum, maximum;
  if (!collectionReferenceBounds(minimum, maximum)) return mapping.map(QVector3D());
  switch (plane) {
  case ReferenceGridPlane::XY:
    return mapping.map(QVector3D(0.0F, 0.0F, minimum.z()));
  case ReferenceGridPlane::XZ:
    return mapping.map(QVector3D(0.0F, minimum.y(), 0.0F));
  case ReferenceGridPlane::YZ:
    return mapping.map(QVector3D(minimum.x(), 0.0F, 0.0F));
  }
  return referenceGridOrigin();
}

QString NativeViewport::formatViewportDistance(const float localDistance) const {
  return formatReferenceLength(static_cast<double>(localDistance) / referenceCoordinateToLocalLength());
}

ReferenceGridScale NativeViewport::sceneGridScale() const {
  const auto reference = sceneReferenceCoordinates();
  const double displayRatio = reference.valid && mScene->mSceneCoordinates.valid
      ? sourceToSceneUnitScale() * reference.displayScale / mScene->mSceneCoordinates.displayScale : 1.0;
  auto scale = referenceGridScale(static_cast<float>(mDistance * displayRatio),
      qMax(1, qRound(height() * devicePixelRatioF())));
  const float inverseRatio = static_cast<float>(1.0 / displayRatio);
  scale.minimumStep *= inverseRatio;
  scale.lowerMinorStep *= inverseRatio;
  scale.upperMinorStep *= inverseRatio;
  scale.displayMajorStep *= inverseRatio;
  scale.visibleDistance *= inverseRatio;
  // Report the central emphasized Blender level, not the retired 1-2-5
  // finite-patch spacing. Other pixels may show the adjacent blended levels.
  const double worldPerPixel = (mOrthographic ? 2.0 : 2.0 * mDistance) /
      std::max(1e-12, static_cast<double>(std::abs(navigationProjection()(1, 1)))) /
      std::max(1.0, height() * devicePixelRatioF());
  const double level = std::max(0.0, std::floor(std::log10(
      std::max(worldPerPixel * 4.0 / scale.minimumStep, 1e-20))) + 1.0);
  scale.displayMajorStep = static_cast<float>(scale.minimumStep * std::pow(10.0, level + 1.0));
  return scale;
}

QMatrix4x4 NativeViewport::viewMatrix() const {
  return navigationView();
}

QMatrix4x4 NativeViewport::navigationView() const {
  QMatrix4x4 view;
  const OrbitFrame frame = orbitFrame(viewOrbitAngles());
  const QVector3D position = mTarget + frame.cameraOffsetDirection * mDistance;
  view.lookAt(position, mTarget, frame.upDirection);
  return view;
}

QMatrix4x4 NativeViewport::projectionMatrix() const {
  return navigationProjection();
}

QMatrix4x4 NativeViewport::navigationProjection() const {
  if (mRenderingInactiveScene) return mCollectionProjection;
  QMatrix4x4 projection;
  const float aspect =
      height() > 0 ? static_cast<float>(width()) / static_cast<float>(height())
                   : 1.0F;
  // Projection limits belong to the shared reference, not the active source.
  // Otherwise a metre/centimetre selection changes clipping precision and the
  // minimum orthographic field of view even though the camera did not move.
  const auto reference = sceneReferenceCoordinates();
  const float referenceLocalUnit = reference.valid && mScene->mSceneCoordinates.valid
      ? static_cast<float>(mScene->mSceneCoordinates.displayScale /
          (sourceToSceneUnitScale() * reference.displayScale)) : 1.0F;
  float nearPlane = std::max(0.001F * referenceLocalUnit, mDistance / 10000.0F);
  const QVector3D eye = navigationEye();
  float farPlane;
  if (mScene->visible) {
    const float modelDistance = (transformedSceneCenter() - eye).length();
    const float transformedRadius = mScene->mSceneRadius *
        std::max({std::abs(mScene->mModelScale.x()), std::abs(mScene->mModelScale.y()),
                  std::abs(mScene->mModelScale.z())});
    farPlane = std::max(100.0F * referenceLocalUnit, modelDistance + transformedRadius * 12.0F);
  } else {
    farPlane = std::max(100.0F * referenceLocalUnit, mDistance * 2.0F);
  }
  for (const auto &state : displayedSceneStates()) {
    const auto mapping = sceneDisplayTransform(*state, *mScene);
    const float radius = state->mSceneRadius *
        std::max({std::abs(state->mModelScale.x()), std::abs(state->mModelScale.y()),
                  std::abs(state->mModelScale.z())}) *
        mapping.mapVector(QVector3D(1, 0, 0)).length();
    farPlane = std::max(farPlane, (mapping.map(state->mSceneCenter + state->mModelTranslation) -
                                  eye).length() + radius * 12);
  }
  if(mCameraViewActive&&mSourceCameraClipping) {
    const double near=(*mSourceCameraClipping)[0],far=(*mSourceCameraClipping)[1];
    if(std::isfinite(near)&&std::isfinite(far)&&near>0.&&far>near&&far<std::numeric_limits<float>::max()) {
      nearPlane=static_cast<float>(near);farPlane=static_cast<float>(far);
    }
  }
  if (mOrthographic) {
    const float halfHeight =
        std::max(0.05F * referenceLocalUnit, mDistance * std::tan(radians(mPerspectiveFovDegrees * 0.5F)));
    projection.ortho(-halfHeight * aspect, halfHeight * aspect, -halfHeight,
                     halfHeight, nearPlane, farPlane);
  } else {
    projection.perspective(mPerspectiveFovDegrees, aspect, nearPlane, farPlane);
    projection(0, 0) *= mFocalAspectCorrection;
    const auto &lens = mCameraViewActive ? mSourceCameraIntrinsics : mOrbitLens;
    if (lens) {
      const auto &k=*lens;
      projection(0,0)=static_cast<float>(2.*k[0]/(k[6]*aspect));
      projection(0,1)=static_cast<float>(-2.*k[4]/(k[6]*aspect));
      projection(0,2)=static_cast<float>((k[5]-2.*k[2])/(k[6]*aspect));
      projection(1,1)=static_cast<float>(2.*k[1]/k[6]);
      projection(1,2)=static_cast<float>(2.*k[3]/k[6]-1.);
      if (!mReconstructionReviewOnly) {
        const float fit = std::min(1.F, float(k[6]*aspect/k[5]));
        projection.setRow(0,fit*projection.row(0));
        projection.setRow(1,fit*projection.row(1));
      }
    }
  }
  return projection;
}

QMatrix4x4 NativeViewport::viewProjectionMatrix() const {
  return projectionMatrix() * viewMatrix();
}

QMatrix4x4 NativeViewport::modelMatrix() const {
  return mLayerDisplayTransform * ModelTransform{mScene->mModelTranslation, mScene->mModelRotation, mScene->mModelScale}
      .matrix(mScene->mSceneCenter);
}

void NativeViewport::SceneState::refreshRetainedBounds() {
  retainedBounds.reset();
  tightOutline.reset();
  // Cache changes only at deletion/reload boundaries. Camera motion, ordinary
  // selection highlighting and render-mode changes never rescan the source.
  if (mPreviewOnlyScene && !mHasMesh && !savedProjectDeletion.isEmpty() &&
      projectDeletionSource == mScenePath && mPointCache.isValid()) {
    // A source-order deletion is applied before cache insertion. The root
    // covers every retained record, not just the current LOD or loaded pages.
    const auto &node = mPointCache.nodes.at(mPointCache.rootNode);
    if (node.sourcePointCount > 0)
      retainedBounds = Bounds{node.boundsMinimum, node.boundsMaximum};
    return;
  }
  if (!mEditModel.deletedCount()) return;
  const auto &deleted = mEditModel.deletedBits();
  if (deleted.size() != mSourcePositions.size()) return;
  for (qsizetype i = 0; i < deleted.size(); ++i) {
    if (deleted.testBit(i)) continue;
    const auto &point = mSourcePositions.at(i);
    if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z)) continue;
    const QVector3D p = point.toVector3D();
    if (!retainedBounds) {
      retainedBounds = Bounds{p, p};
      continue;
    }
    for (int axis = 0; axis < 3; ++axis) {
      auto &bounds = *retainedBounds;
      bounds.minimum[axis] = std::min(bounds.minimum[axis], p[axis]);
      bounds.maximum[axis] = std::max(bounds.maximum[axis], p[axis]);
    }
  }
}

NativeViewport::SceneState::Bounds NativeViewport::SceneState::localBounds() const {
  if (retainedBounds) return *retainedBounds;
  if (mSceneCoordinates.valid)
    return {mSceneCoordinates.localMinimum(), mSceneCoordinates.localMaximum()};
  const QVector3D radius(mSceneRadius, mSceneRadius, mSceneRadius);
  return {mSceneCenter - radius, mSceneCenter + radius};
}

NativeViewport::SceneState::Bounds NativeViewport::SceneState::selectionOutline(bool tight) {
  // Purely a paint choice. Never use the camera-dependent visible pages or
  // change the full bounds used for framing, picking, pivots and export.
  const auto full = localBounds();
  if (!tight || mPreviewOnlyScene || mSourcePositions.size() < 100) return full;
  if (tightOutline) return *tightOutline;

  const auto &deleted = mEditModel.deletedBits();
  const auto &positions = std::as_const(mSourcePositions);
  const auto removed = mEditModel.deletedCount();
  const auto count = positions.size() - removed;
  if (count < 100 || (removed && deleted.size() != positions.size())) return full;

  // Deterministic equal-rank samples of surviving records. With no deletions
  // the first frame touches at most 64K centers, regardless of model size.
  const qsizetype samples = std::min<qsizetype>(count, 65536);
  std::array<QVector<float>, 3> axes;
  for (auto &axis : axes) axis.reserve(samples);
  qsizetype cursor = 0, nextRetained = 0;
  for (qsizetype i = 0; i < samples; ++i) {
    const auto rank = (2 * i + 1) * count / (2 * samples);
    if (!removed) {
      cursor = rank;
    } else {
      while (cursor < positions.size()) {
        if (!deleted.testBit(cursor)) {
          if (nextRetained == rank) break;
          ++nextRetained;
        }
        ++cursor;
      }
      ++nextRetained;
    }
    if (cursor >= positions.size()) break;
    const auto &point = positions.at(cursor++);
    if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z)) continue;
    axes[0].append(point.x);
    axes[1].append(point.y);
    axes[2].append(point.z);
  }
  tightOutline = full;
  const qsizetype trim = axes[0].size() / 100;
  if (!trim) return full;
  Bounds result;
  for (int axis = 0; axis < 3; ++axis) {
    auto &values = axes[axis];
    const auto low = values.begin() + trim;
    const auto high = values.end() - trim - 1;
    std::nth_element(values.begin(), low, values.end());
    std::nth_element(low + 1, high, values.end());
    result.minimum[axis] = *low;
    result.maximum[axis] = *high;
  }
  if (result.minimum != result.maximum) tightOutline = result;
  return *tightOutline;
}

float NativeViewport::SceneState::editRadius() const {
  if (!retainedBounds) return mSceneRadius;
  return std::max(0.001F, (retainedBounds->maximum - retainedBounds->minimum).length() * 0.5F);
}

std::array<QVector3D, 8>
NativeViewport::transformedModelBoundsCorners() const {
  const auto [minimum, maximum] = mScene->localBounds();
  const QMatrix4x4 transform = modelMatrix();
  std::array<QVector3D, 8> corners;
  for (int corner = 0; corner < 8; ++corner) {
    const QVector3D point((corner & 1) != 0 ? maximum.x() : minimum.x(),
                          (corner & 2) != 0 ? maximum.y() : minimum.y(),
                          (corner & 4) != 0 ? maximum.z() : minimum.z());
    corners[static_cast<std::size_t>(corner)] = transform.map(point);
  }
  return corners;
}

QVector<QVector3D> NativeViewport::displayedBoundsCorners() const {
  QVector<QVector3D> corners;
  for (const auto &state : displayedSceneStates()) {
    if (state->emptyAfterTrim()) continue;
    const auto [low, high] = state->localBounds();
    const QMatrix4x4 transform = sceneDisplayTransform(*state, *mScene) *
        ModelTransform{state->mModelTranslation, state->mModelRotation, state->mModelScale}.matrix(state->mSceneCenter);
    for (int corner = 0; corner < 8; ++corner) corners.append(transform.map(QVector3D(
        corner & 1 ? high.x() : low.x(), corner & 2 ? high.y() : low.y(),
        corner & 4 ? high.z() : low.z())));
  }
  return corners;
}

QVector3D NativeViewport::transformedSceneCenter() const {
  if (!mScene->visible) return boundsCenter(displayedBoundsCorners());
  if (mScene->retainedBounds)
    return modelMatrix().map(mScene->retainedBounds->center());
  return mScene->mSceneCenter + mScene->mModelTranslation;
}

float NativeViewport::transformedSceneRadius() const {
  if (!mScene->visible) {
    const auto corners = displayedBoundsCorners();
    return displayedBoundsRadius(corners, boundsCenter(corners));
  }
  const QVector3D center = transformedSceneCenter();
  float radius = 0.0F;
  for (const QVector3D &corner : transformedModelBoundsCorners()) {
    radius = std::max(radius, (corner - center).length());
  }
  return std::max(radius, 1.0e-4F);
}

bool NativeViewport::modelHitAt(const QPointF &position) {
  if (!selectableModelAvailable()) {
    return false;
  }
  const std::optional<WorldRay> worldRay =
      screenRay(position, size(), viewProjectionMatrix());
  if (!worldRay.has_value()) {
    return false;
  }
  const std::optional<WorldRay> localRay =
      rayInModelSpace(*worldRay, modelMatrix());
  if (!localRay.has_value()) {
    return false;
  }
  const auto [minimum, maximum] = mScene->localBounds();
  const float padding = std::max(mScene->editRadius() * 0.015F, 1.0e-4F);
  const QVector3D paddingVector(padding, padding, padding);
  if (!rayAabbDistance(*localRay, minimum - paddingVector,
                       maximum + paddingVector)
           .has_value()) {
    return false;
  }

  // The AABB is deliberately only a cheap broad phase.  Large scans often
  // contain irregular silhouettes and empty volume, so selecting everything
  // inside that box makes camera navigation frustrating.  A successful GPU
  // mask pass accepts only pixels covered by real model primitives.
  return modelGeometryHitAt(position).value_or(true);
}

QString NativeViewport::sceneObjectAt(const QPointF &position) {
  const auto active = mScene;
  mCollectionProjection = projectionMatrix();
  QString bestId;
  float nearestDepth = 1.0F;
  for (const auto &state : displayedSceneStates()) {
    QScopedValueRollback<std::shared_ptr<SceneState>> scope(mScene, state);
    QScopedValueRollback<bool> background(mRenderingInactiveScene, state != active);
    QScopedValueRollback<QMatrix4x4> display(mLayerDisplayTransform,
                                             sceneDisplayTransform(*state, *active));
    if (!selectableModelAvailable()) continue;
    float depth = 1.0F;
    const auto hit = modelGeometryHitAt(position, &depth);
    if (hit.value_or(false) && depth < nearestDepth) {
      nearestDepth = depth;
      bestId = state->id;
    }
  }
  return bestId;
}

std::optional<bool>
NativeViewport::modelGeometryHitAt(const QPointF &position, float *hitDepth,
                                  QVector3D *hitWorldPosition,
                                  int *hitPixelDistanceSquared) {
  if (!mScene->visible) return false;
  const auto mapping =
      modelPickViewport(position, size(), devicePixelRatioF(), 6.0);
  if (!mapping.has_value()) return std::nullopt;

  // Object selection must be as read-only as selection from the scene tree.
  // Rendering a temporary pick FBO in the main viewport changes Qt/driver GL
  // state and used to detach the caller's current context. File-backed 3DGS
  // and 2DGS already retain the exact displayed point centres on the CPU.
  // Keep world-position navigation and GPU-only IPC previews on their existing
  // surface-picking path; neither is represented as a static CPU point set.
  const bool liveGpuFrame = trainingGpuPreviewForScene() && mTrainingGpuPreview.hasFrame();
  if (hitWorldPosition == nullptr && mScene->mHasGaussianAttributes &&
      mScene->mRenderMode != RenderMode::Mesh && !liveGpuFrame &&
      !mScene->mPreviewOnlyScene && !mScene->mPreviewVertices.isEmpty()) {
    if (mScene->processingGpuSuspended || mScene->resourceUploadDeferred ||
        mScene->mPointUploadPending || mScene->resourcePointGpuBytes <= 0 ||
        mScene->mRenderedPointCount <= 0) return false;
    const auto depth = pointModelPickDepth(
        std::span<const PointCloudVertex>(mScene->mPreviewVertices.constData(),
            static_cast<std::size_t>(mScene->mPreviewVertices.size())),
        mScene->mEditModel.deletedBits(), viewProjectionMatrix() * modelMatrix(),
        *mapping, std::max(3.0, 3.0 * devicePixelRatioF()), hitDepth != nullptr);
    if (hitDepth) *hitDepth = depth.value_or(1.0F);
    return depth.has_value();
  }
  // Picking only observes already displayed storage. Promotion/upload belongs
  // to paintGL(), not an input callback with an arbitrary current context.
  if (mScene->processingGpuSuspended || mScene->resourceUploadDeferred) return false;
  if (!mModelPickShaderReady || mModelPickProgram == nullptr ||
      !mModelPickProgram->isLinked() || context() == nullptr ||
      !context()->isValid()) {
    return std::nullopt;
  }
  auto *previousContext = QOpenGLContext::currentContext();
  auto *previousSurface = previousContext ? previousContext->surface() : nullptr;
  auto *viewportContext = context();
  if (previousContext && previousContext != viewportContext && !previousSurface)
    return std::nullopt;
  const auto restoreContext = qScopeGuard([&] {
    if (previousContext && previousSurface) {
      if (QOpenGLContext::currentContext() != previousContext ||
          previousContext->surface() != previousSurface)
        previousContext->makeCurrent(previousSurface);
    } else if (!previousContext && QOpenGLContext::currentContext() == viewportContext) {
      viewportContext->doneCurrent();
    }
  });
  // makeCurrent() also binds the widget FBO, so do not call it when the
  // caller already owns this context with a different framebuffer bound.
  if (previousContext != viewportContext) makeCurrent();
  if (QOpenGLContext::currentContext() != viewportContext) {
    return std::nullopt;
  }
  QOpenGLFunctions_3_3_Core desktopGl;
  if (!desktopGl.initializeOpenGLFunctions()) return std::nullopt;

  GLint previousDrawFramebuffer = 0;
  GLint previousReadFramebuffer = 0;
  GLint previousViewport[4] = {0, 0, 0, 0};
  GLint previousProgram = 0;
  GLint previousVertexArray = 0;
  GLint previousArrayBuffer = 0;
  GLint previousPixelPackBuffer = 0;
  GLint previousPixelUnpackBuffer = 0;
  GLint previousReadBuffer = GL_BACK;
  GLint previousPackAlignment = 4;
  GLint previousPackRowLength = 0;
  GLint previousPackSkipRows = 0;
  GLint previousPackSkipPixels = 0;
  GLint previousPackSwapBytes = GL_FALSE;
  GLint previousPackLsbFirst = GL_FALSE;
  GLint previousActiveTexture = GL_TEXTURE0;
  GLint previousTexture0 = 0;
  GLint previousRenderbuffer = 0;
  GLint previousDepthFunction = GL_LESS;
  GLdouble previousClearDepth = 1.0;
  GLfloat previousClearColor[4] = {0.0F, 0.0F, 0.0F, 1.0F};
  GLboolean previousDepthMask = GL_TRUE;
  GLboolean previousColorMask[4] = {GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE};
  glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &previousDrawFramebuffer);
  glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &previousReadFramebuffer);
  glGetIntegerv(GL_VIEWPORT, previousViewport);
  glGetIntegerv(GL_CURRENT_PROGRAM, &previousProgram);
  glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &previousVertexArray);
  glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &previousArrayBuffer);
  glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &previousPixelPackBuffer);
  glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &previousPixelUnpackBuffer);
  glGetIntegerv(GL_READ_BUFFER, &previousReadBuffer);
  glGetIntegerv(GL_PACK_ALIGNMENT, &previousPackAlignment);
  glGetIntegerv(GL_PACK_ROW_LENGTH, &previousPackRowLength);
  glGetIntegerv(GL_PACK_SKIP_ROWS, &previousPackSkipRows);
  glGetIntegerv(GL_PACK_SKIP_PIXELS, &previousPackSkipPixels);
  glGetIntegerv(GL_PACK_SWAP_BYTES, &previousPackSwapBytes);
  glGetIntegerv(GL_PACK_LSB_FIRST, &previousPackLsbFirst);
  glGetIntegerv(GL_ACTIVE_TEXTURE, &previousActiveTexture);
  glActiveTexture(GL_TEXTURE0);
  glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousTexture0);
  glGetIntegerv(GL_RENDERBUFFER_BINDING, &previousRenderbuffer);
  glGetIntegerv(GL_DEPTH_FUNC, &previousDepthFunction);
  desktopGl.glGetDoublev(GL_DEPTH_CLEAR_VALUE, &previousClearDepth);
  glGetFloatv(GL_COLOR_CLEAR_VALUE, previousClearColor);
  glGetBooleanv(GL_DEPTH_WRITEMASK, &previousDepthMask);
  glGetBooleanv(GL_COLOR_WRITEMASK, previousColorMask);

  const GLboolean blendEnabled = glIsEnabled(GL_BLEND);
  const GLboolean cullEnabled = glIsEnabled(GL_CULL_FACE);
  const GLboolean depthEnabled = glIsEnabled(GL_DEPTH_TEST);
  const GLboolean ditherEnabled = glIsEnabled(GL_DITHER);
  const GLboolean multisampleEnabled = glIsEnabled(GL_MULTISAMPLE);
  const GLboolean pointSizeEnabled = glIsEnabled(GL_PROGRAM_POINT_SIZE);
  const GLboolean scissorEnabled = glIsEnabled(GL_SCISSOR_TEST);
  const GLboolean stencilEnabled = glIsEnabled(GL_STENCIL_TEST);

  const auto restoreGlState = qScopeGuard([&] {
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(previousDrawFramebuffer));
    glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(previousReadFramebuffer));
    glReadBuffer(static_cast<GLenum>(previousReadBuffer));
    glViewport(previousViewport[0], previousViewport[1], previousViewport[2], previousViewport[3]);
    glClearColor(previousClearColor[0], previousClearColor[1], previousClearColor[2], previousClearColor[3]);
    desktopGl.glClearDepth(previousClearDepth);
    glDepthFunc(static_cast<GLenum>(previousDepthFunction));
    glDepthMask(previousDepthMask);
    glColorMask(previousColorMask[0], previousColorMask[1], previousColorMask[2], previousColorMask[3]);
    glPixelStorei(GL_PACK_ALIGNMENT, previousPackAlignment);
    glPixelStorei(GL_PACK_ROW_LENGTH, previousPackRowLength);
    glPixelStorei(GL_PACK_SKIP_ROWS, previousPackSkipRows);
    glPixelStorei(GL_PACK_SKIP_PIXELS, previousPackSkipPixels);
    glPixelStorei(GL_PACK_SWAP_BYTES, previousPackSwapBytes);
    glPixelStorei(GL_PACK_LSB_FIRST, previousPackLsbFirst);
    glUseProgram(static_cast<GLuint>(previousProgram));
    glBindVertexArray(static_cast<GLuint>(previousVertexArray));
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(previousArrayBuffer));
    glBindBuffer(GL_PIXEL_PACK_BUFFER, static_cast<GLuint>(previousPixelPackBuffer));
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, static_cast<GLuint>(previousPixelUnpackBuffer));
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previousTexture0));
    glActiveTexture(static_cast<GLenum>(previousActiveTexture));
    glBindRenderbuffer(GL_RENDERBUFFER, static_cast<GLuint>(previousRenderbuffer));
    const auto restoreCapability = [this](const GLenum capability, const GLboolean enabled) {
      enabled == GL_TRUE ? glEnable(capability) : glDisable(capability);
    };
    restoreCapability(GL_BLEND, blendEnabled);
    restoreCapability(GL_CULL_FACE, cullEnabled);
    restoreCapability(GL_DEPTH_TEST, depthEnabled);
    restoreCapability(GL_DITHER, ditherEnabled);
    restoreCapability(GL_MULTISAMPLE, multisampleEnabled);
    restoreCapability(GL_PROGRAM_POINT_SIZE, pointSizeEnabled);
    restoreCapability(GL_SCISSOR_TEST, scissorEnabled);
    restoreCapability(GL_STENCIL_TEST, stencilEnabled);
  });

  std::optional<bool> result;
  {
    // A null texture pointer must mean allocation-only, never offset zero in
    // a caller's unpack PBO. FBO construction also changes texture/RBO binds.
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    QOpenGLFramebufferObjectFormat format;
    format.setAttachment(QOpenGLFramebufferObject::Depth);
    format.setSamples(0);
    std::optional<QOpenGLFramebufferObject> framebuffer;
    const auto bindTarget = [&](GLenum colorFormat) {
      format.setInternalTextureFormat(colorFormat);
      framebuffer.emplace(mapping->framebufferSize, format);
      return framebuffer->isValid() &&
             framebuffer->attachment() != QOpenGLFramebufferObject::NoAttachment &&
             framebuffer->bind();
    };
    // Only perspective navigation needs a second channel. Prepare both
    // resources before drawing so a failed attempt can use the original pass.
    const auto sampleCount = static_cast<std::size_t>(mapping->framebufferSize.width()) *
                             mapping->framebufferSize.height();
    std::vector<float> maskAndDistance;
    bool linearDepth = false;
    if (hitWorldPosition && !mOrthographic) {
      try {
        maskAndDistance.resize(2 * sampleCount);
        linearDepth = bindTarget(GL_RG32F);
      } catch (const std::bad_alloc &) {
        // The optional target or its larger readback buffer was unavailable.
      }
      if (!linearDepth) std::vector<float>().swap(maskAndDistance);
    }
    if (linearDepth || bindTarget(GL_RGBA8)) {
      glViewport(mapping->viewportOrigin.x(), mapping->viewportOrigin.y(),
                 mapping->sourceViewportSize.width(),
                 mapping->sourceViewportSize.height());
      glDisable(GL_BLEND);
      glDisable(GL_CULL_FACE);
      glDisable(GL_DITHER);
      glDisable(GL_MULTISAMPLE);
      glDisable(GL_SCISSOR_TEST);
      glDisable(GL_STENCIL_TEST);
      glEnable(GL_DEPTH_TEST);
      glEnable(GL_PROGRAM_POINT_SIZE);
      glDepthFunc(GL_LESS);
      glDepthMask(GL_TRUE);
      glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
      glClearColor(0.0F, 0.0F, 0.0F, 0.0F);
      desktopGl.glClearDepth(1.0);
      glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

      const QMatrix4x4 projection = projectionMatrix();
      const QMatrix4x4 view = viewMatrix();
      const QMatrix4x4 modelViewProjection =
          projection * view * modelMatrix() *
          ((trainingGpuPreviewForScene() && mTrainingGpuPreview.hasFrame()) ? trainingPreviewCoordinateTransform() : QMatrix4x4());
      const float pointSize = std::max(
          3.0F, 3.0F * static_cast<float>(devicePixelRatioF()));
      bool drewPrimitives = false;
      mModelPickProgram->bind();
      mModelPickProgram->setUniformValue("viewProjection",
                                         modelViewProjection);
      mModelPickProgram->setUniformValue("pointSize", pointSize);

      if (mScene->mRenderMode == RenderMode::Mesh && meshRenderingAvailable()) {
        mModelPickProgram->setUniformValue("pointPrimitive", false);
        if (mScene->mRenderedMeshIndexCount >= 3 &&
            mScene->mMeshVertexArray.isCreated() && mScene->mMeshIndexBuffer.isCreated()) {
          glBindVertexArray(mScene->mMeshVertexArray.objectId());
          glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mScene->mMeshIndexBuffer.bufferId());
          glDrawElements(GL_TRIANGLES,
                         static_cast<GLsizei>(mScene->mRenderedMeshIndexCount),
                         GL_UNSIGNED_INT, nullptr);
          drewPrimitives = true;
        }
        for (const FullResolutionMeshGpuChunk &chunk :
             std::as_const(mScene->mFullResolutionMeshGpuChunks)) {
          if (chunk.vertexArray == 0 || chunk.indexCount < 3) {
            continue;
          }
          glBindVertexArray(chunk.vertexArray);
          glDrawElements(GL_TRIANGLES, chunk.indexCount, GL_UNSIGNED_INT,
                         nullptr);
          drewPrimitives = true;
        }
      } else if ((trainingGpuPreviewForScene() && mTrainingGpuPreview.hasFrame()) &&
                 mScene->mRenderMode == RenderMode::Points) {
        const GLuint vertexArray = mTrainingGpuPreview.activeVertexArray();
        const GLsizei pointCount = mTrainingGpuPreview.pointCount();
        if (vertexArray != 0 && pointCount > 0) {
          mModelPickProgram->setUniformValue("pointPrimitive", true);
          glBindVertexArray(vertexArray);
          GLint previousDivisor = 0;
          glGetVertexAttribiv(0, GL_VERTEX_ATTRIB_ARRAY_DIVISOR, &previousDivisor);
          glVertexAttribDivisor(0, 0);
          glDrawArrays(GL_POINTS, 0, pointCount);
          glVertexAttribDivisor(0, static_cast<GLuint>(previousDivisor));
          drewPrimitives = true;
        }
      } else if (mScene->mRenderMode == RenderMode::Gaussians &&
                 gaussianRenderingAvailable()) {
        const bool livePreview = (trainingGpuPreviewForScene() && mTrainingGpuPreview.hasFrame());
        const GLuint vertexArray =
            livePreview ? mTrainingGpuPreview.activeVertexArray()
                        : mScene->mGaussianVertexArray.objectId();
        const GLsizei pointCount = static_cast<GLsizei>(
            livePreview ? mTrainingGpuPreview.pointCount()
                        : mScene->mRenderedPointCount);
        if (vertexArray != 0 && pointCount > 0) {
          mModelPickProgram->setUniformValue("pointPrimitive", true);
          glBindVertexArray(vertexArray);
          GLint previousDivisor = 0;
          glGetVertexAttribiv(0, GL_VERTEX_ATTRIB_ARRAY_DIVISOR, &previousDivisor);
          glVertexAttribDivisor(0, 0);
          glDrawArrays(GL_POINTS, 0, pointCount);
          glVertexAttribDivisor(0, static_cast<GLuint>(previousDivisor));
          drewPrimitives = true;
        }
      } else {
        mModelPickProgram->setUniformValue("pointPrimitive", true);
        if (mScene->mRenderedPointCount > 0 && mScene->mPointVertexArray.isCreated()) {
          glBindVertexArray(mScene->mPointVertexArray.objectId());
          glDrawArrays(GL_POINTS, 0,
                       static_cast<GLsizei>(mScene->mRenderedPointCount));
          drewPrimitives = true;
        }
        for (const FullResolutionGpuChunk &chunk :
             std::as_const(mScene->mFullResolutionPointGpuChunks)) {
          if (chunk.vertexArray == 0 || chunk.pointCount <= 0) {
            continue;
          }
          glBindVertexArray(chunk.vertexArray);
          glDrawArrays(GL_POINTS, 0, chunk.pointCount);
          drewPrimitives = true;
        }
      }

      glBindVertexArray(0);
      mModelPickProgram->release();
      if (drewPrimitives) {
        std::vector<quint8> samples(sampleCount);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        // The buffers below contain tightly packed pixel data. Inherited
        // row strides/skips can overwrite them, and byte swapping corrupts
        // the float depth samples used for ordering and surface navigation.
        glPixelStorei(GL_PACK_ROW_LENGTH, 0);
        glPixelStorei(GL_PACK_SKIP_ROWS, 0);
        glPixelStorei(GL_PACK_SKIP_PIXELS, 0);
        glPixelStorei(GL_PACK_SWAP_BYTES, GL_FALSE);
        glPixelStorei(GL_PACK_LSB_FIRST, GL_FALSE);
        glReadBuffer(GL_COLOR_ATTACHMENT0);
        if (linearDepth) {
          // A caller may force colour reads into [0,1], even for a float FBO.
          GLint clamp = GL_FIXED_ONLY;
          glGetIntegerv(GL_CLAMP_READ_COLOR, &clamp);
          if (clamp == GL_TRUE) desktopGl.glClampColor(GL_CLAMP_READ_COLOR, GL_FALSE);
          glReadPixels(0, 0, mapping->framebufferSize.width(),
                       mapping->framebufferSize.height(), GL_RG,
                       GL_FLOAT, maskAndDistance.data());
          if (clamp == GL_TRUE) desktopGl.glClampColor(GL_CLAMP_READ_COLOR, GL_TRUE);
          for (std::size_t i = 0; i < samples.size(); ++i)
            samples[i] = maskAndDistance[2 * i] > 0.0F;
        } else {
          glReadPixels(0, 0, mapping->framebufferSize.width(),
                       mapping->framebufferSize.height(), GL_RED,
                       GL_UNSIGNED_BYTE, samples.data());
        }
        result = modelPickBufferHasCoverage(samples);
        if ((hitDepth != nullptr || hitWorldPosition != nullptr) && result.value_or(false)) {
          std::vector<float> depths(sampleCount, 1.0F);
          glReadPixels(0, 0, mapping->framebufferSize.width(),
                       mapping->framebufferSize.height(), GL_DEPTH_COMPONENT,
                       GL_FLOAT, depths.data());
          float bestDepth = 1.0F;
          int nearestPixel = std::numeric_limits<int>::max();
          std::size_t bestIndex = 0;
          for (std::size_t index = 0; index < samples.size(); ++index) {
            if (samples[index] == 0 || !std::isfinite(depths[index]) || depths[index] >= 1.0F) continue;
            const int x = static_cast<int>(index) % mapping->framebufferSize.width() - mapping->sampleCenter.x();
            const int y = static_cast<int>(index) / mapping->framebufferSize.width() - mapping->sampleCenter.y();
            const int pixelDistance = x * x + y * y;
            // Surface navigation uses the closest covered pixel, not a
            // foreground outlier at the edge of the point-picking tolerance.
            if (hitWorldPosition ? pixelDistance < nearestPixel ||
                    (pixelDistance == nearestPixel && depths[index] < bestDepth)
                                 : depths[index] < bestDepth) {
              nearestPixel = pixelDistance;
              bestDepth = depths[index];
              bestIndex = index;
            }
          }
          if (hitDepth) *hitDepth = bestDepth;
          if (hitPixelDistanceSquared) *hitPixelDistanceSquared = nearestPixel;
          if (hitWorldPosition && bestDepth < 1.0F) {
            const float x = static_cast<float>(bestIndex % mapping->framebufferSize.width()) - mapping->viewportOrigin.x() + 0.5F;
            const float y = static_cast<float>(bestIndex / mapping->framebufferSize.width()) - mapping->viewportOrigin.y() + 0.5F;
            if (linearDepth) {
              if (const auto pivot = perspectivePickPosition(
                      projection, view, mapping->sourceViewportSize, x, y, maskAndDistance[2 * bestIndex + 1])) {
                *hitWorldPosition = *pivot;
                return result;
              }
            }
            bool invertible = false;
            const auto inverse = (projection * view).inverted(&invertible);
            const QVector4D point = inverse * QVector4D(
                2.0F * x / mapping->sourceViewportSize.width() - 1.0F,
                2.0F * y / mapping->sourceViewportSize.height() - 1.0F,
                2.0F * bestDepth - 1.0F, 1.0F);
            if (invertible && std::isfinite(point.w()) && std::abs(point.w()) > 1.0e-8F)
              *hitWorldPosition = point.toVector3DAffine();
            else result = false;
          } else if (hitWorldPosition) {
            result = false;
          }
        }
      }
    }
  }

  return result;
}

QPointF NativeViewport::currentPointerPosition() const {
  if (!mPointerPosition.isNull() && mPointerPosition.x() >= 0.0 &&
      mPointerPosition.y() >= 0.0 &&
      mPointerPosition.x() <= width() && mPointerPosition.y() <= height()) {
    return mPointerPosition;
  }
  return QPointF(width() * 0.5, height() * 0.5);
}

float NativeViewport::modelGizmoWorldRadius() const {
  // Retained local bounds provide a stable unit reference. Neither camera zoom nor
  // the transform being edited may resize the handles in world space.
  if (mSelectedSceneIds.size() > 1) {
    if (mModelDragActive) return mGroupGizmoRadius;
    float radius = 0.0F;
    const auto pivot = selectionPivot();
    for (const auto &corner : selectionBoundsCorners()) radius = std::max(radius, (corner - pivot).length());
    return std::max(1.0e-4F, radius) *
        (mTransformGizmoMode == TransformGizmoMode::Transform ? 0.5F : 0.3F);
  }
  return mScene->editRadius() *
         (mTransformGizmoMode == TransformGizmoMode::Transform ? 0.5F : 0.3F);
}

TransformGizmoLayout NativeViewport::modelTransformGizmo() const {
  if (!mModelSelected || !selectableModelAvailable()) {
    return {};
  }
  // A diagonal scale is defined in the object's local basis. The standalone
  // scale and combined tools therefore use that basis even when move/rotate
  // are configured for world orientation; this avoids silently introducing
  // an unrepresentable shear into the persisted TRS transform.
  const QQuaternion orientation =
      modelGizmoUsesLocalOrientation() ? mScene->mModelRotation : QQuaternion();
  auto layout = transformGizmoLayout(
      selectionPivot(), orientation, viewProjectionMatrix(),
      QSizeF(width(), height()), mTransformGizmoMode, modelGizmoWorldRadius());
  if (mSelectedSceneIds.size() > 1) {
    for (auto &axis : layout.axes) {
      axis.scaleHandle = {};
      axis.scaleLine = {};
      if (mTransformGizmoMode == TransformGizmoMode::Scale) axis.visible = false;
    }
    if (mTransformGizmoMode == TransformGizmoMode::Scale) {
      for (auto &plane : layout.planeHandles) plane.clear();
    }
  }
  return layout;
}

TransformToolStripLayout NativeViewport::transformToolStrip() const {
  return transformToolStripLayout(QSizeF(width(), height()),
                                  QFontMetricsF(font()).height());
}

QString NativeViewport::transformGizmoHandleDescription(
    const TransformGizmoHandle &handle) const {
  static const std::array<QString, 3> axes = {
      QStringLiteral("X"), QStringLiteral("Y"), QStringLiteral("Z")};
  const QString axis = handle.axis >= 0 && handle.axis < 3
                           ? axes.at(static_cast<std::size_t>(handle.axis))
                           : QString();
  switch (handle.kind) {
  case TransformGizmoHandleKind::MoveAxis:
    return QCoreApplication::translate("Workbench", "沿 %1 轴移动").arg(axis);
  case TransformGizmoHandleKind::MovePlane:
    return QCoreApplication::translate("Workbench", "在垂直于 %1 轴的平面移动").arg(axis);
  case TransformGizmoHandleKind::MoveView:
    return QCoreApplication::translate("Workbench", "沿视图平面自由移动");
  case TransformGizmoHandleKind::RotateAxis:
    return QCoreApplication::translate("Workbench", "绕 %1 轴旋转").arg(axis);
  case TransformGizmoHandleKind::RotateView:
    return QCoreApplication::translate("Workbench", "绕视图轴旋转");
  case TransformGizmoHandleKind::RotateTrackball:
    return QCoreApplication::translate("Workbench", "自由轨迹球旋转");
  case TransformGizmoHandleKind::ScaleAxis:
    return QCoreApplication::translate("Workbench", "沿局部 %1 轴缩放").arg(axis);
  case TransformGizmoHandleKind::ScalePlane:
    return QCoreApplication::translate("Workbench", "在局部 %1 平面的双轴缩放").arg(axis);
  case TransformGizmoHandleKind::ScaleUniform:
    return QCoreApplication::translate("Workbench", "等比缩放");
  case TransformGizmoHandleKind::None:
    return {};
  }
  return {};
}

void NativeViewport::updateTransformGizmoHover(const QPointF &position) {
  if (mEditToolsLocked || mModelDragActive) {
    return;
  }
  const int tool = selectableModelAvailable()
                       ? hitTestTransformToolStrip(transformToolStrip(), position)
                       : -1;
  TransformGizmoHandle handle;
  if (tool < 0 && mModelSelected &&
      hitTestNavigationGizmo(navigationGizmo(), position).part == NavigationGizmoPart::None) {
    handle = hitTestTransformGizmo(modelTransformGizmo(), position,
                                   mTransformGizmoMode);
  }
  if (tool == mTransformToolHover && handle == mTransformGizmoHover) {
    return;
  }
  mTransformToolHover = tool;
  mTransformGizmoHover = handle;

  if (tool >= 0) {
    const std::array<QString, 4> descriptions = {
        QCoreApplication::translate("Workbench", "移动工具（G）"), QCoreApplication::translate("Workbench", "旋转工具（R）"),
        QCoreApplication::translate("Workbench", "缩放工具（S）"),
        QCoreApplication::translate("Workbench", "组合变换工具")};
    if (tool < 4) {
      setToolTip(descriptions.at(static_cast<std::size_t>(tool)));
    } else {
      setToolTip(mSelectedSceneIds.size() > 1 && modelGizmoOrientationLocked()
                     ? QCoreApplication::translate("Workbench", "多选采用等比缩放，保持模型之间的比例；无需选择缩放坐标系")
                     : modelGizmoOrientationLocked()
                     ? mTransformGizmoMode == TransformGizmoMode::Scale
                           ? QCoreApplication::translate("Workbench", "局部锁定：非等比缩放必须沿模型自身轴，避免产生剪切")
                           : QCoreApplication::translate("Workbench", "局部锁定：组合工具包含缩放；切换到移动或旋转工具后可选择全局坐标")
                     : QCoreApplication::translate("Workbench", "切换全局/局部坐标系（,）"));
    }
    setCursor(tool == 4 && modelGizmoOrientationLocked()
                  ? Qt::ArrowCursor
                  : Qt::PointingHandCursor);
  } else if (handle.isValid()) {
    setToolTip(transformGizmoHandleDescription(handle) +
               QCoreApplication::translate("Workbench", " · Ctrl 吸附 · Shift 精细"));
    switch (handle.kind) {
    case TransformGizmoHandleKind::MoveAxis:
    case TransformGizmoHandleKind::MovePlane:
    case TransformGizmoHandleKind::MoveView:
      setCursor(Qt::SizeAllCursor);
      break;
    case TransformGizmoHandleKind::RotateAxis:
    case TransformGizmoHandleKind::RotateView:
    case TransformGizmoHandleKind::RotateTrackball:
      setCursor(Qt::OpenHandCursor);
      break;
    case TransformGizmoHandleKind::ScaleAxis:
    case TransformGizmoHandleKind::ScalePlane:
    case TransformGizmoHandleKind::ScaleUniform:
      setCursor(Qt::SizeFDiagCursor);
      break;
    case TransformGizmoHandleKind::None:
      break;
    }
  } else {
    setToolTip({});
    setCursor(defaultInteractionCursor(mMode));
  }
  update();
}

void NativeViewport::toggleTransformGizmoOrientation() {
  if (mEditToolsLocked) return;
  QString message;
  if (modelGizmoOrientationLocked()) {
    message = mSelectedSceneIds.size() > 1
                  ? QCoreApplication::translate("Workbench", "多选采用等比缩放，保持模型之间的比例")
                  : mTransformGizmoMode == TransformGizmoMode::Scale
                  ? QCoreApplication::translate("Workbench", "局部锁定：缩放只使用模型自身轴，避免产生剪切")
                  : QCoreApplication::translate("Workbench", "局部锁定：请切换到移动或旋转工具后再选择全局坐标");
  } else {
    mTransformGizmoLocal = !mTransformGizmoLocal;
    message = mTransformGizmoLocal ? QCoreApplication::translate("Workbench", "已切换到局部坐标系")
                                   : QCoreApplication::translate("Workbench", "已切换到全局坐标系");
  }
  setToolTip(message);
  AppTheme::showToolTip(this, mapToGlobal(currentPointerPosition().toPoint()), message);
  update();
}

void NativeViewport::activateTransformToolAt(const int toolIndex) {
  if (mEditToolsLocked) return;
  if (toolIndex == 4) {
    toggleTransformGizmoOrientation();
    return;
  }
  if (toolIndex < 0 || toolIndex > 3 || !selectableModelAvailable()) {
    return;
  }
  if (!mModelSelected) {
    selectModel();
  }
  static const std::array<TransformGizmoMode, 4> modes = {
      TransformGizmoMode::Move, TransformGizmoMode::Rotate,
      TransformGizmoMode::Scale, TransformGizmoMode::Transform};
  setModelGizmoMode(modes.at(static_cast<std::size_t>(toolIndex)));
  updateTransformGizmoHover(mPointerPosition);
}

void NativeViewport::beginTransformGizmoDrag(
    const TransformGizmoHandle &handle, const QPointF &position,
    const Qt::KeyboardModifiers modifiers) {
  if (mEditToolsLocked) return;
  if (!handle.isValid() || !mModelSelected || !selectableModelAvailable()) {
    return;
  }
  if (mSelectedSceneIds.size() > 1 &&
      (handle.kind == TransformGizmoHandleKind::ScaleAxis ||
       handle.kind == TransformGizmoHandleKind::ScalePlane)) return;
  mPointerPosition = position;
  InteractionMode operation = InteractionMode::Inspect;
  bool trackball = false;
  switch (handle.kind) {
  case TransformGizmoHandleKind::MoveAxis:
  case TransformGizmoHandleKind::MovePlane:
  case TransformGizmoHandleKind::MoveView:
    operation = InteractionMode::Move;
    break;
  case TransformGizmoHandleKind::RotateAxis:
  case TransformGizmoHandleKind::RotateView:
    operation = InteractionMode::Rotate;
    break;
  case TransformGizmoHandleKind::RotateTrackball:
    operation = InteractionMode::Rotate;
    trackball = true;
    break;
  case TransformGizmoHandleKind::ScaleAxis:
  case TransformGizmoHandleKind::ScalePlane:
  case TransformGizmoHandleKind::ScaleUniform:
    operation = InteractionMode::Scale;
    break;
  case TransformGizmoHandleKind::None:
    return;
  }
  beginModelTransform(operation, trackball);
  if (!mModelDragActive) {
    return;
  }
  const bool local = modelGizmoUsesLocalOrientation() ||
                     operation == InteractionMode::Scale;
  switch (handle.kind) {
  case TransformGizmoHandleKind::MoveAxis:
  case TransformGizmoHandleKind::RotateAxis:
  case TransformGizmoHandleKind::ScaleAxis:
    mTransformConstraint = {TransformConstraintKind::Axis, handle.axis, local};
    break;
  case TransformGizmoHandleKind::MovePlane:
  case TransformGizmoHandleKind::ScalePlane:
    mTransformConstraint = {TransformConstraintKind::Plane, handle.axis, local};
    break;
  case TransformGizmoHandleKind::MoveView:
  case TransformGizmoHandleKind::RotateView:
  case TransformGizmoHandleKind::RotateTrackball:
  case TransformGizmoHandleKind::ScaleUniform:
  case TransformGizmoHandleKind::None:
    mTransformConstraint = {};
    break;
  }
  mTransformModifiers = modifiers;
  mTransformGizmoDragActive = true;
  mTransformGizmoPress = handle;
  mTransformGizmoHover = handle;
  if (handle.kind == TransformGizmoHandleKind::RotateAxis) {
    const auto layout = modelTransformGizmo();
    mModelRotationRadiusPixels = static_cast<float>(layout.radius *
        (mTransformGizmoMode == TransformGizmoMode::Transform ? 0.84 : 0.78));
  }
  setCursor(operation == InteractionMode::Rotate
                ? Qt::ClosedHandCursor
                : defaultInteractionCursor(operation));
  setToolTip(transformGizmoHandleDescription(handle));
  update();
}

void NativeViewport::beginModelTransform(const InteractionMode mode,
                                         const bool trackball) {
  if (mEditToolsLocked || !mModelSelected || !selectableModelAvailable() ||
      (mode != InteractionMode::Move && mode != InteractionMode::Rotate &&
       mode != InteractionMode::Scale)) {
    return;
  }
  if (mModelDragActive) {
    finishModelTransform(false);
  }
  // A selected row can be waiting for its source even when the active
  // model is ready. Never create a partial or unreplayable group edit.
  for (const auto &state : mSceneStates) {
    if (mSelectedSceneIds.contains(state->id) &&
        (!state->visible || state->resourceLoading || !collectionSourceReady(*state))) return;
  }
  mGroupPivot = selectionPivot();
  mGroupPreviewPivot = mGroupPivot;
  mGroupGizmoRadius = modelGizmoWorldRadius();
  mTransformDragBefore = selectedTransforms();
  const InteractionMode previousMode = mMode;
  mMode = mode;
  mModelDragActive = true;
  mTrackballRotation = mode == InteractionMode::Rotate && trackball;
  mTransformConstraint = {};
  mTransformNumericInput.clear();
  mTransformModifiers = Qt::NoModifier;
  mModelDragStartTransform = {mScene->mModelTranslation, mScene->mModelRotation, mScene->mModelScale};
  mModelTransformStartPosition = currentPointerPosition();
  mModelTransformCurrentPosition = mModelTransformStartPosition;
  mModelDragPlaneNormal = mTarget - cameraPosition();
  if (mModelDragPlaneNormal.lengthSquared() <= 1.0e-12F) {
    mModelDragPlaneNormal = QVector3D(0.0F, 0.0F, -1.0F);
  } else {
    mModelDragPlaneNormal.normalize();
  }
  const QVector3D pivot = mGroupPivot;
  const auto center = projectPoint(pivot, viewProjectionMatrix());
  mModelTransformScreenCenter =
      center.value_or(QPointF(width() * 0.5, height() * 0.5));
  mModelRotationRadiusPixels = static_cast<float>(modelTransformGizmo().radius);
  const auto startRay = screenRay(mModelTransformStartPosition, size(),
                                  viewProjectionMatrix());
  const auto intersection =
      startRay.has_value()
          ? rayPlaneIntersection(*startRay, pivot, mModelDragPlaneNormal)
          : std::nullopt;
  mModelDragStartIntersection = intersection.value_or(pivot);
  setFocus(Qt::ShortcutFocusReason);
  setCursor(defaultInteractionCursor(mMode));
  setToolTip({});
  if (previousMode != mMode) {
    emit interactionModeChanged(mMode);
  }
  notifyModelInteractionState();
  update();
}

QVector3D NativeViewport::transformConstraintAxis() const {
  if (mTransformConstraint.axis < 0 || mTransformConstraint.axis > 2) {
    return {};
  }
  QVector3D axis;
  axis[mTransformConstraint.axis] = 1.0F;
  if (mTransformConstraint.local) {
    axis = mModelDragStartTransform.rotation.rotatedVector(axis);
  }
  return axis.normalized();
}

QString NativeViewport::transformConstraintLabel() const {
  if (mTransformConstraint.kind == TransformConstraintKind::None ||
      mTransformConstraint.axis < 0 || mTransformConstraint.axis > 2) {
    return QCoreApplication::translate("Workbench", "自由");
  }
  static const std::array<QString, 3> labels = {
      QStringLiteral("X"), QStringLiteral("Y"), QStringLiteral("Z")};
  const QString space = mTransformConstraint.local
                            ? QCoreApplication::translate("Workbench", "局部")
                            : QCoreApplication::translate("Workbench", "全局");
  return mTransformConstraint.kind == TransformConstraintKind::Plane
             ? QCoreApplication::translate("Workbench", "%1 %2 平面").arg(space, labels.at(
                                                          mTransformConstraint.axis))
             : QCoreApplication::translate("Workbench", "%1 %2 轴").arg(space, labels.at(
                                                        mTransformConstraint.axis));
}

float NativeViewport::transformSnapStep(const bool fine) const {
  const ReferenceGridScale scale = sceneGridScale();
  const float coarse = std::max(scale.displayMajorStep * 0.1F,
                                scale.minimumStep);
  return fine ? coarse * 0.1F : coarse;
}

void NativeViewport::updateModelTransform(
    const QPointF &position, const Qt::KeyboardModifiers modifiers) {
  if (!mModelDragActive) {
    return;
  }
  mModelTransformCurrentPosition = position;
  mTransformModifiers = modifiers;
  const QVector3D pivot = mGroupPivot;
  const auto startRay = screenRay(mModelTransformStartPosition, size(),
                                  viewProjectionMatrix());
  const auto currentRay =
      screenRay(position, size(), viewProjectionMatrix());
  bool numericReady = false;
  double numericValue = mTransformNumericInput.toDouble(&numericReady);
  if (numericReady && mMode == InteractionMode::Move) {
    // Numeric translation uses the shared scene unit. Convert before checking
    // representability in the active source's GPU-local coordinates.
    numericValue = numericValue * mScene->mSceneCoordinates.displayScale /
                   sourceToSceneUnitScale();
  }
  if (!std::isfinite(numericValue) ||
      std::abs(numericValue) > std::numeric_limits<float>::max()) {
    // Preserve the edit-start pose while the user corrects the number. An
    // infinite angle would otherwise normalize to an identity rotation.
    applySceneTransforms(mTransformDragBefore, false);
    mGroupPreviewPivot = mGroupPivot;
    notifyModelInteractionState();
    return;
  }
  const bool precision = modifiers.testFlag(Qt::ShiftModifier);
  const bool snap = modifiers.testFlag(Qt::ControlModifier);

  if (mMode == InteractionMode::Move) {
    QVector3D delta;
    const QVector3D axis = transformConstraintAxis();
    if (startRay.has_value() && currentRay.has_value() &&
        mTransformConstraint.kind == TransformConstraintKind::Axis) {
      const auto startParameter = rayAxisParameter(*startRay, pivot, axis);
      const auto currentParameter = rayAxisParameter(*currentRay, pivot, axis);
      if (startParameter.has_value() && currentParameter.has_value()) {
        delta = axis * (*currentParameter - *startParameter);
      }
    } else if (startRay.has_value() && currentRay.has_value()) {
      const QVector3D normal =
          mTransformConstraint.kind == TransformConstraintKind::Plane
              ? axis
              : mModelDragPlaneNormal;
      const auto start = rayPlaneIntersection(*startRay, pivot, normal);
      const auto current = rayPlaneIntersection(*currentRay, pivot, normal);
      if (start.has_value() && current.has_value()) {
        delta = *current - *start;
      }
    }
    if (precision) {
      delta *= 0.1F;
    }
    if (numericReady) {
      QVector3D direction = delta;
      if (mTransformConstraint.kind == TransformConstraintKind::Axis) {
        direction = axis;
      } else if (direction.lengthSquared() <= 1.0e-12F) {
        const OrbitFrame frame = orbitFrame(viewOrbitAngles());
        direction = QVector3D::crossProduct(mModelDragPlaneNormal,
                                            frame.upDirection);
      }
      if (direction.lengthSquared() > 1.0e-12F) {
        delta = direction.normalized() * static_cast<float>(numericValue);
      }
    }
    if (snap) {
      const float step = transformSnapStep(precision);
      if (mTransformConstraint.kind == TransformConstraintKind::Axis) {
        const float amount = QVector3D::dotProduct(delta, axis);
        delta = axis * (std::round(amount / step) * step);
      } else if (mTransformConstraint.kind == TransformConstraintKind::Plane &&
                 mTransformConstraint.local) {
        QVector3D snapped;
        for (int component = 0; component < 3; ++component) {
          if (component == mTransformConstraint.axis) {
            continue;
          }
          QVector3D localAxis;
          localAxis[component] = 1.0F;
          localAxis = mModelDragStartTransform.rotation.rotatedVector(localAxis)
                          .normalized();
          const float amount = QVector3D::dotProduct(delta, localAxis);
          snapped += localAxis * (std::round(amount / step) * step);
        }
        delta = snapped;
      } else {
        for (int component = 0; component < 3; ++component) {
          delta[component] = std::round(delta[component] / step) * step;
        }
        if (mTransformConstraint.kind == TransformConstraintKind::Plane &&
            mTransformConstraint.axis >= 0) {
          delta[mTransformConstraint.axis] = 0.0F;
        }
      }
    }
    mScene->mModelTranslation = mModelDragStartTransform.translation + delta;
    mScene->mModelRotation = mModelDragStartTransform.rotation;
    mScene->mModelScale = mModelDragStartTransform.scale;
    if (mTransformDragBefore.size() > 1) applyGroupTransform(delta, {}, 1.0F);
  } else if (mMode == InteractionMode::Rotate) {
    QQuaternion deltaRotation;
    if (mTrackballRotation) {
      deltaRotation = trackballRotationDelta(
          mModelTransformStartPosition, position, mModelTransformScreenCenter,
          mModelRotationRadiusPixels, viewMatrix());
      QVector3D rotationAxis;
      float angle = 0.0F;
      deltaRotation.getAxisAndAngle(&rotationAxis, &angle);
      if (numericReady) {
        angle = static_cast<float>(numericValue);
      } else if (precision) {
        angle *= 0.1F;
      }
      if (snap) {
        const float step = precision ? 1.0F : 5.0F;
        angle = std::round(angle / step) * step;
      }
      if (rotationAxis.lengthSquared() > 1.0e-12F) {
        deltaRotation =
            QQuaternion::fromAxisAndAngle(rotationAxis.normalized(), angle);
      }
    } else {
      QVector3D axis = transformConstraintAxis();
      if (axis.lengthSquared() <= 1.0e-12F) {
        axis = cameraPosition() - pivot;
        if (axis.lengthSquared() <= 1.0e-12F) {
          axis = QVector3D(0.0F, 0.0F, 1.0F);
        }
        axis.normalize();
      }
      float angle = 0.0F;
      if (numericReady) {
        angle = static_cast<float>(numericValue);
      } else if (mTransformConstraint.kind != TransformConstraintKind::None) {
        angle = axisRotationDragDegrees(
            mModelTransformStartPosition, position, pivot, axis,
            viewProjectionMatrix(), size(), mModelRotationRadiusPixels);
      } else {
        const QPointF start =
            mModelTransformStartPosition - mModelTransformScreenCenter;
        const QPointF current = position - mModelTransformScreenCenter;
        const float startAngle = std::atan2(static_cast<float>(-start.y()),
                                            static_cast<float>(start.x()));
        const float currentAngle = std::atan2(static_cast<float>(-current.y()),
                                              static_cast<float>(current.x()));
        angle = (currentAngle - startAngle) * 180.0F / kPi;
      }
      if (precision) {
        angle *= 0.1F;
      }
      if (snap) {
        const float step = precision ? 1.0F : 5.0F;
        angle = std::round(angle / step) * step;
      }
      deltaRotation = QQuaternion::fromAxisAndAngle(axis, angle);
    }
    mScene->mModelTranslation = mModelDragStartTransform.translation;
    mScene->mModelRotation = normalizedModelRotation(
        deltaRotation * mModelDragStartTransform.rotation);
    mScene->mModelScale = mModelDragStartTransform.scale;
    if (mTransformDragBefore.size() > 1) applyGroupTransform({}, deltaRotation, 1.0F);
  } else if (mMode == InteractionMode::Scale) {
    const QPointF startOffset =
        mModelTransformStartPosition - mModelTransformScreenCenter;
    const QPointF currentOffset = position - mModelTransformScreenCenter;
    const qreal startRadius = std::hypot(startOffset.x(), startOffset.y());
    const qreal currentRadius =
        std::hypot(currentOffset.x(), currentOffset.y());
    float factor = startRadius > 4.0
                       ? static_cast<float>(currentRadius / startRadius)
                       : std::exp(static_cast<float>(
                             (mModelTransformStartPosition.y() - position.y()) /
                             180.0));

    if (mTransformConstraint.kind == TransformConstraintKind::Axis &&
        mTransformConstraint.axis >= 0) {
      const TransformGizmoLayout startLayout = transformGizmoLayout(
          pivot, mModelDragStartTransform.rotation, viewProjectionMatrix(),
          QSizeF(width(), height()), mTransformGizmoMode, modelGizmoWorldRadius());
      const TransformGizmoAxisLayout &axisLayout =
          startLayout.axes[static_cast<std::size_t>(mTransformConstraint.axis)];
      if (startLayout.valid && axisLayout.visible) {
        QPointF direction = axisLayout.scaleEndpoint - startLayout.center;
        const qreal length = std::hypot(direction.x(), direction.y());
        if (length > 1.0) {
          direction /= length;
          const qreal startAmount = startOffset.x() * direction.x() +
                                    startOffset.y() * direction.y();
          const qreal currentAmount = currentOffset.x() * direction.x() +
                                      currentOffset.y() * direction.y();
          if (std::abs(startAmount) > 4.0) {
            factor = static_cast<float>(currentAmount / startAmount);
          }
        }
      }
    }
    if (numericReady) {
      factor = static_cast<float>(numericValue);
    } else {
      if (precision) {
        factor = 1.0F + (factor - 1.0F) * 0.1F;
      }
      if (snap) {
        const float step = precision ? 0.01F : 0.1F;
        factor = 1.0F + std::round((factor - 1.0F) / step) * step;
      }
    }
    if (!std::isfinite(factor)) {
      factor = 1.0F;
    }
    if (std::abs(factor) < 1.0e-4F) {
      factor = factor < 0.0F ? -1.0e-4F : 1.0e-4F;
    }
    factor = std::clamp(factor, -1.0e4F, 1.0e4F);

    QVector3D factors(1.0F, 1.0F, 1.0F);
    if (mTransformConstraint.kind == TransformConstraintKind::Axis &&
        mTransformConstraint.axis >= 0) {
      factors[mTransformConstraint.axis] = factor;
    } else if (mTransformConstraint.kind == TransformConstraintKind::Plane &&
               mTransformConstraint.axis >= 0) {
      for (int component = 0; component < 3; ++component) {
        if (component != mTransformConstraint.axis) {
          factors[component] = factor;
        }
      }
    } else {
      factors = QVector3D(factor, factor, factor);
    }
    QVector3D scaled(
        mModelDragStartTransform.scale.x() * factors.x(),
        mModelDragStartTransform.scale.y() * factors.y(),
        mModelDragStartTransform.scale.z() * factors.z());
    mScene->mModelTranslation = mModelDragStartTransform.translation;
    mScene->mModelRotation = mModelDragStartTransform.rotation;
    mScene->mModelScale = normalizedModelScale(scaled);
    if (mTransformDragBefore.size() > 1) applyGroupTransform({}, {}, factor);
  }
  if (mTransformDragBefore.size() <= 1 && mScene->retainedBounds &&
      (mMode == InteractionMode::Rotate || mMode == InteractionMode::Scale)) {
    // Persisted TRS is still evaluated about the imported center. Compensate
    // for that offset from the drag-start pose so the visible pivot stays
    // fixed, including mirrored/nonuniform scale and repeated numeric edits.
    const QVector3D arm = mScene->retainedBounds->center() - mScene->mSceneCenter;
    const auto oldArm = mModelDragStartTransform.rotation.rotatedVector(arm * mModelDragStartTransform.scale);
    const auto newArm = mScene->mModelRotation.rotatedVector(arm * mScene->mModelScale);
    mScene->mModelTranslation = mModelDragStartTransform.translation + (oldArm - newArm);
  }
  notifyModelInteractionState();
  update();
}

void NativeViewport::finishModelTransform(const bool commit) {
  if (!mModelDragActive) {
    return;
  }
  if (!commit) {
    applySceneTransforms(mTransformDragBefore, false);
  }
  mModelDragActive = false;
  mTransformGizmoDragActive = false;
  mTransformGizmoPress = {};
  mTrackballRotation = false;
  mTransformConstraint = {};
  mTransformNumericInput.clear();
  const InteractionMode previousMode = mMode;
  mMode = InteractionMode::Inspect;
  setCursor(defaultInteractionCursor(mMode));
  setToolTip({});
  if (previousMode != mMode) {
    emit interactionModeChanged(mMode);
  }
  if (commit) {
    commitModelTransform(previousMode);
  }
  mTransformDragBefore.clear();
  notifyModelInteractionState();
  update();
}

void NativeViewport::applyTransformConstraint(const int axis,
                                              const bool plane) {
  if (!mModelDragActive || axis < 0 || axis > 2 || mTrackballRotation) {
    return;
  }
  if (mSelectedSceneIds.size() > 1 && mMode == InteractionMode::Scale) {
    setToolTip(QCoreApplication::translate("Workbench", "多选时使用整体等比缩放，避免对不同朝向的模型产生剪切"));
    return;
  }
  const TransformConstraintKind requested =
      plane && (mMode == InteractionMode::Move ||
                mMode == InteractionMode::Scale)
          ? TransformConstraintKind::Plane
          : TransformConstraintKind::Axis;
  if (mTransformConstraint.kind != requested ||
      mTransformConstraint.axis != axis) {
    mTransformConstraint = {requested, axis,
                            mMode == InteractionMode::Scale};
  } else if (!mTransformConstraint.local) {
    mTransformConstraint.local = true;
  } else {
    mTransformConstraint = {};
  }
  updateModelTransform(mModelTransformCurrentPosition, mTransformModifiers);
}

void NativeViewport::updateTransformNumericInput(const int key,
                                                 const QString &text) {
  if (!mModelDragActive) {
    return;
  }
  if (key == Qt::Key_Backspace) {
    if (!mTransformNumericInput.isEmpty()) {
      mTransformNumericInput.chop(1);
    }
  } else if (key == Qt::Key_Delete) {
    mTransformNumericInput.clear();
  } else if (key == Qt::Key_Minus && mTransformNumericInput.isEmpty()) {
    mTransformNumericInput = QStringLiteral("-");
  } else if ((key == Qt::Key_Period || key == Qt::Key_Comma) &&
             !mTransformNumericInput.contains(QLatin1Char('.'))) {
    mTransformNumericInput += mTransformNumericInput.isEmpty()
                                  ? QStringLiteral("0.")
                                  : QStringLiteral(".");
  } else if (text.size() == 1 && text.front().isDigit()) {
    mTransformNumericInput += text;
  }
  updateModelTransform(mModelTransformCurrentPosition, mTransformModifiers);
}

QString NativeViewport::transformStatusText() const {
  if (!mModelDragActive) {
    return {};
  }
  const QString operation =
      mMode == InteractionMode::Move
          ? QCoreApplication::translate("Workbench", "G 移动")
          : mMode == InteractionMode::Scale
                ? QCoreApplication::translate("Workbench", "S 缩放")
                : mTrackballRotation ? QCoreApplication::translate("Workbench", "R R 轨迹球旋转")
                                     : QCoreApplication::translate("Workbench", "R 旋转");
  QString modifiers;
  if (mTransformModifiers.testFlag(Qt::ControlModifier)) {
    modifiers += QCoreApplication::translate("Workbench", " · 吸附");
  }
  if (mTransformModifiers.testFlag(Qt::ShiftModifier)) {
    modifiers += QCoreApplication::translate("Workbench", " · 精细");
  }
  const QString numeric = mTransformNumericInput.isEmpty()
                              ? QString()
                              : QCoreApplication::translate("Workbench", " · 输入 %1")
                                    .arg(mTransformNumericInput);
  return QCoreApplication::translate("Workbench", "%1 · %2%3%4 · 左键/Enter 确认 · 右键/Esc 取消")
      .arg(operation, transformConstraintLabel(), numeric, modifiers);
}

std::optional<QPointF>
NativeViewport::projectPoint(const QVector3D &point,
                             const QMatrix4x4 &viewProjection) const {
  const QVector4D clip = viewProjection * QVector4D(point, 1.0F);
  if (clip.w() <= 0.0001F) {
    return std::nullopt;
  }
  const QVector3D normalized = clip.toVector3DAffine();
  if (normalized.z() < -1.0F || normalized.z() > 1.0F) {
    return std::nullopt;
  }
  return QPointF((qreal(normalized.x()) * 0.5 + 0.5) * width(),
                 (1.0 - (qreal(normalized.y()) * 0.5 + 0.5)) * height());
}

namespace {
// All widths below are logical pixels. A clipped endpoint is not a real box
// corner: do not paint a handle where a side happens to leave the viewport.
struct ProjectedBoundEdge {
  QVector3D first, last; // NDC including scene depth
  bool firstCorner, lastCorner;
};

std::optional<ProjectedBoundEdge> clipBoundEdge(const QVector4D &a, const QVector4D &b) {
  double enter = 0.0, leave = 1.0;
  for (int axis = 0; axis < 3; ++axis) {
    for (const double sign : {-1.0, 1.0}) {
      const double start = a.w() + sign * a[axis];
      const double end = b.w() + sign * b[axis];
      if (!std::isfinite(start) || !std::isfinite(end) || (start < 0 && end < 0))
        return std::nullopt;
      if ((start < 0) == (end < 0)) continue;
      const double crossing = start / (start - end);
      if (start < 0) enter = std::max(enter, crossing);
      else leave = std::min(leave, crossing);
    }
  }
  if (enter >= leave) return std::nullopt;
  const auto first = a + (b - a) * float(enter);
  const auto last = b + (a - b) * float(1.0 - leave);
  if (first.w() <= 1.0e-7F || last.w() <= 1.0e-7F) return std::nullopt;
  return ProjectedBoundEdge{first.toVector3DAffine(), last.toVector3DAffine(),
                            enter == 0.0, leave == 1.0};
}

// Use one weight for the whole box. Measuring unclipped corners keeps the
// strokes stable when a large selection pans across the viewport boundary.
float compactBoundWeight(const std::array<QVector4D, 8> &clips, const QSize &viewport) {
  float left = std::numeric_limits<float>::max(), bottom = left;
  float right = -left, top = -bottom;
  for (const auto &clip : clips) {
    if (clip.w() <= 1.0e-7F) return 0.0F;
    const auto p = clip.toVector2DAffine();
    if (!std::isfinite(p.x()) || !std::isfinite(p.y())) return 0.0F;
    left = std::min(left, p.x());
    right = std::max(right, p.x());
    bottom = std::min(bottom, p.y());
    top = std::max(top, p.y());
  }
  const float span = 0.5F * std::max((right - left) * viewport.width(),
                                    (top - bottom) * viewport.height());
  return std::clamp((256.0F - span) / 128.0F, 0.0F, 1.0F);
}

// Render feathered ribbons instead of implementation-dependent wide GL lines.
// Width and corner accents remain legible on a dense grid and at high DPI.
void appendBoundEdge(QVector<ReferenceAxisVertex> &vertices, const ProjectedBoundEdge &edge,
                     const QSize &viewport, bool front, bool light, bool dragging, float compact) {
  const QVector3D delta = edge.last - edge.first;
  const float dx = delta.x() * viewport.width() * 0.5F;
  const float dy = delta.y() * viewport.height() * 0.5F;
  const float length = std::hypot(dx, dy);
  if (!std::isfinite(length) || length <= 0.5F) return;
  const QVector3D side(-2.0F * (dy / length) / viewport.width(),
                         2.0F * (dx / length) / viewport.height(), 0);
  const QVector3D accent = light ? QVector3D(0.86F, 0.39F, 0.035F) : QVector3D(1.0F, 0.72F, 0.28F);
  const QVector3D ink = light ? QVector3D(0.66F, 0.32F, 0.055F) : QVector3D(1.0F, 0.63F, 0.2F);
  const QVector3D rim = light ? QVector3D(1, 1, 1) : QVector3D(0.05F, 0.07F, 0.10F);
  const auto stroke = [&](float from, float to, const QVector3D &color, float alpha, float width) {
    const QVector3D a = edge.first + delta * (from / length);
    const QVector3D b = edge.first + delta * (to / length);
    const auto vertex = [&](const QVector3D &point, float offset, float opacity) {
      const QVector3D p = point + side * offset;
      return ReferenceAxisVertex{p.x(), p.y(), p.z(), color.x(), color.y(), color.z(), opacity};
    };
    const float inner = std::max(0.0F, (width - 0.8F) * 0.5F);
    const float outer = inner + 0.8F;
    const auto band = [&](float l, float r, float al, float ar) {
      const auto p = vertex(a, l, al), q = vertex(a, r, ar);
      const auto s = vertex(b, l, al), t = vertex(b, r, ar);
      vertices.append(p); vertices.append(q); vertices.append(s);
      vertices.append(s); vertices.append(q); vertices.append(t);
    };
    band(-outer, -inner, 0, alpha);
    if (inner > 0) band(-inner, inner, alpha, alpha);
    band(inner, outer, alpha, 0);
  };
  if (!dragging) {
    // A continuous ribbon can cover the outermost row of a flat scan or
    // tint the silhouette of a splat. Keep the side open between corners.
    const float cap = std::min(std::lerp(15.0F, 5.0F, compact), length * 0.16F);
    const float width = front ? std::lerp(1.35F, 1.0F, compact) : 0.9F;
    const auto mark = [&](float from, float to) {
      if (front) stroke(from, to, rim, 0.34F, width + 1.1F);
      stroke(from, to, front ? accent : ink, front ? 0.88F : 0.40F, width);
    };
    if (edge.firstCorner) mark(0, cap);
    if (edge.lastCorner) mark(length - cap, length);
    // Both corners are outside the viewport. Indicate the intersecting
    // side without inventing a corner at either clipping boundary.
    if (!edge.firstCorner && !edge.lastCorner)
      stroke(0, length, ink, front ? 0.35F : 0.2F, 0.9F);
    return;
  }
  if (!front) {
    // Recess the three back-facing edges. Dashes are uniform after projection.
    const float pitch = std::max(9.0F, length / 160.0F);
    for (float at = 0; at < length; at += pitch)
      stroke(at, std::min(at + pitch * 0.54F, length), ink, 0.52F, 1.0F);
    return;
  }
  // Both themes use the same continuous depth cues during a transform.
  const float cap = std::min(std::lerp(12.0F, 5.0F, compact), length * 0.18F);
  const float width = std::lerp(1.6F, 1.25F, compact);
  const float capWidth = width + std::lerp(1.15F, 0.55F, compact);
  stroke(0, length, rim, std::lerp(0.48F, 0.28F, compact), width + 1.6F);
  stroke(0, length, ink, 0.9F, width);
  if (length > 7.0F) {
    if (edge.firstCorner) stroke(0, cap, accent, 0.98F, capWidth);
    if (edge.lastCorner) stroke(length - cap, length, accent, 0.98F, capWidth);
  }
}
} // namespace

void NativeViewport::drawDepthAwareModelBounds(const QMatrix4x4 &modelViewProjection) {
  if (mEditToolsLocked || !mModelSelected || !selectableModelAvailable() || size().isEmpty() ||
      !mDepthOverlayShaderReady || !mDepthOverlayProgram || !mDepthOverlayProgram->isLinked() ||
      !mDepthOverlayBuffer.isCreated() || !mDepthOverlayVertexArray.isCreated()) return;

  const auto [low, high] = mScene->selectionOutline(mTightSelectionBounds);
  bool invertible = false;
  const auto inverse = modelMatrix().inverted(&invertible);
  if (!invertible) return;
  const auto eye = inverse.map(cameraPosition());
  const auto towardEye = inverse.mapVector(orbitFrame(viewOrbitAngles()).cameraOffsetDirection);
  int collapsed = 0, nearLow = 0, nearHigh = 0;
  for (int axis = 0; axis < 3; ++axis) {
    const int bit = 1 << axis;
    if (low[axis] == high[axis]) collapsed |= bit;
    if (mOrthographic ? towardEye[axis] < 0 : eye[axis] < low[axis]) nearLow |= bit;
    if (mOrthographic ? towardEye[axis] > 0 : eye[axis] > high[axis]) nearHigh |= bit;
  }
  std::array<QVector4D, 8> clips;
  for (int i = 0; i < 8; ++i)
    clips[i] = modelViewProjection * QVector4D(i & 1 ? high.x() : low.x(),
                                              i & 2 ? high.y() : low.y(),
                                              i & 4 ? high.z() : low.z(), 1);

  QVector<DepthOverlayVertex> vertices;
  vertices.reserve(2048);
  const bool light = lightViewport();
  const float compact = compactBoundWeight(clips, size());
  for (const bool front : {false, true}) {
    for (int corner = 0; corner < 8; ++corner) {
      if (corner & collapsed) continue; // Flat scans have only four distinct sides.
      for (const int bit : {1, 2, 4}) {
        if (bit & (corner | collapsed)) continue;
        const int adjacent = 7 ^ bit;
        const bool facing = collapsed != 0 ||
            (((~corner & nearLow) | (corner & nearHigh)) & adjacent) != 0;
        if (facing != front) continue;
        const auto edge = clipBoundEdge(clips[corner], clips[corner | bit]);
        if (edge) appendBoundEdge(vertices, *edge, size(), front, light, mModelDragActive, compact);
      }
    }
  }
  if (vertices.isEmpty()) return;

  // Test the original interpolated scene depth. Selection never writes depth
  // or creates a physical hit surface over a mesh, splat or peer layer.
  glEnable(GL_DEPTH_TEST);
  glDepthFunc(GL_LEQUAL);
  glDepthMask(GL_FALSE);
  glDisable(GL_CULL_FACE);
  glEnable(GL_BLEND);
  glEnable(GL_MULTISAMPLE);
  glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  mDepthOverlayProgram->bind();
  mDepthOverlayProgram->setUniformValue("viewProjection", QMatrix4x4());
  {
    QOpenGLVertexArrayObject::Binder binder(&mDepthOverlayVertexArray);
    mDepthOverlayBuffer.bind();
    mDepthOverlayBuffer.allocate(vertices.constData(), int(vertices.size() * sizeof(DepthOverlayVertex)));
    glDrawArrays(GL_TRIANGLES, 0, GLsizei(vertices.size()));
    mDepthOverlayBuffer.release();
  }
  mDepthOverlayProgram->release();
  glDepthMask(GL_TRUE);
  glDepthFunc(GL_LESS);
  glDisable(GL_BLEND);
}

namespace {
struct ProjectedImagePlane final {
  QPolygonF visible;
  QTransform imageToScreen;
};

QPointF imagePlaneScreenPoint(const QVector4D &p, const QSizeF &viewport) {
  return {(1. + double(p.x()) / p.w()) * viewport.width() * .5,
          (1. - double(p.y()) / p.w()) * viewport.height() * .5};
}

std::optional<ProjectedImagePlane> projectImagePlane(
    const QVector4D &origin, const QVector4D &u, const QVector4D &v,
    const double referenceW, const QSizeF &viewport) {
  if (viewport.isEmpty() || !std::isfinite(referenceW)) return std::nullopt;
  const auto distance = [](const QVector4D &p, const int face) -> double {
    const double w = p.w(), coordinate = p[face / 2];
    return face % 2 ? w - coordinate : w + coordinate;
  };
  QList<QVector4D> polygon{origin, origin + u, origin + u + v, origin + v};
  // Clip in homogeneous space, but keep the original UV range. A plane
  // crossing the near plane must not wrap or stretch the remaining image.
  for (int face = 0; face < 6 && !polygon.isEmpty(); ++face) {
    if (std::all_of(polygon.cbegin(), polygon.cend(),
                    [&](const auto &p) { return distance(p, face) >= 0; })) continue;
    QList<QVector4D> kept;
    auto previous = polygon.constLast();
    double a = distance(previous, face);
    for (const auto &point : std::as_const(polygon)) {
      const double b = distance(point, face);
      if (!std::isfinite(a) || !std::isfinite(b)) return std::nullopt;
      if ((a >= 0) != (b >= 0)) kept.append(previous + (point - previous) * float(a / (a - b)));
      if (b >= 0) kept.append(point);
      previous = point;
      a = b;
    }
    polygon = std::move(kept);
  }
  if (polygon.size() < 3) return std::nullopt;
  QPolygonF visible;
  for (const auto &point : std::as_const(polygon)) {
    if (!(point.w() > 0)) return std::nullopt;
    const auto screen = imagePlaneScreenPoint(point, viewport);
    if (!std::isfinite(screen.x()) || !std::isfinite(screen.y())) return std::nullopt;
    visible.append(screen);
  }
  const double w = std::max(std::abs(referenceW), 1.e-12);
  const auto hx = [&](const QVector4D &p) {
    return viewport.width() * .5 * (double(p.w()) + p.x()) / w;
  };
  const auto hy = [&](const QVector4D &p) {
    return viewport.height() * .5 * (double(p.w()) - p.y()) / w;
  };
  const QTransform uv(hx(u), hy(u), u.w() / w, hx(v), hy(v), v.w() / w,
                      hx(origin), hy(origin), origin.w() / w);
  return ProjectedImagePlane{std::move(visible), uv};
}
} // namespace

QList<NativeViewport::ProjectedCameraCard> NativeViewport::projectCameraCards(
    const QMatrix4x4 &viewProjection) const {
  QList<ProjectedCameraCard> cards;
  const auto &planes = mScene->mCameraGeometry.imagePlanes;
  cards.reserve(planes.size());
  const float markerScale = CameraMarkerSettings::instance().scale();
  const QSizeF viewport(size());
  for (const auto &plane : planes) {
    const QVector4D clip = viewProjection * QVector4D(plane.position, 1.0F);
    // A source camera being looked through has no visible marker of its own.
    if (!(clip.w() > 0) || !std::isfinite(clip.w()) || !std::isfinite(clip.z()) ||
        std::abs(clip.z()) > clip.w()) continue;
    const QVector4D right = viewProjection * QVector4D(plane.rightExtent * markerScale, 0);
    const QVector4D down = viewProjection * QVector4D(plane.downExtent * markerScale, 0);
    const QVector4D origin = clip-right-down, u = 2.F*right, v = 2.F*down;
    auto image = projectImagePlane(origin, u, v, clip.w(), viewport);
    if (!image) continue;
    cards.append({plane.cameraIndex, std::move(image->visible), imagePlaneScreenPoint(clip, viewport),
                  clip.z() / clip.w(), image->imageToScreen});
  }
  std::stable_sort(cards.begin(), cards.end(), [](const auto &a, const auto &b) {
    return a.depth > b.depth;
  });
  return cards;
}

qsizetype NativeViewport::cameraCardAt(const QPointF &position) const {
  if (mPhotoFootprint && mCalibratedPhotoInFront &&
      mPhotoFootprint->photo.containsPoint(position, Qt::OddEvenFill)) return -1;
  if (!mShowCameras || !mScene->visible || !camerasAvailable() || mFrontPhotoBounds.contains(position)) return -1;
  const auto cards = projectCameraCards(viewProjectionMatrix() * modelMatrix());
  if (mShowCameraLabels) {
    for (const auto &label : placeCameraLabels(cards))
      if (label.box.contains(position)) return label.index;
  }
  // Visible faces take precedence over a neighbour's accessibility halo. For
  // very small/edge-on cards use the nearest center; ties stay frontmost.
  qsizetype nearest = -1;
  qreal best = 4.;
  for (auto it = cards.crbegin(); it != cards.crend(); ++it) {
    if (it->plane.containsPoint(position, Qt::OddEvenFill)) return it->index;
    const auto gap = QLineF(position, it->center).length();
    if (gap < best || (gap == best && nearest < 0)) { best = gap; nearest = it->index; }
  }
  return nearest;
}

QList<NativeViewport::ProjectedCameraLabel> NativeViewport::placeCameraLabels(
    const QList<ProjectedCameraCard> &cards) const {
  constexpr int maximumLabels = 64;
  const QRectF canvas = QRectF(rect()).adjusted(8, 8, -8, -30);
  if (canvas.width() < 120 || canvas.height() < 64) return {};
  const QFontMetricsF metrics(font());
  const qreal labelHeight = std::ceil(metrics.height()) + 6;
  const qreal maxText = std::min(qreal(244), canvas.width() * .38);
  // The photo status shares the HUD's header/processing stack.
  const qreal hudBottom = mShowCalibratedPhoto
      ? qMax(70., (mProcessingStage.isEmpty() ? 3. : 5.) * metrics.height() + 36.)
      : 70.;
  // Cards are already back-to-front. Give the selected camera first refusal
  // of scarce label space, then nearer cameras, without changing draw order.
  QList<const ProjectedCameraCard *> order;
  order.reserve(cards.size());
  for (auto it = cards.crbegin(); it != cards.crend(); ++it) {
    if (it->index == mHighlightedCameraPhoto) order.prepend(&*it);
    else order.append(&*it);
  }
  QList<ProjectedCameraLabel> labels;
  for (const auto *card : order) {
    const auto photo = mCalibratedPhotos.constFind(card->index);
    auto name = cameraPhotoContextMatches() && photo != mCalibratedPhotos.cend()
        ? photo->imageName : cameraPhotoName(card->index);
    if (name.isEmpty()) continue;
    name = metrics.elidedText(name, Qt::ElideMiddle, maxText);
    const qreal labelWidth = std::ceil(metrics.horizontalAdvance(name)) + 10;
    const auto shape = card->plane.boundingRect();
    constexpr qreal gap = 10;
    const auto &p = card->center;
    const std::array<QPointF, 8> candidates{
        QPointF(shape.right() + gap, shape.top() - labelHeight - gap),
        QPointF(shape.left() - labelWidth - gap, shape.top() - labelHeight - gap),
        QPointF(shape.right() + gap, shape.bottom() + gap),
        QPointF(shape.left() - labelWidth - gap, shape.bottom() + gap),
        QPointF(shape.right() + gap, p.y() - labelHeight / 2),
        QPointF(shape.left() - labelWidth - gap, p.y() - labelHeight / 2),
        QPointF(p.x() - labelWidth / 2, shape.top() - labelHeight - gap),
        QPointF(p.x() - labelWidth / 2, shape.bottom() + gap)};
    for (const auto &position : candidates) {
      const QRectF box(position, QSizeF(labelWidth, labelHeight));
      if (!canvas.contains(box)) continue;
      // Leave room for the persistent heading and navigation controls.
      if (box.top() < hudBottom && (mShowCalibratedPhoto || box.left() < 270 || box.right() > width() - 90))
        continue;
      if (box.bottom() > height() - 210 && box.right() > width() - 68) continue;
      const auto padded = box.adjusted(-4, -3, 4, 3);
      if (std::any_of(labels.cbegin(), labels.cend(), [&](const auto &other) { return padded.intersects(other.box); }) ||
          std::any_of(cards.cbegin(), cards.cend(), [&](const auto &other) { return padded.contains(other.center); }))
        continue;
      const QPointF contact(std::clamp(p.x(), box.left(), box.right()),
                           std::clamp(p.y(), box.top(), box.bottom()));
      labels.append({card->index, box, QLineF(p, contact), name});
      break;
    }
    if (labels.size() >= maximumLabels) break;
  }
  return labels;
}

void NativeViewport::queueCameraThumbnails(const QList<ProjectedCameraCard> &cards) {
  if (!mShowCameraPhotos || !cameraPhotoContextMatches() || mCameraPhotoReferences.isEmpty()) return;
  QList<qsizetype> wanted;
  if (mCameraPhotoReferences.contains(mHighlightedCameraPhoto))
    wanted.append(mHighlightedCameraPhoto);
  constexpr qsizetype maxThumbnails = 64;
  for (auto it = cards.crbegin(); it != cards.crend() && wanted.size() < maxThumbnails; ++it) {
    if (it->index != mHighlightedCameraPhoto && mCameraPhotoReferences.contains(it->index))
      wanted.append(it->index);
  }
  if (wanted != mWantedCameraThumbnails) mWantedCameraThumbnails = std::move(wanted);
  if (mCameraThumbBusy || mCameraThumbPumpQueued) return;
  for (const auto index : mWantedCameraThumbnails) {
    if (mCameraThumbnails.contains(index)) continue;
    mCameraThumbPumpQueued = true;
    // No file reads, hashes or watcher registration during painting.
    QTimer::singleShot(0, this, [this] {
      mCameraThumbPumpQueued = false;
      readNextCameraThumbnail();
    });
    break;
  }
}

void NativeViewport::readNextCameraThumbnail() {
  if (mCameraThumbBusy || !isVisible() || !mShowCameras || !mShowCameraPhotos ||
      !cameraPhotoContextMatches()) return;
  const QSet<qsizetype> wanted(mWantedCameraThumbnails.cbegin(), mWantedCameraThumbnails.cend());
  for (auto it = mCameraThumbnails.begin(); it != mCameraThumbnails.end();) {
    if (wanted.contains(it.key())) { ++it; continue; }
    if (mCameraPhotoFiles) {
      const auto old = mCameraPhotoReferences.value(it.key());
      const auto path = QDir(old.datasetRoot).filePath(old.relativePath);
      if (mCameraPhotoFiles->files().contains(path)) mCameraPhotoFiles->removePath(path);
    }
    it = mCameraThumbnails.erase(it);
  }
  for (const auto index : mWantedCameraThumbnails) {
    if (mCameraThumbnails.contains(index)) continue;
    const auto ref = mCameraPhotoReferences.value(index);
    const auto epoch = mCameraPhotoEpoch;
    const auto generation = epoch->load();
    auto *watcher = new QFutureWatcher<CameraPhotoRead>(this);
    mCameraThumbBusy = true;
    connect(watcher, &QFutureWatcher<CameraPhotoRead>::finished, this,
        [this, watcher, index, ref, generation] {
          const auto result = watcher->result();
          watcher->deleteLater();
          mCameraThumbBusy = false;
          if (generation == mCameraPhotoEpoch->load() && cameraPhotoContextMatches() &&
              mWantedCameraThumbnails.contains(index) && result.status != CameraPhotoStatus::Cancelled) {
            mCameraThumbnails.insert(index, result);
            if (!result.pixels.isNull()) {
              if (!mCameraPhotoFiles) {
                mCameraPhotoFiles = new QFileSystemWatcher(this);
                connect(mCameraPhotoFiles, &QFileSystemWatcher::fileChanged, this, [this](const QString &path) {
                  for (auto it = mCameraThumbnails.begin(); it != mCameraThumbnails.end(); ++it) {
                    const auto watched = mCameraPhotoReferences.value(it.key());
                    if (QDir(watched.datasetRoot).filePath(watched.relativePath) == path)
                      it.value() = {{}, QFileInfo(path).isFile() ? CameraPhotoStatus::Changed : CameraPhotoStatus::Missing};
                  }
                  update();
                });
              }
              const auto path = QDir(ref.datasetRoot).filePath(ref.relativePath);
              if (!mCameraPhotoFiles->files().contains(path) && !mCameraPhotoFiles->addPath(path))
                mCameraThumbnails[index] = {{}, QFileInfo(path).isFile() ?
                    CameraPhotoStatus::Unreadable : CameraPhotoStatus::Missing};
            }
            update();
          }
          readNextCameraThumbnail();
        });
    watcher->setFuture(QtConcurrent::run([ref, epoch, generation] {
      return readCameraPhoto(ref, QSize(160,112), [epoch,generation] { return epoch->load() != generation; });
    }));
    break;
  }
}

void NativeViewport::drawCameraTrajectory(QPainter &painter,
                                          const QMatrix4x4 &viewProjection) {
  if (!mScene->visible || !mShowCameras || !camerasAvailable()) {
    return;
  }

  const float markerScale = CameraMarkerSettings::instance().scale();
  const auto drawSegments = [this, &painter, &viewProjection, markerScale](
                                const QList<CameraLineSegment> &segments) {
    QList<QLineF> projectedLines;
    projectedLines.reserve(segments.size());
    for (const CameraLineSegment &segment : segments) {
      auto a = segment.start, b = segment.end;
      if (segment.imagePlane >= 0 && markerScale != 1.F) {
        const auto &eye = mScene->mCameraGeometry.imagePlanes[segment.imagePlane].position;
        a = eye + (a-eye)*markerScale;
        b = eye + (b-eye)*markerScale;
      }
      const auto start = projectPoint(a, viewProjection);
      const auto end = projectPoint(b, viewProjection);
      if (start.has_value() && end.has_value()) {
        projectedLines.append(QLineF(*start, *end));
      }
    }
    if (!projectedLines.isEmpty()) {
      painter.drawLines(projectedLines);
    }
  };

  painter.save();
  painter.setRenderHint(QPainter::Antialiasing, true);
  painter.setBrush(Qt::NoBrush);
  if (mShowCameraRecordOrder) {
    painter.setPen(QPen(themeInk(QColor(109, 160, 255, 160),
                                 QColor(43, 103, 190, 155)), 1.25, Qt::DashLine,
                        Qt::RoundCap, Qt::RoundJoin));
    drawSegments(mScene->mCameraGeometry.path);
  }
  if (mShowCameraFrustums) {
    painter.setPen(QPen(themeInk(QColor(84, 209, 122, 185),
                                 QColor(31, 139, 77, 190)), 1.0, Qt::SolidLine,
                        Qt::RoundCap, Qt::RoundJoin));
    drawSegments(mScene->mCameraGeometry.frustums);
  }
  const auto cards = projectCameraCards(viewProjection);
  queueCameraThumbnails(cards);
  const auto labels = mShowCameraLabels ? placeCameraLabels(cards) : QList<ProjectedCameraLabel>{};
  const auto labelAccent = themeInk(QColor(255,203,119), QColor(171,97,10));
  for (const auto &label : labels) {
    painter.setPen(QPen(label.index == mHighlightedCameraPhoto ? labelAccent :
        themeInk(QColor(189,208,231,190), QColor(55,77,100,196)), 1.0));
    painter.drawLine(label.leader);
  }
  const auto edge = themeInk(QColor(124, 186, 247, 211), QColor(35, 97, 162, 211));
  const auto fill = themeInk(QColor(72, 145, 236, 56), QColor(42, 122, 212, 49));
  const QPen framePen(edge, 1., Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
  const QPen topPen(themeInk(QColor(184,219,255,232), QColor(32,83,139,228)),
                    1.5, Qt::SolidLine, Qt::RoundCap);
  const ProjectedCameraCard *selected = nullptr;
  const bool usePhotos = mShowCameraPhotos && cameraPhotoContextMatches();
  for (const auto &card : cards) {
    painter.setPen(framePen);
    painter.setBrush(fill);
    painter.drawPolygon(card.plane);
    if (usePhotos && mWantedCameraThumbnails.contains(card.index)) {
      const auto thumb = mCameraThumbnails.constFind(card.index);
      if (thumb != mCameraThumbnails.cend() && !thumb->pixels.isNull() &&
          card.imageToScreen.isInvertible()) {
        const auto &pose = mScene->mCameraTrajectory.cameras()[card.index];
        const double aspect = pose.width > 0 && pose.height > 0 ?
            double(pose.width) / double(pose.height) : 1. / .65;
        const QSizeF fit = QSizeF(thumb->pixels.size()).scaled(QSizeF(.9*aspect, .9), Qt::KeepAspectRatio);
        const QSizeF normalized(fit.width()/aspect, fit.height());
        painter.save();
        QPainterPath mask;
        mask.addPolygon(card.plane);
        painter.setClipPath(mask, Qt::IntersectClip);
        painter.setWorldTransform(card.imageToScreen, true);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        painter.drawImage(QRectF(QPointF((1-normalized.width())/2, (1-normalized.height())/2),
                                 normalized), thumb->pixels);
        painter.restore();
      }
    }
    // A short, inset image-top mark makes roll legible without extra rays.
    // Never bridge a clipped edge or the projective pole to draw a decoration.
    const auto &uv = card.imageToScreen;
    const QPointF left(.32,.035), right(.68,.035);
    const auto wAt = [&](QPointF p) { return uv.m13()*p.x() + uv.m23()*p.y() + uv.m33(); };
    if (wAt(left)>0. && wAt(right)>0.) {
      const QLineF top(uv.map(left),uv.map(right));
      if (top.length()>=5. && card.plane.containsPoint(top.p1(),Qt::OddEvenFill) &&
                              card.plane.containsPoint(top.p2(),Qt::OddEvenFill)) {
        painter.setPen(topPen); painter.drawLine(top);
      }
    }
    if (card.index == mHighlightedCameraPhoto) selected = &card;
  }
  // Keep the selected rim legible even when another image lies in front of
  // part of it. Thumbnail compositing and picking still use true depth.
  if (selected) {
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(themeInk(QColor(255,203,119), QColor(230,146,29)), 2.0,
                        Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.drawPolygon(selected->plane);
  }
  painter.setFont(font());
  for (const auto &label : labels) {
    const bool selected = label.index == mHighlightedCameraPhoto;
    painter.setPen(QPen(selected ? labelAccent : themeInk(QColor(128,153,178,122), QColor(92,123,157,113)), 1));
    painter.setBrush(themeInk(QColor(29,39,52,236), QColor(251,253,255,242)));
    painter.drawRoundedRect(label.box, 3, 3);
    painter.setPen(selected ? labelAccent : themeInk(QColor(231,241,253), QColor(29,48,69)));
    painter.drawText(label.box.adjusted(5,0,-5,0), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, label.text);
  }
  painter.restore();
}

std::optional<float> NativeViewport::captureSubjectDistance(const qsizetype index) const {
  const auto &poses = mScene->mCameraTrajectory.cameras();
  // Locate is available before a protected project's photo index is bound.
  // Only use the current model's pose geometry here, never image readiness.
  if (index < 0 || index >= poses.size() || poses.size() < 3) return std::nullopt;
  // A turntable's viewing rays converge on the subject, whereas the bounds
  // of a reconstruction can include distant floaters. Estimate a display
  // distance only, never a surface depth or a change to camera calibration.
  const auto model = modelMatrix();
  const auto &coordinates = mScene->mSceneCoordinates;
  const auto centre = coordinates.localFromGlobal(poses[index].globalPosition);
  const auto axis = model.mapVector(poses[index].forward).normalized();
  std::array<float,64> depths;
  size_t count = 0;
  const qsizetype step = 1 + (poses.size()-1)/qsizetype(depths.size());
  for (qsizetype i=0; i<poses.size(); i+=step) {
    if (i == index) continue;
    const auto other = model.mapVector(poses[i].forward).normalized();
    const float cosine = QVector3D::dotProduct(axis,other);
    const float denom = 1.F-cosine*cosine;
    if (denom < .04F) continue; // near-parallel or antiparallel
    const auto baseline = model.mapVector(coordinates.localFromGlobal(poses[i].globalPosition)-centre);
    const float b = QVector3D::dotProduct(baseline,other);
    const float depth = (QVector3D::dotProduct(baseline,axis)-cosine*b)/denom;
    const float second = depth*cosine-b;
    if (!(depth > 1.e-6F && second > 1.e-6F) || !std::isfinite(depth) || !std::isfinite(second)) continue;
    if ((depth*axis-second*other-baseline).length() > .1F*std::min(depth,second)) continue;
    depths[count++] = depth;
  }
  if (count < 2) return std::nullopt;
  std::sort(depths.begin(),depths.begin()+count);
  const float middle = depths[count/2];
  if (depths[3*count/4]-depths[count/4] > .3F*middle) return std::nullopt;
  return middle;
}

bool NativeViewport::registerCapture(const qsizetype index, PhotoProjectionFrame &frame,
                                     const QMatrix4x4 &view, const QMatrix4x4 &projection,
                                     const QSize &raster) const {
  // Only the optional sheet and background continuation need a sensor
  // rectangle. The default surface fit never uses this plane.
  if (raster.isEmpty() || frame.captureRaster.isEmpty()) return false;
  auto cameraToView = view * frame.captureView.inverted();
  if (mPhotoMode == PhotoMode::Surface && cameraToView(2,2) <= .1F) return false;
  const auto &k = frame.captureProjection;
  const float targetDepth = -frame.captureView.map(mTarget).z();
  const float depth = frame.sameOpticalCenter ? 1.F :
      captureSubjectDistance(index).value_or(targetDepth > 1.e-6F ? targetDepth : mDistance);
  if (!(depth > 0.F) || !std::isfinite(depth)) return false;
  // At capture Z=-depth invert the calibrated X/Y rows, including skew
  // and principal point. Keep W for perspective-correct image sampling.
  QMatrix4x4 plane;
  plane(1,1) = depth/k(1,1);
  plane(1,3) = k(1,2)*plane(1,1);
  plane(0,0) = depth/k(0,0);
  plane(0,1) = -k(0,1)*plane(1,1)/k(0,0);
  plane(0,3) = (depth*k(0,2)-k(0,1)*plane(1,3))/k(0,0);
  plane(2,3) = -depth;
  if (mPhotoMode == PhotoMode::Sheet && !frame.sameOpticalCenter) {
    // A locked or still-decoding photo can turn edge-on (even backwards)
    // during a sweep. Tilt only the display sheet around the optical-axis
    // intersection, never the navigation camera or the calibrated pose.
    const auto anchor = cameraToView.map(QVector3D(0,0,-depth));
    if (!(-anchor.z() > 1.e-6F)) return false;
    const auto normal = cameraToView.mapVector(QVector3D(0,0,1)).normalized();
    const float tilt = std::acos(std::clamp(normal.z(), -1.F, 1.F));
    float limit = radians(65.F);
    if (!mOrthographic) {
      // Leave every corner in front of the eye, even with an off-centre
      // principal point or skew, and avoid a reversed image after a pan.
      const float extent = std::hypot(std::abs(plane(0,0))+std::abs(plane(0,1))+std::abs(plane(0,3)),
                                      std::abs(plane(1,1))+std::abs(plane(1,3)));
      const float offAxis = std::atan2(std::hypot(anchor.x(),anchor.y()), -anchor.z());
      limit = std::min({limit, std::max(0.F,radians(85.F)-offAxis),
                        std::asin(std::min(1.F, -.9F*anchor.z()/std::max(extent,1.e-6F)))});
    }
    if (tilt > limit) {
      auto axis = QVector3D::crossProduct(normal, QVector3D(0,0,1));
      if (axis.lengthSquared() < 1.e-10F) axis = cameraToView.mapVector(QVector3D(0,1,0));
      QMatrix4x4 adjust;
      adjust.translate(anchor);
      adjust.rotate((tilt-limit)*180.F/kPi,axis.normalized());
      adjust.translate(-anchor);
      cameraToView = adjust * cameraToView;
    }
  }
  auto film = projection*cameraToView*plane;
  film.setRow(2,QVector4D(0,0,1,0));
  film.setColumn(2,QVector4D(0,0,1,0));
  bool invertible = false;
  frame.screenToImage = film.inverted(&invertible);
  if (!invertible) return false;
  for (const auto &corner : {QPointF(-1,1),QPointF(1,1),QPointF(1,-1),QPointF(-1,-1)}) {
    const auto p = film * QVector4D(float(corner.x()),float(corner.y()),0,1);
    if (!(p.w() > 1.e-6F)) return false;
    const auto xy = p.toVector2DAffine();
    if (!std::isfinite(xy.x()) || !std::isfinite(xy.y())) return false;
    frame.outline << QPointF((1+xy.x())*width()*.5,(1-xy.y())*height()*.5);
  }
  return frame.outline.intersects(QPolygonF(QRectF(rect())));
}

std::optional<NativeViewport::PhotoProjectionFrame> NativeViewport::calibratedPhotoFrame(
    const qsizetype index, const QMatrix4x4 &view, const QMatrix4x4 &projection, const QSize &raster) const {
  const auto &poses = mScene->mCameraTrajectory.cameras();
  if (index < 0 || index >= poses.size()) return std::nullopt;
  const auto &pose = poses[index];
  const auto &k = mCalibratedPhotos.constFind(index)->intrinsics;
  const auto model = modelMatrix();
  const auto eye = model.map(mScene->mSceneCoordinates.localFromGlobal(pose.globalPosition));
  const auto direction = model.mapVector(pose.forward);
  const float scale = direction.length();
  const auto forward = direction.normalized();
  const auto right = QVector3D::crossProduct(forward, model.mapVector(-pose.imageDown)).normalized();
  const auto up = QVector3D::crossProduct(right, forward);
  const float radius = mScene->mSceneRadius * scale;
  float farPlane = (model.map(mScene->mSceneCenter) - eye).length() + 2.0F * radius;
  if (!std::isfinite(farPlane) || right.lengthSquared() < 0.9F) return std::nullopt;
  farPlane = std::max(1.e-5F, farPlane);
  float nearPlane = farPlane / 32768.0F;
  const auto clipping = mScene->mCameraTrajectory.clipping();
  const double units = mScene->mSceneCoordinates.displayScale * scale;
  const double near = std::max(clipping.value(QStringLiteral("znear")).toDouble(),
                               clipping.value(QStringLiteral("backend_near")).toDouble()) * units;
  const double far = clipping.value(QStringLiteral("zfar")).toDouble() * units;
  if (near > 0. && far > near && far < std::numeric_limits<float>::max() && float(near) < float(far)) {
    nearPlane = float(near);
    farPlane = float(far);
  }

  PhotoProjectionFrame frame;
  frame.captureView.setRow(0, QVector4D(right, -QVector3D::dotProduct(right, eye)));
  frame.captureView.setRow(1, QVector4D(up, -QVector3D::dotProduct(up, eye)));
  frame.captureView.setRow(2, QVector4D(-forward, QVector3D::dotProduct(forward, eye)));
  frame.captureProjection.perspective(45.F, 1.F, nearPlane, farPlane);
  frame.captureProjection(0,0) = float(2.*k[0]/k[5]);
  frame.captureProjection(0,1) = float(-2.*k[4]/k[5]);
  frame.captureProjection(0,2) = float(1.-2.*k[2]/k[5]);
  frame.captureProjection(1,1) = float(2.*k[1]/k[6]);
  frame.captureProjection(1,2) = float(2.*k[3]/k[6]-1.);
  frame.captureRaster = QSize(int(k[5]), int(k[6]));
  const auto finiteMatrix = [](const QMatrix4x4 &m) {
    return std::all_of(m.constData(), m.constData() + 16,
                       [](float v) { return std::isfinite(v); });
  };
  bool invertible = false;
  frame.inverseViewProjection = (projection * view).inverted(&invertible);
  if (!invertible || !finiteMatrix(frame.captureView) || !finiteMatrix(frame.captureProjection) ||
      !finiteMatrix(frame.inverseViewProjection)) return std::nullopt;
  // Rays from the actual capture eye can display the complete original field
  // without geometry: depth cancels. A translated/orthographic view cannot.
  frame.sameOpticalCenter = !mOrthographic &&
      (cameraPosition() - eye).length() <= std::max(1.e-7F, radius * 1.e-5F);
  // Only an explicit visit to this exact capture can compare the full
  // calibrated field without depth. A locked different photo, or a free
  // orbit passing the same optical centre, still needs surface support.
  const bool comparingCapture = mCameraViewActive && frame.sameOpticalCenter &&
      !mLocatedPhotoKey.isEmpty() && mLocatedPhotoKey == calibratedPhotoKey(index);
  frame.fitToSurface = fittedPhotoMode() && !comparingCapture;
  frame.opaqueCover = mPhotoMode == PhotoMode::Registered && mCalibratedPhotoInFront &&
      mCalibratedPhotoOpacity == 100 && mScene->mRenderMode == RenderMode::Gaussians &&
      gaussianRenderingAvailable();
  if (mPhotoMode == PhotoMode::Registered && frame.fitToSurface && !frame.sameOpticalCenter) {
    // A ray in the viewing camera is mapped to the sensor of the *decoded*
    // capture. Only the surrounding image uses this display approximation.
    const auto relative = frame.captureView * view.inverted();
    const float atSubject = captureSubjectDistance(index).value_or(-frame.captureView.map(mTarget).z());
    if (relative(2,2) > .15F && std::isfinite(atSubject) && atSubject > nearPlane && atSubject < farPlane) {
      const auto toSensor = frame.captureProjection * relative;
      auto fromScreen = projection.inverted();
      if (mOrthographic) {
        frame.rayOrigin = toSensor * fromScreen;
        frame.rayDirection.fill(0.F);
        frame.rayDirection.setColumn(3, -toSensor.column(2));
      } else {
        frame.rayOrigin.fill(0.F);
        frame.rayOrigin.setColumn(3, toSensor.column(3));
        fromScreen.setRow(3, QVector4D());
        frame.rayDirection = toSensor * fromScreen;
      }
      if (finiteMatrix(frame.rayOrigin) && finiteMatrix(frame.rayDirection))
        frame.contextDepth = atSubject;
    }
  }
  if (photoUsesPlane()) {
    if (!registerCapture(index, frame, view, projection, raster)) return std::nullopt;
  } else if (mPhotoMode == PhotoMode::Whole) {
    // The reference is a photograph, not a texture on reconstructed geometry.
    // Frame it once in physical pixels; rotate the view to change the source,
    // never to shear the source or expose a different face of the model.
    const qreal dpr = devicePixelRatioF();
    const QSize canvas(qRound(width()*dpr), qRound(height()*dpr));
    if (canvas.isEmpty() || frame.captureRaster.isEmpty()) return std::nullopt;
    QRect available(QPoint(), canvas);
    if (!(mCameraViewActive && frame.sameOpticalCenter)) {
      // Reserve room for navigation and captions. Zoom around the scene's
      // ordinary framing distance, keeping even a distant photo readable.
      const int side = std::min(canvas.width()/6, qRound(96*dpr));
      const int top = std::min(canvas.height()/5, qRound(96*dpr));
      const int bottom = std::min(canvas.height()/9, qRound(48*dpr));
      available.adjust(side, top, -side, -bottom);
      const float home = std::max(2.8F * transformedSceneRadius(), 0.1F);
      const float ratio = home / std::max(home, mDistance);
      const QSize scaled = available.size() * (0.45 + 0.55 * std::sqrt(ratio));
      const QPoint center = available.center();
      available.setSize(scaled.expandedTo(QSize(1,1)));
      available.moveCenter(center);
    }
    // At the explicit camera keep its calibrated full-height framing when
    // it fits. A narrower window letterboxes rather than cutting off edges.
    const QSize size = frame.captureRaster.scaled(available.size(), Qt::KeepAspectRatio)
                           .expandedTo(QSize(1,1));
    frame.wholePhoto = QRect(available.topLeft() + QPoint((available.width()-size.width())/2,
                                                         (available.height()-size.height())/2), size);
  }
  return frame;
}

// Complete transparent source holes once, on the display upload copy only.
// Extend the nearer valid end of each span. Entirely empty scanlines then
// borrow the closest completed row. Never add a matte or sample the scene.
static bool fillPhotoAlphaHoles(QImage &rgba) {
  const int width = rgba.width();
  int previous = -1;
  for (int y = 0; y < rgba.height(); ++y) {
    auto *row = rgba.scanLine(y);
    int x = 0;
    while (x < width) {
      if (row[4*x+3]) { ++x; continue; }
      const int begin = x;
      while (x < width && !row[4*x+3]) ++x;
      if (begin == 0 && x == width) break;
      for (int i = begin; i < x; ++i) {
        const int src = begin > 0 && (x == width || i - begin + 1 <= x - i) ? begin - 1 : x;
        std::copy_n(row + 4*src, 4, row + 4*i);
      }
    }
    if (!row[3]) continue;
    for (int j = previous + 1; j < y; ++j) {
      const int src = previous >= 0 && j - previous <= y - j ? previous : y;
      std::copy_n(rgba.constScanLine(src), 4 * width, rgba.scanLine(j));
    }
    previous = y;
  }
  if (previous < 0) return false; // No photo color exists anywhere in this source.
  for (int j = previous + 1; j < rgba.height(); ++j)
    std::copy_n(rgba.constScanLine(previous), 4 * width, rgba.scanLine(j));
  return true;
}

// Keep the original gl_VertexID shader. Use the first original ID for each
// shared corner. The integer sums in [0,40], UVs and triangle order stay exact.
void NativeViewport::PhotoCompositor::prepareGrid(QOpenGLExtraFunctions &gl) {
  gridAttempted = true;
  const auto *context = QOpenGLContext::currentContext();
  if (!context || context->isOpenGLES() || gl.glIsEnabled(GL_PRIMITIVE_RESTART) ||
      !gridVertices.create() || !gridIndices.create()) return;
  QOpenGLVertexArrayObject::Binder bind(&gridVertices);
  GLint bound = 0;
  gl.glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &bound);
  if (!bound || GLuint(bound) != gridVertices.objectId() || !gridIndices.bind()) return;
  gl.glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &bound);
  if (!bound || GLuint(bound) != gridIndices.bufferId()) return;

  static_assert(gridCount - 1 <= std::numeric_limits<GLushort>::max());
  const auto firstId = [](int x, int y) -> GLushort {
    const int cell = std::max(0, y - 1) * gridSide + std::max(0, x - 1);
    const int corner = y ? (x ? 2 : 5) : (x ? 1 : 0);
    return GLushort(6 * cell + corner);
  };
  std::array<GLushort, gridCount> ids;
  auto out = ids.begin();
  for (int y = 0; y < gridSide; ++y) {
    for (int x = 0; x < gridSide; ++x) {
      const auto a = firstId(x, y), b = firstId(x + 1, y);
      const auto c = firstId(x + 1, y + 1), d = firstId(x, y + 1);
      for (const auto id : {a, b, c, a, c, d}) *out++ = id;
    }
  }
  // Keep the element buffer attached only to the dedicated VAO. Full-screen
  // triangles and the original fallback still use the empty VAO.
  const int bytes = int(ids.size() * sizeof(GLushort));
  gridIndices.setUsagePattern(QOpenGLBuffer::StaticDraw);
  gridIndices.allocate(ids.data(), bytes);
  gridReady = gridIndices.size() == bytes;
}

void NativeViewport::PhotoCompositor::drawGrid(QOpenGLExtraFunctions &gl, GridPass pass, bool surfel) {
  const unsigned bit = 1U << unsigned(pass);
  const bool probe = (gridProbe == 1 || gridProbe == 2) && !(reportedGridPasses & bit);
  GLint draw = 0, read = 0;
  if (probe) {
    gl.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
    gl.glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
  }
  if (!gridAttempted) {
    prepareGrid(gl);
    if (gridProbe == 2 && gridReady) {
      const GLuint name = gridVertices.objectId();
      gridVertices.destroy();
      lostGridVao = !gl.glIsVertexArray(name);
    }
  }
  const bool indexed = gridReady && gridVertices.isCreated() && gridIndices.isCreated();
  const auto submit = [&] {
    if (indexed) gl.glDrawElements(GL_TRIANGLES, gridCount, GL_UNSIGNED_SHORT, nullptr);
    else gl.glDrawArrays(GL_TRIANGLES, 0, gridCount);
  };
  auto *vao = indexed ? &gridVertices : &vertices;
  if (!probe) {
    QOpenGLVertexArrayObject::Binder bind(vao);
    submit();
    return;
  }

  // Orbit-smoke only: check one real submission per pass, not a CPU copy.
  reportedGridPasses |= bit;
  QByteArray token("-");
  GLenum error = GL_NO_ERROR;
  {
    QOpenGLVertexArrayObject::Binder bind(vao);
    submit();
    error = gl.glGetError();
    if (indexed) {
      GLint bound = 0;
      gl.glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &bound);
      QByteArray bytes(int(gridCount * sizeof(GLushort)), '\0');
      if (GLuint(bound) == gridIndices.bufferId() && gridIndices.read(0, bytes.data(), int(bytes.size())))
        token = bytes.toHex();
    }
  }
  GLint afterDraw = 0, afterRead = 0, afterVao = 0;
  gl.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &afterDraw);
  gl.glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &afterRead);
  gl.glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &afterVao);
  if (error == GL_NO_ERROR) error = gl.glGetError();
  const char *stage = pass == GridPass::Mask ? "mask" : pass == GridPass::Matches ? "matches" : "direct";
  const char *path = indexed ? "indexed" : lostGridVao ? "lost-vao" : "fallback";
  std::fprintf(stderr, "PHOTO_GRID_QA %s %s %s %u %d %s\n", surfel ? "2dgs" : "3dgs", stage, path,
               unsigned(error), int(!afterVao && afterDraw == draw && afterRead == read), token.constData());
  std::fflush(stderr);
}

// Project once, then repair only the disoccluded pixels. This program never
// samples the scene colour, reprojects a neighbour or feeds its own output back.
bool NativeViewport::PhotoCompositor::prepareResolve() {
  if (resolveAttempted) return resolve.isLinked();
  resolveAttempted = true;
  const bool ready = resolve.addShaderFromSourceCode(QOpenGLShader::Vertex, R"GLSL(#version 330 core
void main() {
  vec2 corner = vec2(float((gl_VertexID & 1) * 2), float((gl_VertexID >> 1) * 2));
  gl_Position = vec4(corner * 2.0 - 1.0, 0.0, 1.0);
}
)GLSL") && resolve.addShaderFromSourceCode(QOpenGLShader::Fragment, R"GLSL(#version 330 core
uniform sampler2D matches;
uniform sampler2D viewportDepth;
uniform vec4 viewportLens;
out vec4 color;
float distanceAt(float z) {
  float ndc = 2.0*z - 1.0;
  return (viewportLens.y - ndc*viewportLens.w) / (viewportLens.x - ndc*viewportLens.z);
}
void main() {
  ivec2 pos = ivec2(gl_FragCoord.xy);
  vec4 center = texelFetch(matches, pos, 0);
  // RGBA8 classes: 0 outside, 1/2 unresolved, 3/4 context, 1 verified.
  if (center.a == 0.0) discard; // Outside the calibrated footprint.
  color = vec4(center.rgb, 1.0);
  if (center.a > 0.6) return; // Direct match, exterior or already bridged.

  ivec2 size = textureSize(matches, 0);
  vec2 pixel = 1.0 / vec2(size);
  float mark = textureLod(viewportDepth, gl_FragCoord.xy * pixel, 0.0).r;
  float side = mark >= 2.0 ? 2.0 : 0.0;
  float z = mark - side;
  if (!(z >= 0.0 && z < 1.0)) return;
  float depth = distanceAt(z);
  if (!(depth > 0.0)) return;
  // Gather from the visible layer only. Smooth depth and spatial weights
  // prevent a lone, distant sample switching a whole strip to another colour.
  const ivec2 dir[8] = ivec2[8](ivec2(1,0),ivec2(-1,0),ivec2(0,1),ivec2(0,-1),
                               ivec2(1,1),ivec2(-1,1),ivec2(1,-1),ivec2(-1,-1));
  vec4 sum = vec4(0.0);
  vec4 context = vec4(center.rgb, 1.0);
  int reach = min(96,max(size.x,size.y)/8);
  for (int radius=2; radius<=reach; radius=radius*2+1) {
    float w = inversesqrt(float(radius));
    for (int i=0; i<8; ++i) {
      ivec2 q = pos + dir[i]*radius;
      if (any(lessThan(q,ivec2(0))) || any(greaterThanEqual(q,size))) continue;
      vec4 donor = texelFetch(matches,q,0);
      bool verified = donor.a > 0.99;
      bool nearbyBackground = radius <= 5 && abs(donor.a - 0.5) < 0.1;
      if (!verified && !nearbyBackground) continue;
      float nz = textureLod(viewportDepth,(vec2(q)+0.5)*pixel,0.0).r - side;
      if (!(nz >= 0.0 && nz < 1.0)) continue;
      float gap = abs(distanceAt(nz) - depth) / depth;
      float weight = (i < 4 ? w : 0.7071*w) * (1.0 - smoothstep(0.008,0.025,gap));
      if (verified) sum += vec4(donor.rgb,1.0) * weight;
      else context += vec4(donor.rgb,1.0) * weight;
    }
    if (sum.a >= 2.0) break;
  }
  // Where support fades, smooth only the local photographic background.
  // No repaired pixel is ever sampled as a surface correspondence.
  color.rgb = context.rgb / context.a;
  if (sum.a > 0.0)
    color.rgb = mix(color.rgb, sum.rgb / sum.a, smoothstep(0.0,1.0,sum.a));
}
)GLSL") && resolve.link();
  if (!ready) qWarning() << "Photo colour resolve:" << resolve.log().left(1500);
  return ready;
}

bool NativeViewport::prepareCalibratedPhotoTexture(bool opaqueCover) {
  if (!mPhotoCompositor) {
    mPhotoCompositor = std::make_unique<PhotoCompositor>();
    auto &gpu = *mPhotoCompositor;
    static constexpr char vertex[] = R"GLSL(#version 330 core
out vec2 uv;
out vec3 contextUv;
uniform int contextGrid;
uniform mat4 rayOrigin;
uniform mat4 rayDirection;
uniform float contextDepth;
uniform sampler2D captureDepth;
uniform sampler2D captureWeakSeed;
uniform sampler2D captureWeakSupport;
uniform bool captureHasWeak;
uniform bool opaqueCover;
uniform vec2 captureDepthFactors;

// A smooth inverse-depth field from the actual source depth image. Samples
// are fixed in the source (not under the moving pointer). The regularized
// weighting bounds the effect of a single splat; no CPU depth readback.
float contextRatio(vec2 sensor) {
  float sum = 0.0;
  float mass = 0.0;
  const int probes = 12;
  for (int y = 0; y < probes; ++y) {
    for (int x = 0; x < probes; ++x) {
      vec2 p = (vec2(x,y) + vec2(0.5)) / float(probes);
      float z = textureLod(captureDepth, p, 0.0).r;
      if (z == -1.0 && captureHasWeak && textureLod(captureWeakSupport, p, 0.0).r >= 0.22314355)
        z = textureLod(captureWeakSeed, p, 0.0).r;
      if (z >= 2.0) z -= 2.0;
      if (!(z >= 0.0 && z < 1.0)) continue;
      float ratio = contextDepth * (2.0*z - 1.0 + captureDepthFactors.x) / captureDepthFactors.y;
      if (!(ratio > 0.5 && ratio < 2.0)) continue;
      vec2 delta = sensor - p;
      float weight = 1.0 / (0.025 + dot(delta,delta));
      sum += weight * weight * (ratio - 1.0);
      mass += weight * weight;
    }
  }
  // A sparse view may miss every probe. Use the subject plane only as
  // the display field of the solid cover, never as a measured correspondence.
  if (!(mass > 0.0)) return opaqueCover ? 1.0 : 0.0;
  return 1.0 + clamp(sum / (mass + 48.0), -0.24, 0.24);
}
void main() {
  contextUv = vec3(0.0);
  if (contextGrid == 0) {
    uv = vec2(float((gl_VertexID & 1) * 2), float((gl_VertexID >> 1) * 2));
  } else {
    // A single screen tessellation gives continuous edges and only one
    // fragment per pixel, even where a forward-mapped sheet would fold.
    const vec2 corner[6] = vec2[6](vec2(0,0),vec2(1,0),vec2(1,1),
                                   vec2(0,0),vec2(1,1),vec2(0,1));
    int cell = gl_VertexID / 6;
    uv = (vec2(cell % contextGrid,cell / contextGrid) + corner[gl_VertexID % 6]) / float(contextGrid);
    vec4 point = vec4(2.0*uv - 1.0, -1.0, 1.0);
    vec3 origin = (rayOrigin * point).xyw / contextDepth;
    vec3 ray = (rayDirection * point).xyw;
    if (ray.z > 0.00001) {
      vec2 parallax = origin.xy * ray.z - ray.xy * origin.z;
      vec2 base = (ray.xy + parallax) / ray.z * 0.5 + 0.5;
      float ratio = contextRatio(clamp(base, vec2(0.0), vec2(1.0)));
      if (ratio > 0.0 && origin.z * ratio < 1.0)
        contextUv = vec3((ray.xy + parallax * ratio + ray.z) * 0.5, ray.z);
    }
  }
  gl_Position = vec4(uv * 2.0 - 1.0, 0.0, 1.0);
}
)GLSL";
    static constexpr char fragment[] = R"GLSL(
in vec2 uv;
in vec3 contextUv;
uniform int contextGrid;
uniform sampler2D picture;
uniform sampler2D captureDepth;
uniform sampler2D viewportDepth;
uniform sampler2D captureWeakSeed;
uniform sampler2D captureWeakSupport;
uniform sampler2D viewportWeakSeed;
uniform sampler2D viewportWeakSupport;
uniform bool captureHasWeak;
uniform bool viewportHasWeak;
uniform mat4 clipToCapture;
uniform vec4 clipToWorldW;
uniform vec2 captureDepthFactors;
uniform float captureFocalPixels;
uniform bool sameEye;
uniform bool hasDepth;
uniform vec4 photoRect;
uniform bool registeredPhoto;
uniform bool sceneSheet;
uniform bool surfaceFit;
uniform bool boundedPhoto;
uniform bool photoPriority;
uniform bool opaqueCover;
uniform bool collectMatches;
uniform sampler2D displayDepth;
uniform vec4 viewportLens;
uniform mat4 screenToImage;
uniform float opacity;
out vec4 color;
float supportedDepth(sampler2D primary, sampler2D seed, sampler2D support, bool hasWeak, vec2 at) {
  float mark = texture(primary, at).r;
  // 1-exp(-t) is the composed opacity; require the ordinary 20% core
  // coverage. A single thin splat or two disjoint depth layers don't qualify.
  if (mark == -1.0 && hasWeak && texture(support, at).r >= 0.22314355)
    return texture(seed, at).r;
  return mark;
}
float viewDistance(float z, vec4 lens) {
  float ndc = 2.0 * z - 1.0;
  return (lens.y - ndc * lens.w) / (lens.x - ndc * lens.z);
}
// Estimate just the display surface. For a local plane, two samples on
// opposite sides predict the centre in window depth even on a slope.
// Fit the near consensus, not the depth of a single transparent Gaussian.
// Missing data, opposite surfel sides and other models cannot vote.
float displaySurfaceDepth(sampler2D depths, vec2 at, float z, float side, vec4 lens) {
  const vec2 directions[4] = vec2[4](vec2(1,0),vec2(0,1),vec2(1,1),vec2(1,-1));
  const float radii[4] = float[4](4.0,10.0,17.0,26.0);
  vec2 pixel = 1.0 / vec2(textureSize(depths, 0));
  float center = viewDistance(z,lens);
  vec4 nearZ = vec4(1.0);
  float fifth = 1.0;
  int pairs = 0;
  for (int i=0; i<4; ++i) {
    for (int j=0; j<4; ++j) {
      vec2 d = directions[i] * pixel * radii[j];
      if (any(lessThan(at,abs(d))) || any(greaterThanEqual(at+abs(d),vec2(1)))) break;
      float a = textureLod(depths,at-d,0.0).r - side;
      float b = textureLod(depths,at+d,0.0).r - side;
      if (!(a >= 0.0 && a < 1.0 && b >= 0.0 && b < 1.0)) break;
      float da=viewDistance(a,lens), db=viewDistance(b,lens);
      if (abs(da-db)>0.085*center) break;
      float t=0.5*(a+b);
      if (abs(viewDistance(t,lens)-center)>0.08*center) continue;
      ++pairs;
      // Bounded insertion into the closest five predictions.
      vec4 candidates = vec4(t, max(nearZ.xyz,vec3(t)));
      fifth=min(fifth,max(nearZ.w,t));
      nearZ=min(nearZ,candidates);
    }
  }
  if (pairs < 8 || viewDistance(fifth,lens)-viewDistance(nearZ.y,lens)>0.012*center)
    return z;
  // Trim the closest possible outlier. Never move a nearer occluder back
  // to reveal a more distant layer. This does not modify either depth map.
  float clipped = nearZ.y + 0.25*((nearZ.z-nearZ.y)+(nearZ.w-nearZ.y)+(fifth-nearZ.y));
  return viewDistance(clipped,lens)>1.008*center ? z : clipped;
}
float proxySample(sampler2D depths, vec4 lens) {
  float mark = texture(depths,uv).r;
  float side = mark >= 2.0 ? 2.0 : 0.0;
  float z = mark - side;
  if (!(z >= 0.0 && z < 1.0)) return mark;
  return side + displaySurfaceDepth(depths, uv, z, side, lens);
}
// Only interpolate a continuous patch. Always test the actual centre first:
// an invalid ray, opposite side or occluder cannot be filled by interpolation.
float photoDepth(vec2 at, float z, float side, vec4 lens, int channel) {
  ivec2 size = textureSize(displayDepth,0);
  vec2 p = at*vec2(size) - 0.5;
  ivec2 i = ivec2(floor(p));
  if (any(lessThan(i,ivec2(0))) || any(greaterThanEqual(i+1,size))) return z;
  vec4 depths = vec4(texelFetch(displayDepth,i,0)[channel],
                     texelFetch(displayDepth,i+ivec2(1,0),0)[channel],
                     texelFetch(displayDepth,i+ivec2(0,1),0)[channel],
                     texelFetch(displayDepth,i+ivec2(1),0)[channel]) - side;
  float lo=min(min(depths.x,depths.y),min(depths.z,depths.w));
  float hi=max(max(depths.x,depths.y),max(depths.z,depths.w));
  if (lo<0.0 || hi>=1.0) return z;
  float center=viewDistance(z,lens);
  if (viewDistance(hi,lens)-viewDistance(lo,lens)>0.025*center) return z;
  vec2 w=fract(p);
  float estimate=mix(mix(depths.x,depths.y,w.x),mix(depths.z,depths.w,w.x),w.y);
  float difference=viewDistance(estimate,lens)-center;
  return difference>0.008*center || difference< -0.08*center ? z : estimate;
}
void writePhoto(vec2 at) {
  vec4 p = texture(picture, vec2(at.x, 1.0 - at.y));
  float a = opaqueCover ? 1.0 : p.a * opacity;
  if (!(a > 0.0)) discard;
  color = vec4(p.rgb * a, a);
}
// Only sample background that actually belongs to this photograph. When
// parallax uncovers the far side of the rim the first candidate may land on
// the photographed object. Extend the nearby exterior, not a second object.
bool sourceBackground(vec2 p) {
  return all(greaterThanEqual(p,vec2(0))) && all(lessThan(p,vec2(1))) &&
    supportedDepth(captureDepth, captureWeakSeed, captureWeakSupport, captureHasWeak, p) == -1.0;
}
void writeContext() {
  if (!(contextUv.z > 0.00001)) discard;
  vec2 at = contextUv.xy / contextUv.z;
  if (any(lessThan(at,vec2(0))) || any(greaterThanEqual(at,vec2(1)))) discard;
  if (sourceBackground(at)) {
    writePhoto(at);
    return;
  }
  vec2 outward = at - vec2(0.5);
  if (dot(outward,outward) < 0.000001) {
    if (!opaqueCover) discard;
    writePhoto(at);
    return;
  }
  outward = normalize(outward);
  vec2 texel = 1.0 / vec2(textureSize(captureDepth,0));
  vec2 side = vec2(-outward.y,outward.x);
  for (int k=1; k<=12; ++k) {
    float d = float(k*k) * 0.00125;
    for (int j=0; j<3; ++j) {
      vec2 dir = outward + side * (j==0 ? 0.0 : (j==1 ? 0.65 : -0.65));
      vec2 q = at + dir * d;
      if (sourceBackground(q) && sourceBackground(q + dir * texel * 2.0)) {
        writePhoto(q);
        return;
      }
    }
  }
  // The centre of a large opening may have no sampled exterior nearby.
  // A solid field can still show this photo, not the model or a clear pixel.
  if (!opaqueCover) discard;
  writePhoto(at);
}
// The exterior mask and the photo use exactly the same sensor footprint.
// Only positive, in-field rays may receive the display-only fill.
vec3 fieldCoordinate() {
  if (!sameEye) return contextUv;
  vec4 capture = clipToCapture * vec4(uv * 2.0 - 1.0, 0.0, 1.0);
  return vec3(0.5 * (capture.xy + capture.w), capture.w);
}
// Resolve visibility without deciding whether the final photograph has a
// hole. Only a verified, same-side surface can contribute a measured UV.
bool surfaceUV(vec2 screen, float mark, out vec2 at, out float confidence) {
  // Negative means no matchable coverage. The +2 tag keeps a two-sided mesh or
  // surfel seen from its opposite side from inheriting the source photograph.
  float depthSide = mark >= 2.0 ? 2.0 : 0.0;
  float visibleDepth = mark - depthSide;
  if (visibleDepth < 0.0 || visibleDepth >= 1.0) return false;
  if (photoPriority)
    visibleDepth = photoDepth(screen,visibleDepth,depthSide,viewportLens,0);
  vec4 viewportClip = vec4(screen * 2.0 - 1.0, 2.0 * visibleDepth - 1.0, 1.0);
  vec4 captureClip = clipToCapture * viewportClip;
  float worldW = dot(clipToWorldW, viewportClip);
  if (captureClip.w <= 0.0 || worldW <= 0.0) return false;
  at = captureClip.xy / captureClip.w * 0.5 + 0.5;
  if (any(lessThan(at, vec2(0))) || any(greaterThanEqual(at, vec2(1)))) return false;
  confidence = 1.0;
  if (!sameEye || surfaceFit) {
    float capturedMark = supportedDepth(captureDepth, captureWeakSeed, captureWeakSupport, captureHasWeak, at);
    float capturedSide = capturedMark >= 2.0 ? 2.0 : 0.0;
    if (capturedSide != depthSide) return false;
    float z = capturedMark - capturedSide;
    if (z < 0.0 || z >= 1.0) return false;
    if (photoPriority)
      z = photoDepth(at,z,capturedSide,vec4(captureDepthFactors,-1.0,0.0),1);
    float reference = captureDepthFactors.y / (2.0 * z - 1.0 + captureDepthFactors.x);
    float wanted = captureClip.w / worldW;
    if (!(reference > 0.0) || !(wanted > 0.0) || isinf(reference)) return false;
    // Allow raster discretization and the finite thickness of splat support,
    // but never carry the source color through to a separate depth layer.
    float tolerance = reference * clamp(2.5 / captureFocalPixels, 0.016, 0.035);
    if (abs(wanted - reference) > tolerance) return false;
    // The foreground priority mode uses the selected photo opacity at a
    // verified match, not a second opacity derived from neighbouring splats.
    if (surfaceFit && !photoPriority && !opaqueCover) {
      // Keep the original model at depth discontinuities. Neighbours
      // provide confidence only: never fill a missing centre, average
      // across layers or move the source pixel to the nearest match.
      vec2 stepUV = 1.0 / vec2(textureSize(captureDepth, 0));
      const vec2 taps[4] = vec2[4](vec2(-1,0),vec2(1,0),vec2(0,-1),vec2(0,1));
      float weight = 0.0;
      for (int i = 0; i < 4; ++i) {
        vec2 q = at + taps[i] * stepUV;
        if (any(lessThan(q, vec2(0))) || any(greaterThanEqual(q, vec2(1)))) continue;
        float v = supportedDepth(captureDepth, captureWeakSeed, captureWeakSupport, captureHasWeak, q)
                  - depthSide;
        if (v < 0.0 || v >= 1.0) continue;
        float depth = captureDepthFactors.y / (2.0 * v - 1.0 + captureDepthFactors.x);
        if (abs(depth - reference) <= tolerance) weight += 0.25;
      }
      confidence = weight * (1.0 - smoothstep(0.5, 1.0, abs(wanted - reference) / tolerance));
      if (!(confidence > 0.0)) return false;
    }
  }
  return true;
}

// Close thin cracks from opposing samples on one continuous depth layer.
// The interpolated centre must still pass the capture's side/depth tests.
// For genuinely disoccluded regions fall back to the warped photo field.
bool bridgeSurface(out vec2 at) {
  vec2 texel = 1.0 / vec2(textureSize(viewportDepth,0));
  const vec2 offsets[4] = vec2[4](vec2(1,0),vec2(0,1),vec2(3,0),vec2(0,3));
  for (int i=0; i<4; ++i) {
    vec2 d = offsets[i]*texel;
    if (any(lessThan(uv,d)) || any(greaterThanEqual(uv+d,vec2(1)))) continue;
    float a = textureLod(viewportDepth,uv-d,0.0).r;
    float b = textureLod(viewportDepth,uv+d,0.0).r;
    float side = a >= 2.0 ? 2.0 : 0.0;
    a -= side;
    b -= side;
    if (!(a >= 0.0 && b >= 0.0 && a < 1.0 && b < 1.0)) continue;
    float da = viewDistance(a,viewportLens), db = viewDistance(b,viewportLens);
    if (abs(da-db) > 0.012 * min(da,db)) continue;
    float confidence;
    if (surfaceUV(uv,side+0.5*(a+b),at,confidence)) return true;
  }
  return false;
}

void main() {
#if defined(PHOTO_DEPTH)
  color = vec4(proxySample(viewportDepth, viewportLens),
               proxySample(captureDepth, vec4(captureDepthFactors,-1.0,0.0)),0.0,1.0);
#else
  vec3 sensor = fieldCoordinate();
  bool inFront = sensor.z > 0.00001;
  bool outside = inFront && (any(lessThan(sensor.xy,vec2(0))) ||
                             any(greaterThanEqual(sensor.xy,vec2(sensor.z))));
#if defined(PHOTO_EXTERIOR)
  color = vec4(outside ? 1.0 : 0.0, 0.0, 0.0, 1.0);
#else
  // A stray depth match must not place a new photo island beyond the silhouette.
  if ((boundedPhoto || opaqueCover) && outside) discard;
  // Only the explicitly surface-aligned modes consult scene depth.
  float mark = sameEye ? 0.99 : -1.0;
  if (hasDepth)
    mark = supportedDepth(viewportDepth, viewportWeakSeed, viewportWeakSupport, viewportHasWeak, uv);
  // -2 belongs to a nearer, different model. Unlike an empty ray (-1),
  // it cannot receive the opaque same-eye photo or a display-only repair.
  if (mark == -2.0) discard;
  bool solidField = opaqueCover && inFront;
  if (solidField && sameEye) {
    writePhoto(sensor.xy / sensor.z);
    return;
  }
  if (photoRect.z > 0.0) {
    vec2 at = (gl_FragCoord.xy - photoRect.xy) / photoRect.zw;
    if (any(lessThan(at, vec2(0))) || any(greaterThanEqual(at, vec2(1)))) discard;
    writePhoto(at);
    return;
  }
  // Only the opaque foreground can substitute a display UV for missing
  // geometry. All other modes retain their existing visibility rules.
  if (!solidField && contextGrid > 0 && mark == -1.0) {
    writeContext();
    return;
  }
  if (registeredPhoto) {
    vec4 plane = screenToImage * vec4(uv * 2.0 - 1.0, 0.0, 1.0);
    if (plane.w <= 0.0) discard;
    vec2 field = plane.xy / plane.w * 0.5 + 0.5;
    if (any(lessThan(field, vec2(0))) || any(greaterThanEqual(field, vec2(1)))) discard;
    if (sceneSheet || sameEye) {
      writePhoto(field);
      return;
    }
    // A display-only continuation of the background. Never draw a second,
    // flat copy of a foreground object or paint through an occluder.
    if (hasDepth && mark == -1.0) {
      if (supportedDepth(captureDepth, captureWeakSeed, captureWeakSupport, captureHasWeak, field) != -1.0)
        discard;
      writePhoto(field);
      return;
    }
  }
  vec2 at;
  float confidence;
  if (surfaceUV(uv, mark, at, confidence)) {
    writePhoto(at);
    color *= confidence;
    return;
  }
  if (!solidField) discard;
  vec2 field = sensor.xy / sensor.z;
  // Empty space already mapped to actual source background needs no repair.
  if (mark == -1.0 && sourceBackground(field)) {
    writePhoto(field);
    if (collectMatches) color.a = 0.75;
    return;
  }
  vec2 repair;
  // Only an empty depth texel can be a crack. A rejected surface already
  // has a depth: do not reproject this same ray against four other layers.
  if (mark == -1.0 && bridgeSurface(repair)) {
    writePhoto(repair);
    if (collectMatches) color.a = 0.75;
    return;
  }
  // At the silhouette the warped background can hit the photographed
  // foreground again. Continue the source exterior there, not a second rim.
  writeContext();
  // Intermediate alpha is a class, not opacity. Never expose a rejected UV
  // to the resolve stage, or let an inferred colour become a donor.
  if (collectMatches) color.a = mark >= 0.0 ? 0.5 : 0.75;
#endif
#endif
}
)GLSL";
    // Give each render target a small, fixed entry point. In particular
    // neither the R8 mask nor the RG32F depth pass needs the repair path.
    const auto link = [](QOpenGLShaderProgram &program, const char *pass) {
      const auto code = QByteArray("#version 330 core\n#define ") + pass + " 1\n" + fragment;
      const bool ok = program.addShaderFromSourceCode(QOpenGLShader::Vertex,vertex) &&
                      program.addShaderFromSourceCode(QOpenGLShader::Fragment,code) && program.link();
      if (!ok) qWarning() << "Calibrated photo compositor:" << pass << program.log().left(1500);
      return ok;
    };
    gpu.linked = gpu.vertices.create() && link(gpu.compositor,"PHOTO_COLOUR") &&
                 link(gpu.exteriorMask,"PHOTO_EXTERIOR") && link(gpu.estimateDepth,"PHOTO_DEPTH");
  }
  if (!mPhotoCompositor->linked) return false;
  if (!mPhotoOverlayGpu) mPhotoOverlayGpu = std::make_unique<PhotoOverlayGpu>();
  auto &gpu = *mPhotoOverlayGpu;
  const auto &image = mCalibratedPhotoRead.pixels;
  const bool fill = opaqueCover && image.hasAlphaChannel();
  if (gpu.photo != 0 && gpu.imageKey == image.cacheKey() && gpu.filledAlpha == fill) return true;
  auto rgba = image.convertToFormat(QImage::Format_RGBA8888);
  if (rgba.isNull() || (fill && !fillPhotoAlphaHoles(rgba))) return false;
  GLint maximum = 0;
  glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maximum);
  if (rgba.width() > maximum || rgba.height() > maximum) return false;
  constexpr std::array<GLenum, 4> unpack{GL_UNPACK_ALIGNMENT, GL_UNPACK_ROW_LENGTH,
                                         GL_UNPACK_SKIP_PIXELS, GL_UNPACK_SKIP_ROWS};
  std::array<GLint, unpack.size()> previous{};
  for (size_t i = 0; i < unpack.size(); ++i) glGetIntegerv(unpack[i], &previous[i]);
  GLint buffer = 0, texture = 0;
  glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &buffer);
  glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
  const auto restore = qScopeGuard([&] {
    for (size_t i = 0; i < unpack.size(); ++i) glPixelStorei(unpack[i], previous[i]);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, GLuint(buffer));
    glBindTexture(GL_TEXTURE_2D, GLuint(texture));
  });
  glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glPixelStorei(GL_UNPACK_ROW_LENGTH, GLint(rgba.bytesPerLine() / 4));
  glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
  glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
  if (gpu.photo == 0) glGenTextures(1, &gpu.photo);
  if (gpu.photo == 0) return false;
  glBindTexture(GL_TEXTURE_2D, gpu.photo);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, rgba.width(), rgba.height(), 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.constBits());
  gpu.imageKey = image.cacheKey();
  gpu.filledAlpha = fill;
  gpu.imageBytes = qint64(rgba.width()) * rgba.height() * 4;
  return true;
}

bool NativeViewport::renderCalibratedPhotoDepth(const PhotoProjectionFrame &frame, const QMatrix4x4 &view,
    const QMatrix4x4 &projection, const QList<std::shared_ptr<SceneState>> &prepared, const QSize &raster) {
  if (!prepared.contains(mScene)) return false;
  auto &gpu = *mPhotoOverlayGpu;
  const auto activeScene = mScene;
  const bool supportsWeak = mScene->mRenderMode == RenderMode::Gaussians && gaussianRenderingAvailable();
  const auto bounded = [maxSide = frame.opaqueCover ? 2048 : 1536](const QSize &input) {
    if (input.width() <= maxSide && input.height() <= maxSide) return input;
    return input.scaled(maxSide, maxSide, Qt::KeepAspectRatio).expandedTo(QSize(1,1));
  };
  GLint draw = 0, read = 0, depthFunc = 0, viewport[4]{}, unpackBuffer = 0, activeTexture = 0;
  constexpr std::array<GLenum, 3> units{GL_TEXTURE0, GL_TEXTURE6, GL_TEXTURE7};
  std::array<GLint, units.size()> textureBindings{};
  constexpr std::array<GLenum, 6> blendState{GL_BLEND_EQUATION_RGB, GL_BLEND_EQUATION_ALPHA,
      GL_BLEND_SRC_RGB, GL_BLEND_DST_RGB, GL_BLEND_SRC_ALPHA, GL_BLEND_DST_ALPHA};
  std::array<GLint, blendState.size()> blend{};
  GLboolean depthMask = GL_TRUE;
  glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
  glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
  glGetIntegerv(GL_VIEWPORT, viewport);
  glGetIntegerv(GL_DEPTH_FUNC, &depthFunc);
  glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &unpackBuffer);
  glGetIntegerv(GL_ACTIVE_TEXTURE, &activeTexture);
  for (size_t i = 0; i < units.size(); ++i) {
    glActiveTexture(units[i]);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &textureBindings[i]);
  }
  glActiveTexture(GL_TEXTURE0);
  for (size_t i = 0; i < blendState.size(); ++i) glGetIntegerv(blendState[i], &blend[i]);
  glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
  constexpr std::array<GLenum,5> caps{GL_DEPTH_TEST, GL_BLEND, GL_SCISSOR_TEST, GL_STENCIL_TEST, GL_CULL_FACE};
  std::array<GLboolean, caps.size()> enabled{};
  for (size_t i = 0; i < caps.size(); ++i) enabled[i] = glIsEnabled(caps[i]);
  const auto restore = qScopeGuard([&] {
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, GLuint(draw));
    glBindFramebuffer(GL_READ_FRAMEBUFFER, GLuint(read));
    glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    glDepthFunc(GLenum(depthFunc));
    glDepthMask(depthMask);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, GLuint(unpackBuffer));
    glBlendEquationSeparate(GLenum(blend[0]), GLenum(blend[1]));
    glBlendFuncSeparate(GLenum(blend[2]), GLenum(blend[3]), GLenum(blend[4]), GLenum(blend[5]));
    for (size_t i = 0; i < units.size(); ++i) {
      glActiveTexture(units[i]);
      glBindTexture(GL_TEXTURE_2D, GLuint(textureBindings[i]));
    }
    glActiveTexture(GLenum(activeTexture));
    for (size_t i = 0; i < caps.size(); ++i) {
      if (enabled[i]) glEnable(caps[i]); else glDisable(caps[i]);
    }
  });
  glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
  const auto allocate = [&](auto &slot, const QSize &size, bool depth = true) {
    if (!slot || slot->size() != size) {
      QOpenGLFramebufferObjectFormat format;
      format.setInternalTextureFormat(depth ? GL_R32F : GL_R16F);
      format.setAttachment(depth ? QOpenGLFramebufferObject::Depth
                                 : QOpenGLFramebufferObject::NoAttachment);
      slot = std::make_unique<QOpenGLFramebufferObject>(size, format);
      if (!slot->isValid()) return false;
      glActiveTexture(GL_TEXTURE0);
      glBindTexture(GL_TEXTURE_2D, slot->texture());
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
      glBindTexture(GL_TEXTURE_2D, 0);
    }
    return slot->isValid();
  };
  const auto begin = [&](QOpenGLFramebufferObject &target, bool depth = true) {
    if (!target.bind()) return false;
    glViewport(0, 0, target.width(), target.height());
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    for (size_t i = 1; i < caps.size(); ++i) glDisable(caps[i]);
    const GLfloat empty[] = {depth ? -1.F : 0.F, 0.F, 0.F, 1.F};
    const GLfloat farDepth = 1.F;
    glClearBufferfv(GL_COLOR, 0, empty);
    if (depth) glClearBufferfv(GL_DEPTH, 0, &farDepth);
    return true;
  };
  const auto weakLayers = [&](auto &layers, const QMatrix4x4 &cameraView, const QMatrix4x4 &lens,
                              const QSize &size, bool orthographic) {
    layers.weakReady = false;
    if (!supportsWeak) {
      layers.weakSeed.reset();
      layers.weakSupport.reset();
      return;
    }
    if (!allocate(layers.weakSeed, size) || !allocate(layers.weakSupport, size, false) ||
        !begin(*layers.weakSeed)) return;
    const auto restoreWeakTextures = qScopeGuard([&] {
      for (const auto unit : {GL_TEXTURE6, GL_TEXTURE7}) {
        glActiveTexture(unit);
        glBindTexture(GL_TEXTURE_2D, 0);
      }
      glActiveTexture(GL_TEXTURE0);
    });
    glActiveTexture(GL_TEXTURE6);
    glBindTexture(GL_TEXTURE_2D, layers.surface->texture());
    glActiveTexture(GL_TEXTURE0);
    drawPreparedSceneGeometry(cameraView, lens, PhotoDepthPass::WeakSeed, size, orthographic);
    if (!begin(*layers.weakSupport, false)) return;
    glActiveTexture(GL_TEXTURE7);
    glBindTexture(GL_TEXTURE_2D, layers.weakSeed->texture());
    glActiveTexture(GL_TEXTURE0);
    drawPreparedSceneGeometry(cameraView, lens, PhotoDepthPass::WeakSupport, size, orthographic);
    layers.weakReady = true;
  };
  const QSize captureSize = bounded(frame.captureRaster);
  const auto captureTransform = frame.captureProjection * frame.captureView * modelMatrix();
  // Static indexed attributes remain the same while the viewport is orbited.
  // Re-capture live/streaming geometry, or when edits replace the attributes.
  const bool canCache = mScene->mRenderMode == RenderMode::Gaussians &&
      mScene->indexedGaussians && !trainingGpuPreviewForScene();
  const auto uploads = mScene->gaussianGpu.attributeUploads();
  const auto orderUploads = mScene->gaussianGpu.orderUploads();
  const bool cached = canCache && gpu.capture.surface && gpu.capture.surface->size() == captureSize &&
      gpu.cachedScene.lock() == mScene && gpu.cachedGeneration == mScene->mSceneGeneration &&
      gpu.cachedPointCount == mScene->mRenderedPointCount &&
      gpu.cachedAttributeUploads == uploads && gpu.cachedCaptureTransform == captureTransform;
  if (!cached) {
    gpu.cachedScene.reset();
    gpu.cachedViewportTransform.reset();
    if (!allocate(gpu.capture.surface, captureSize) || !begin(*gpu.capture.surface)) return false;
    drawPreparedSceneGeometry(frame.captureView, frame.captureProjection,
                              PhotoDepthPass::Surface, captureSize, false);
    weakLayers(gpu.capture, frame.captureView, frame.captureProjection, captureSize, false);
    if (canCache) {
      gpu.cachedScene = mScene;
      gpu.cachedCaptureTransform = captureTransform;
      gpu.cachedPointCount = mScene->mRenderedPointCount;
      gpu.cachedAttributeUploads = uploads;
      gpu.cachedGeneration = mScene->mSceneGeneration;
    }
  }
  // Both modes use the same mutual visibility test on actual geometry.
  // No foreground sample may pull a background texel to its own depth.
  const QSize targetSize = bounded(raster);
  // Repaints (including the asynchronous coverage query) need no more
  // geometry passes for an identical, static, single indexed layer.
  const bool single = canCache && prepared.size() == 1;
  const auto viewportTransform = projection * view * modelMatrix();
  if (single && cached && gpu.cachedViewportTransform == viewportTransform &&
      gpu.cachedOrderUploads == orderUploads && gpu.viewport.surface &&
      gpu.viewport.surface->size() == targetSize) return true;
  gpu.cachedViewportTransform.reset();
  if (!allocate(gpu.viewport.surface, targetSize) || !begin(*gpu.viewport.surface)) return false;
  // All visible models may occlude the active model. Other objects write only
  // depth and an invalid photo mark; they never acquire its photograph.
  for (const auto &state : prepared) {
    const bool inactive = state != activeScene;
    QScopedValueRollback<std::shared_ptr<SceneState>> sceneScope(mScene, state);
    QScopedValueRollback<bool> backgroundScope(mRenderingInactiveScene, inactive);
    QScopedValueRollback<QMatrix4x4> displayScope(mLayerDisplayTransform,
        sceneDisplayTransform(*state, *activeScene));
    drawPreparedSceneGeometry(view, projection,
        inactive ? PhotoDepthPass::Occluder : PhotoDepthPass::Surface, targetSize, mOrthographic);
  }
  weakLayers(gpu.viewport, view, projection, targetSize, mOrthographic);
  if (single) {
    gpu.cachedViewportTransform = viewportTransform;
    gpu.cachedOrderUploads = orderUploads;
  }
  return true;
}

GLuint NativeViewport::photoExteriorMask(const PhotoProjectionFrame &frame, const QSize &raster) {
  if (!frame.sameOpticalCenter && !(frame.hasDepth && frame.contextDepth > 0.F)) return 0;
  // Render the same warped sensor boundary as the photo, never the extent of
  // the Gaussian cloud. Keep depth, other objects and the navigation grid out
  // of this mask. A missing projection or unavailable target leaves geometry on.
  auto &target = mPhotoOverlayGpu->exterior;
  const QSize size = frame.hasDepth ? mPhotoOverlayGpu->viewport.surface->size()
      : (std::max(raster.width(), raster.height()) > 1536
          ? raster.scaled(1536, 1536, Qt::KeepAspectRatio).expandedTo(QSize(1,1)) : raster);
  GLint draw = 0, read = 0;
  glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
  glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
  const auto restore = qScopeGuard([&] {
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, GLuint(draw));
    glBindFramebuffer(GL_READ_FRAMEBUFFER, GLuint(read));
    glViewport(0, 0, raster.width(), raster.height());
  });
  if (!target || target->size() != size) {
    QOpenGLFramebufferObjectFormat format;
    format.setInternalTextureFormat(GL_R8);
    target = std::make_unique<QOpenGLFramebufferObject>(size, format);
    if (!target->isValid()) return 0;
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, target->texture());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);
  }
  if (!target->isValid() || !target->bind() ||
      !drawCalibratedPhoto(frame, size, PhotoPass::Exterior)) return 0;
  return target->texture();
}

bool NativeViewport::drawCalibratedPhoto(const PhotoProjectionFrame &frame, const QSize &raster,
                                         const PhotoPass pass) {
  const bool exteriorPass = pass == PhotoPass::Exterior;
  auto &gpu = *mPhotoOverlayGpu;
  auto &program = exteriorPass ? mPhotoCompositor->exteriorMask : mPhotoCompositor->compositor;
  if (!program.bind()) {
    mCalibratedPhotoProjectionUnavailable = true;
    return false;
  }
  glViewport(0, 0, raster.width(), raster.height());
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_SCISSOR_TEST);
  glDisable(GL_STENCIL_TEST);
  glDisable(GL_CULL_FACE);
  glDepthMask(GL_FALSE);
  glEnable(GL_BLEND);
  glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  const QRect &photo = frame.wholePhoto;
  program.setUniformValue("boundedPhoto", pass == PhotoPass::Bounded);
  program.setUniformValue("opaqueCover", frame.opaqueCover);
  program.setUniformValue("registeredPhoto", !frame.outline.isEmpty());
  program.setUniformValue("sceneSheet", mPhotoMode == PhotoMode::Sheet);
  program.setUniformValue("surfaceFit", frame.fitToSurface);
  const bool priority = !exteriorPass && mCalibratedPhotoInFront && frame.fitToSurface &&
      frame.hasDepth && mPhotoMode == PhotoMode::Registered &&
      mScene->mRenderMode == RenderMode::Gaussians && gaussianRenderingAvailable();
  program.setUniformValue("displayDepth", 7);
  QVector4D viewportLens;
  if (priority) {
    const auto lens = projectionMatrix();
    viewportLens = QVector4D(lens(2,2),lens(2,3),lens(3,2),lens(3,3));
    program.setUniformValue("viewportLens", viewportLens);
  }
  const int grid = frame.hasDepth && frame.contextDepth > 0.F ? PhotoCompositor::gridSide : 0;
  auto &matches = gpu.matches;
  const bool resolveCover = priority && frame.opaqueCover && grid > 0 && !frame.sameOpticalCenter &&
                            mPhotoCompositor->prepareResolve();
  if (resolveCover && (!matches || matches->size() != raster)) {
    // Qt binds the new FBO during construction. If the next pass saves that
    // binding, the first drag/resize resolves back into its own input texture.
    GLint draw = 0, read = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
    const auto restoreTargets = qScopeGuard([&] {
      glBindFramebuffer(GL_DRAW_FRAMEBUFFER, GLuint(draw));
      glBindFramebuffer(GL_READ_FRAMEBUFFER, GLuint(read));
    });
    glActiveTexture(GL_TEXTURE0);
    QOpenGLFramebufferObjectFormat format;
    format.setInternalTextureFormat(GL_RGBA8);
    matches = std::make_unique<QOpenGLFramebufferObject>(raster, format);
    if (!matches->isValid()) matches.reset();
  }
  program.setUniformValue("collectMatches",false);
  program.setUniformValue("contextGrid", grid);
  if (grid) {
    program.setUniformValue("contextDepth", frame.contextDepth);
    program.setUniformValue("rayOrigin", frame.rayOrigin);
    program.setUniformValue("rayDirection", frame.rayDirection);
  }
  program.setUniformValue("screenToImage", frame.screenToImage);
  program.setUniformValue("photoRect", QVector4D(photo.x(), raster.height() - photo.y() - photo.height(),
                                                 photo.width(), photo.height()));
  program.setUniformValue("hasDepth", frame.hasDepth);
  program.setUniformValue("sameEye", frame.sameOpticalCenter);
  program.setUniformValue("picture", 0);
  program.setUniformValue("captureDepth", 1);
  program.setUniformValue("viewportDepth", 2);
  program.setUniformValue("captureWeakSeed", 3);
  program.setUniformValue("captureWeakSupport", 4);
  program.setUniformValue("viewportWeakSeed", 5);
  program.setUniformValue("viewportWeakSupport", 6);
  const bool captureWeak = frame.hasDepth && gpu.capture.weakReady;
  const bool viewportWeak = frame.hasDepth && gpu.viewport.weakReady;
  program.setUniformValue("captureHasWeak", captureWeak);
  program.setUniformValue("viewportHasWeak", viewportWeak);
  const auto clipToCapture = frame.captureProjection * frame.captureView * frame.inverseViewProjection;
  program.setUniformValue("clipToCapture", clipToCapture);
  program.setUniformValue("clipToWorldW", frame.inverseViewProjection.row(3));
  const QVector2D captureFactors(frame.captureProjection(2,2), frame.captureProjection(2,3));
  program.setUniformValue("captureDepthFactors", captureFactors);
  const auto pixels = gpu.capture.surface ? gpu.capture.surface->size() : frame.captureRaster;
  const float focal = 0.5F * std::min(frame.captureProjection(0,0) * pixels.width(),
                                      frame.captureProjection(1,1) * pixels.height());
  program.setUniformValue("captureFocalPixels", std::max(focal, 1.0F));
  program.setUniformValue("opacity", float(mCalibratedPhotoOpacity) / 100.F);
  const std::array<GLuint,7> textures{gpu.photo,
      frame.hasDepth ? gpu.capture.surface->texture() : 0U,
      frame.hasDepth ? gpu.viewport.surface->texture() : 0U,
      captureWeak ? gpu.capture.weakSeed->texture() : 0U,
      captureWeak ? gpu.capture.weakSupport->texture() : 0U,
      viewportWeak ? gpu.viewport.weakSeed->texture() : 0U,
      viewportWeak ? gpu.viewport.weakSupport->texture() : 0U};
  for (size_t i = 0; i < textures.size(); ++i) {
    glActiveTexture(GL_TEXTURE0 + GLenum(i));
    glBindTexture(GL_TEXTURE_2D, textures[i]);
  }
  bool prepared = false;
  if (priority) {
    // The solid photo samples the depth estimate twice as densely in each
    // dimension. R = view, G = capture. Other modes keep their old budget.
    auto &proxy = gpu.displayDepth;
    const int divisor = frame.opaqueCover ? 2 : 4;
    const QSize size = (gpu.viewport.surface->size().expandedTo(pixels) / divisor).expandedTo(QSize(1,1));
    GLint draw=0, read=0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&draw);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);
    glActiveTexture(GL_TEXTURE7);
    if (!proxy || proxy->size() != size) {
      QOpenGLFramebufferObjectFormat format;
      format.setInternalTextureFormat(GL_RG32F);
      proxy = std::make_unique<QOpenGLFramebufferObject>(size,format);
    }
    glBindTexture(GL_TEXTURE_2D,0);
    auto &estimator = mPhotoCompositor->estimateDepth;
    if (proxy->isValid() && proxy->bind() && estimator.bind()) {
      glViewport(0,0,size.width(),size.height());
      glDisable(GL_BLEND);
      estimator.setUniformValue("contextGrid",0);
      estimator.setUniformValue("viewportDepth",2);
      estimator.setUniformValue("captureDepth",1);
      estimator.setUniformValue("viewportLens",viewportLens);
      estimator.setUniformValue("captureDepthFactors",captureFactors);
      QOpenGLVertexArrayObject::Binder bind(&mPhotoCompositor->vertices);
      glDrawArrays(GL_TRIANGLES,0,3);
      program.bind();
      glEnable(GL_BLEND);
      prepared = true;
    }
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,GLuint(draw));
    glBindFramebuffer(GL_READ_FRAMEBUFFER,GLuint(read));
    glViewport(0,0,raster.width(),raster.height());
    if (prepared) glBindTexture(GL_TEXTURE_2D,proxy->texture());
  }
  program.setUniformValue("photoPriority", prepared);
  PhotoOverlayGpu::CoverageFrame coverage{clipToCapture, frame.inverseViewProjection, raster, gpu.imageKey,
      mScene->id, {}, frame.sameOpticalCenter, frame.fitToSurface, frame.opaqueCover, frame.contextDepth};
  if (!exteriorPass && frame.hasDepth) {
    for (const auto &state : displayedSceneStates()) {
      coverage.layers.append(PhotoOverlayGpu::CoverageLayer{
          state->id, state->mSceneGeneration, state->mRenderMode, sceneDisplayTransform(*state, *mScene),
          state->mModelTranslation, state->mModelRotation, state->mModelScale, state->gaussianGpu.attributeUploads(),
          state->mRenderedPointCount, state->mRenderedMeshIndexCount, state->mUploadedFullResolutionPointCount,
          state->mUploadedFullResolutionMeshTriangleCount, state->mEditModel.deletedCount(), state->processingGpuSuspended});
    }
  }
  if (!exteriorPass && gpu.queryingCoverage) {
    GLuint ready = GL_FALSE;
    glGetQueryObjectuiv(gpu.coverageQuery, GL_QUERY_RESULT_AVAILABLE, &ready);
    if (ready) {
      GLuint visible = GL_FALSE;
      glGetQueryObjectuiv(gpu.coverageQuery, GL_QUERY_RESULT, &visible);
      gpu.covered = visible != GL_FALSE;
      gpu.measuredCoverage = std::move(gpu.queryingCoverage);
      gpu.queryingCoverage.reset();
    }
  }
  if (!exteriorPass) {
    if (!photo.isEmpty() || !frame.outline.isEmpty()) mCalibratedPhotoHasCoverage = true;
    else if (gpu.measuredCoverage == coverage) mCalibratedPhotoHasCoverage = gpu.covered;
    if (!gpu.coverageQuery) glGenQueries(1, &gpu.coverageQuery);
  }
  // Keep the intermediate pass out of the real coverage query. A failed
  // allocation or bind leaves the normal opaque photo/context path intact.
  bool resolving = false;
  if (resolveCover && matches) {
    GLint draw=0, read=0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&draw);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);
    if (matches->bind()) {
      glDisable(GL_BLEND);
      constexpr GLfloat empty[4]{};
      glClearBufferfv(GL_COLOR,0,empty);
      program.setUniformValue("collectMatches",true);
      mPhotoCompositor->drawGrid(*this, PhotoCompositor::GridPass::Matches, mScene->mHasSurfelAttributes);
      program.setUniformValue("collectMatches",false);
      glEnable(GL_BLEND);
      resolving = true;
    }
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,GLuint(draw));
    glBindFramebuffer(GL_READ_FRAMEBUFFER,GLuint(read));
    if (resolving) {
      auto &resolve = mPhotoCompositor->resolve;
      resolving = resolve.bind();
      if (resolving) {
        resolve.setUniformValue("matches",0);
        resolve.setUniformValue("viewportDepth",2);
        resolve.setUniformValue("viewportLens",viewportLens);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D,matches->texture());
      }
    }
  }
  const bool measure = !exteriorPass && gpu.coverageQuery &&
      !mCalibratedPhotoHasCoverage.has_value() && !gpu.queryingCoverage;
  if (measure) {
    // The query wraps the real photo fragments, including shader discards.
    // Never wait for its result while submitting the viewport.
    glBeginQuery(GL_ANY_SAMPLES_PASSED, gpu.coverageQuery);
    gpu.queryingCoverage = std::move(coverage);
    gpu.remainingCoveragePolls = 8;
  }
  if (grid && !resolving) {
    const auto passKind = exteriorPass ? PhotoCompositor::GridPass::Mask : PhotoCompositor::GridPass::Direct;
    mPhotoCompositor->drawGrid(*this, passKind, mScene->mHasSurfelAttributes);
  } else {
    QOpenGLVertexArrayObject::Binder bind(&mPhotoCompositor->vertices);
    glDrawArrays(GL_TRIANGLES, 0, 3);
  }
  if (measure) glEndQuery(GL_ANY_SAMPLES_PASSED);
  if (!exteriorPass && gpu.queryingCoverage && !gpu.coveragePollScheduled && gpu.remainingCoveragePolls > 0) {
    gpu.coveragePollScheduled = true;
    --gpu.remainingCoveragePolls;
    QTimer::singleShot(16, this, [this] {
      if (!mPhotoOverlayGpu) return;
      mPhotoOverlayGpu->coveragePollScheduled = false;
      if (mShowCalibratedPhoto && isVisible() && !window()->isMinimized()) update();
    });
  }
  if (prepared) {
    glActiveTexture(GL_TEXTURE7);
    glBindTexture(GL_TEXTURE_2D,0);
  }
  for (size_t i = 0; i < textures.size(); ++i) {
    glActiveTexture(GL_TEXTURE0 + GLenum(i));
    glBindTexture(GL_TEXTURE_2D, 0);
  }
  glActiveTexture(GL_TEXTURE0);
  if (resolving) mPhotoCompositor->resolve.release();
  else program.release();
  glDisable(GL_BLEND);
  glDepthMask(GL_TRUE);
  glEnable(GL_DEPTH_TEST);
  return true;
}

void NativeViewport::releaseCalibratedPhotoLayers() {
  if (!mPhotoOverlayGpu) return;
  if (context() && QOpenGLContext::currentContext() == context()) {
    if (const auto photo = mPhotoOverlayGpu->photo) glDeleteTextures(1, &photo);
    if (const auto query = mPhotoOverlayGpu->coverageQuery) glDeleteQueries(1, &query);
  }
  mPhotoOverlayGpu.reset();
}

void NativeViewport::releaseCalibratedPhotoGl() {
  if (!mPhotoCompositor && !mPhotoOverlayGpu) return;
  auto *const previous = QOpenGLContext::currentContext();
  auto *const previousSurface = previous ? previous->surface() : nullptr;
  auto *const owner = context();
  if (owner && owner->isValid() && previous != owner) makeCurrent();
  releaseCalibratedPhotoLayers();
  mPhotoCompositor.reset();
  if (owner && previous != owner && QOpenGLContext::currentContext() == owner) {
    doneCurrent();
    if (previous && previous->isValid() && previousSurface) previous->makeCurrent(previousSurface);
  }
}

QString NativeViewport::calibratedPhotoStatusText() const {
  if (!mShowCalibratedPhoto || !mScene->visible) return {};
  if (displayingProcessingPreview() && (mProcessingPreviewPaused || mProcessingPreviewResumePending))
    return QCoreApplication::translate("Workbench", "画面已冻结，恢复预览后可叠加照片。");
  if (!calibratedPhotoTransformSupported())
    return QCoreApplication::translate("Workbench", "模型使用非等比或镜像变换，无法对齐照片。");
  if (!cameraPhotoContextMatches() || mCalibratedPhotos.isEmpty() || mCalibratedPhotoKeyUnavailable)
    return QCoreApplication::translate("Workbench", "没有可核实的标定照片，未使用原图替代。");
  if (mPhotoFootprint && mPhotoFootprint->index != mCalibratedPhotoIndex)
    return QCoreApplication::translate("Workbench", "正在加载场景叠加照片…");
  if (mCalibratedPhotoIndex < 0)
    return QCoreApplication::translate("Workbench", "正在加载场景叠加照片…");
  if (mCalibratedPhotoRead.status == CameraPhotoStatus::InvalidCalibration)
    return cameraPhotoStatusText(CameraPhotoStatus::InvalidCalibration);
  if (mCalibratedPhotoRead.pixels.isNull())
    return QCoreApplication::translate("Workbench", "标定照片缺失、已变化或不可读取。");
  if (mCalibratedPhotoProjectionUnavailable)
    return mPhotoMode == PhotoMode::Strict
        ? QCoreApplication::translate("Workbench", "此视角暂无法重投影标定照片。")
        : QCoreApplication::translate("Workbench", "暂时无法在场景中显示参考照片。");
  if (mCalibratedPhotoHasCoverage == false)
    return mPhotoMode == PhotoMode::Strict
        ? QCoreApplication::translate("Workbench", "此视角没有可对齐区域。")
        : QCoreApplication::translate("Workbench", "当前视野未显示参考照片。");
  if (!mCalibratedPhotoHasCoverage.has_value() && !mCameraManipulated)
    return QCoreApplication::translate("Workbench", "正在检查照片叠加范围…");
  if (mPresentingLocatedPhoto)
    return QCoreApplication::translate("Workbench", "标定照片 · %1")
        .arg(mCalibratedPhotos.value(mCalibratedPhotoIndex).imageName);
  if (mPhotoMode == PhotoMode::Registered)
    return QCoreApplication::translate("Workbench", "背景延展 · %1")
        .arg(mCalibratedPhotos.value(mCalibratedPhotoIndex).imageName);
  if (mPhotoMode == PhotoMode::DepthOnly)
    return QCoreApplication::translate("Workbench", "表面贴合 · %1")
        .arg(mCalibratedPhotos.value(mCalibratedPhotoIndex).imageName);
  if (mPhotoFootprint && mPhotoMode == PhotoMode::Sheet)
    return QCoreApplication::translate("Workbench", "场景参考照片 · %1")
        .arg(mCalibratedPhotos.value(mCalibratedPhotoIndex).imageName);
  if (mPhotoFootprint)
    return QCoreApplication::translate("Workbench", "配准照片 · %1 · 缩放 %2%")
        .arg(mCalibratedPhotos.value(mCalibratedPhotoIndex).imageName, QString::number(mPhotoFootprint->zoom,'f',1));
  const auto label = mPhotoMode == PhotoMode::Strict
      ? QCoreApplication::translate("Workbench", "标定照片 · %1")
      : QCoreApplication::translate("Workbench", "场景参考照片 · %1");
  return label.arg(mCalibratedPhotos.value(mCalibratedPhotoIndex).imageName);
}

QString NativeViewport::selectionHintText() const {
  return mModelDragActive ? transformStatusText()
      : mSelectedSceneIds.size() > 1
          ? QCoreApplication::translate("Workbench", "已选中 %1 个模型 · G 整体移动 · R 共同中心旋转 · S 等比缩放")
                .arg(mSelectedSceneIds.size())
          : QCoreApplication::translate("Workbench", "模型已选中 · G 移动 · R 旋转 · R R 轨迹球 · S 缩放");
}

QRectF NativeViewport::selectionHintBounds() const {
  return selectionHintLayout().bounds;
}

NativeViewport::SelectionHintLayout NativeViewport::selectionHintLayout() const {
  if (mEditToolsLocked || !mModelSelected || !selectableModelAvailable() ||
      !projectPoint(selectionPivot(), viewProjectionMatrix()).has_value()) return {};
  const auto hud = viewportHudLayout(size(), QFontMetricsF(font()).height());
  const QFont face = hud.tight ? viewportCaptionFont(font(), true) : font();
  const QFontMetrics fm(face);
  const QString full = selectionHintText();
  const int pad = hud.tight ? 5 : 7;
  const int height = fm.height() + (hud.tight ? 6 : 8);
  const int width = fm.horizontalAdvance(full) + 2 * pad;
  const auto gizmo = modelTransformGizmo();
  if (!gizmo.valid) return {};
  const QRectF preferred = transformGizmoHintRect(gizmo, QSizeF(width, height), size());
  const auto nav = navigationGizmo();
  const QRectF rail = transformToolStrip().background;
  const QRectF handles = gizmo.viewRing.boundingRect().adjusted(-4, -4, 4, 4);
  const qreal upper = hud.headingBottom;
  const qreal lower = hud.footerTop - height;
  if (lower < upper) return {};

  // Keep the original pivot-relative placement if it clears the controls.
  // Otherwise choose the widest clear run in a free row. The mini-buttons
  // leave more room on the lower rows than the rotation sphere above them.
  QRectF best, fallback;
  for (qreal y : {preferred.top(), lower, upper, (upper + lower) * 0.5}) {
    if (y < upper || y > lower) continue;
    QRectF row(4, y, this->width() - 8, height);
    if (row.intersects(rail)) row.setLeft(rail.right() + 4);
    for (const auto &part : {nav.rotateBounds, nav.projectionLabel, nav.zoomButton,
                             nav.panButton, nav.cameraButton, nav.projectionButton})
      if (row.intersects(part)) row.setRight(part.left() - 4);
    if (row.isEmpty()) continue;
    if (row.width() > fallback.width()) fallback = row;
    if (row.intersects(handles)) {
      const qreal left = handles.left() - row.left();
      const qreal right = row.right() - handles.right();
      if (left > right) row.setRight(handles.left());
      else row.setLeft(handles.right());
    }
    if (row.contains(preferred)) return {preferred, full, face};
    if (row.width() > best.width()) best = row;
    if (best.width() >= width) break;
  }
  // Never let a long translated shortcut list run outside the badge. The
  // details control retains the full text even at the most compact widths.
  QString label = full;
  if (!mModelDragActive && best.width() < width)
    label = QCoreApplication::translate("Workbench", "已选中");
  if (best.width() < fm.horizontalAdvance(label) + 2 * pad && fallback.width() > best.width())
    best = fallback;
  if (best.width() <= 2 * pad) return {};
  label = fm.elidedText(label, mModelDragActive ? Qt::ElideMiddle : Qt::ElideRight,
                        int(std::floor(best.width())) - 2 * pad);
  const qreal span = std::min(best.width(), qreal(fm.horizontalAdvance(label) + 2 * pad));
  const qreal x = std::clamp(gizmo.center.x() - span / 2, best.left(),
                              std::max(best.left(), best.right() - span));
  return {QRectF(x, best.top(), span, height), label, face};
}

void NativeViewport::drawModelSelection(
    QPainter &painter, const QMatrix4x4 &modelViewProjection) {
  if (mEditToolsLocked || !mModelSelected || !selectableModelAvailable()) {
    return;
  }

  painter.save();
  painter.setRenderHint(QPainter::Antialiasing, true);
  Q_UNUSED(modelViewProjection);
  const ViewportColors colors = viewportColors();
  const auto center = projectPoint(selectionPivot(), viewProjectionMatrix());
  if (center.has_value()) {
    if (mModelDragActive && mMode == InteractionMode::Rotate) {
      painter.setPen(QPen(themeInk(QColor(255, 173, 66, 205),
                                   QColor(168, 102, 18, 225)), 1.7,
                          Qt::DashLine, Qt::RoundCap));
      painter.setBrush(Qt::NoBrush);
      painter.drawEllipse(*center, mModelRotationRadiusPixels,
                          mModelRotationRadiusPixels);
    }
    if (mModelDragActive &&
        mTransformConstraint.kind != TransformConstraintKind::None) {
      const QVector3D pivot = mGroupPivot;
      const QVector3D axis = transformConstraintAxis();
      const float extent = std::max(mScene->editRadius() * 3.0F, 1.0F);
      const auto start =
          projectPoint(pivot - axis * extent, viewProjectionMatrix());
      const auto end =
          projectPoint(pivot + axis * extent, viewProjectionMatrix());
      if (start.has_value() && end.has_value()) {
        painter.setPen(QPen(navigationAxisColor(mTransformConstraint.axis),
                            2.2, Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(*start, *end);
      }
    }
    painter.setPen(QPen(themeInk(QColor(255, 187, 84, 245),
                                 QColor(167, 98, 12, 245)), 1.5));
    painter.setBrush(themeInk(QColor(255, 166, 64, 72),
                              QColor(195, 131, 28, 50)));
    const qreal pivotRadius = modelTransformGizmo().centerHandle.width() * 0.3;
    painter.drawEllipse(*center, pivotRadius, pivotRadius);
    const auto hint = selectionHintLayout();
    if (!hint.bounds.isEmpty()) {
      painter.setPen(overlayBorder());
      painter.setBrush(overlaySurface(colors.hintCard, 225));
      painter.drawRoundedRect(hint.bounds, 5.0, 5.0);
      painter.setPen(colors.hintText);
      painter.setFont(hint.font);
      painter.drawText(hint.bounds, Qt::AlignCenter | Qt::TextSingleLine, hint.text);
    }
  }
  painter.restore();
}

void NativeViewport::drawModelTransformGizmo(QPainter &painter) {
  if (mEditToolsLocked) { mTransformCoverage.clear(); return; }
  const auto layout = modelTransformGizmo();
  if (!layout.valid) { mTransformCoverage.clear(); return; }
  const auto colors = viewportColors();
  TransformGizmoStyle style;
  style.axes = {navigationAxisColor(0), navigationAxisColor(1), navigationAxisColor(2)};
  style.highlight = colors.highlight;
  style.neutral = colors.viewRing;
  style.centerEdge = colors.handleEdge;
  style.light = lightViewport();
  const auto highlight = mTransformGizmoPress.isValid() ? mTransformGizmoPress : mTransformGizmoHover;
  const bool dragging = mTransformGizmoDragActive || mModelDragActive;
  const auto key = transformOverlayKey(layout, mTransformGizmoMode, style, highlight, dragging);
  const bool covered = !key.isEmpty() && mTransformCoverage.paint(painter,
      transformOverlayBounds(layout, QRectF(rect())), key,
      [&](QPainter &raster, QJsonObject &) {
        paintTransformGizmo(raster, layout, mTransformGizmoMode, style, highlight, dragging);
      });
  if (!covered)
    paintTransformGizmo(painter, layout, mTransformGizmoMode, style, highlight, dragging);
  if (mRenderDiagnostics && mRenderDiagnostics->recording())
    mRenderDiagnostics->note(QStringLiteral("transform-coverage"), QJsonObject{
        {"method", covered ? "native-dpr-raster-aa/1" : "original-vector-fallback"},
        {"mode", int(mTransformGizmoMode)}, {"cacheHit", covered && mTransformCoverage.lastHit()},
        {"generation", qint64(mTransformCoverage.generation())},
        {"peakOwnedCpuBytes", qint64(mTransformCoverage.peakCpuBytes())},
        {"requestedImageUploadBytes", qint64(mTransformCoverage.requestedGpuBytes())},
        {"hitGeometryUnchanged", true}, {"fullViewportSupersampling", false}});
}

void NativeViewport::drawTransformToolStrip(QPainter &painter) {
  if (mEditToolsLocked || !selectableModelAvailable()) {
    return;
  }
  const TransformToolStripLayout layout = transformToolStrip();
  static const std::array<TransformGizmoMode, 4> modes = {
      TransformGizmoMode::Move, TransformGizmoMode::Rotate,
      TransformGizmoMode::Scale, TransformGizmoMode::Transform};
  static const std::array<WorkbenchIconId, 4> icons = {
      WorkbenchIconId::Move, WorkbenchIconId::Rotate,
      WorkbenchIconId::Scale, WorkbenchIconId::Transform};
  const ViewportColors colors = viewportColors();
  painter.save();
  painter.setRenderHint(QPainter::Antialiasing, true);
  if (layout.background.isEmpty()) {
    painter.restore();
    return;
  }
  const qreal scale = layout.buttons.front().width() / 34.0;
  const qreal rounding = 4.0 * scale;
  painter.setPen(QPen(colors.toolBorder, scale));
  painter.setBrush(colors.toolCard);
  painter.drawRoundedRect(layout.background, rounding + scale,
                          rounding + scale);

  const auto drawSeparator = [&](const QRectF &first, const QRectF &second) {
    painter.setPen(QPen(colors.toolBorder, scale));
    if (std::abs(first.center().y() - second.center().y()) < scale) {
      const qreal x = (first.right() + second.left()) * 0.5;
      painter.drawLine(QPointF(x, first.top() + 8.0 * scale),
                       QPointF(x, first.bottom() - 8.0 * scale));
    } else if (std::abs(first.center().x() - second.center().x()) < scale) {
      const qreal y = (first.bottom() + second.top()) * 0.5;
      painter.drawLine(QPointF(first.left() + 5.0 * scale, y),
                       QPointF(first.right() - 5.0 * scale, y));
    }
    // Wrapped-row boundaries need no rule through neighbouring controls.
  };
  drawSeparator(layout.buttons[2], layout.buttons[3]);
  drawSeparator(layout.buttons[3], layout.orientationButton);

  const auto iconRect = [scale](const QRectF &button) {
    const qreal size = 20.0 * scale;
    return QRectF(button.center() - QPointF(size * 0.5, size * 0.5),
                  QSizeF(size, size));
  };

  for (int index = 0; index < 4; ++index) {
    const QRectF rect = layout.buttons[static_cast<std::size_t>(index)];
    const bool active =
        mTransformGizmoMode == modes.at(static_cast<std::size_t>(index));
    const bool hover = mTransformToolHover == index;
    if (active || hover) {
      painter.setPen(Qt::NoPen);
      painter.setBrush(active ? colors.toolActive : colors.toolHover);
      painter.drawRoundedRect(rect, rounding, rounding);
    }
    paintWorkbenchIcon(painter, icons.at(static_cast<std::size_t>(index)),
                       iconRect(rect),
                       active ? QColor(255, 255, 255) : colors.toolIcon);
  }

  const bool locked = modelGizmoOrientationLocked();
  const bool local = modelGizmoUsesLocalOrientation();
  if (!locked && mTransformToolHover == 4) {
    painter.setPen(Qt::NoPen);
    painter.setBrush(colors.toolHover);
    painter.drawRoundedRect(layout.orientationButton, rounding, rounding);
  }
  const bool uniformScale = locked && mSelectedSceneIds.size() > 1;
  paintWorkbenchIcon(painter,
                     uniformScale ? WorkbenchIconId::Scale
                                  : local ? WorkbenchIconId::Local
                                          : WorkbenchIconId::Global,
                     iconRect(layout.orientationButton),
                     locked ? colors.disabledText : colors.toolIcon);
  if (locked) {
    // The small lock badge communicates the current constraint; the existing
    // translated hover text explains why this coordinate control is disabled.
    const qreal badge = 10.0 * scale;
    const QRectF badgeRect(layout.orientationButton.right() - badge - scale,
                           layout.orientationButton.bottom() - badge - scale,
                           badge, badge);
    painter.setPen(Qt::NoPen);
    painter.setBrush(colors.toolCard);
    painter.drawRoundedRect(badgeRect.adjusted(-scale, -scale, scale, scale),
                            2.0 * scale, 2.0 * scale);
    paintWorkbenchIcon(painter, WorkbenchIconId::Locked, badgeRect,
                       colors.disabledText);
  }
  painter.restore();
}

void NativeViewport::drawSelectionGesture(QPainter &painter) {
  const bool drawBrushCursor =
      mMode == InteractionMode::Brush && mBrushCursorVisible;
  if (!mSelectionGestureActive && !drawBrushCursor) {
    return;
  }

  painter.save();
  painter.setRenderHint(QPainter::Antialiasing, true);
  const ViewportColors colors = viewportColors();
  const QColor brushEdge = themeInk(QColor(124, 219, 191), QColor(17, 117, 97));
  if (mMode == InteractionMode::Brush) {
    if (mSelectionGestureActive && !mSelectionPath.isEmpty()) {
      QPainterPath stroke;
      stroke.moveTo(mSelectionPath.first());
      for (qsizetype index = 1; index < mSelectionPath.size(); ++index) {
        stroke.lineTo(mSelectionPath.at(index));
      }
      stroke.lineTo(mSelectionCurrent);
      painter.setBrush(Qt::NoBrush);
      painter.setPen(QPen(translucent(colors.accent, 48), mBrushRadius * 2.0,
                          Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
      painter.drawPath(stroke);
      painter.setPen(QPen(translucent(brushEdge, 205), 1.2, Qt::SolidLine,
                          Qt::RoundCap, Qt::RoundJoin));
      painter.drawPath(stroke);
    }
    if (drawBrushCursor) {
      painter.setBrush(translucent(colors.accent, 20));
      painter.setPen(QPen(translucent(brushEdge, 220), 1.4));
      painter.drawEllipse(mBrushCursorPosition, mBrushRadius, mBrushRadius);
    }
    painter.restore();
    return;
  }

  painter.setPen(QPen(colors.accent, 1.5, Qt::SolidLine));
  painter.setBrush(translucent(colors.accent, 36));
  if (mMode == InteractionMode::Rectangle) {
    painter.drawRect(QRectF(mSelectionStart, mSelectionCurrent).normalized());
  } else if (mMode == InteractionMode::Lasso && !mSelectionPath.isEmpty()) {
    QPainterPath path;
    path.moveTo(mSelectionPath.first());
    for (qsizetype index = 1; index < mSelectionPath.size(); ++index) {
      path.lineTo(mSelectionPath.at(index));
    }
    path.lineTo(mSelectionCurrent);
    path.closeSubpath();
    painter.drawPath(path);
  }
  painter.restore();
}

void NativeViewport::drawOverlay(QPainter &painter) {
  const ViewportColors colors = viewportColors();
  painter.save();
  if(!mCropPreviewSource.isEmpty()&&mCropPreviewSource==scenePath()&&sceneCoordinates().valid){
    const auto vp=viewProjectionMatrix()*modelMatrix();
    auto project=[&](const std::array<double,3> &p){return projectPoint(sceneCoordinates().localFromGlobal({p[0],p[1],p[2]}),vp);};
    auto line=[&](const auto &a,const auto &b){const auto pa=project(a),pb=project(b);if(pa&&pb)painter.drawLine(*pa,*pb);};
    for(int axis=0;axis<3;++axis){const int u=(axis+1)%3,v=(axis+2)%3;
      painter.setPen(QPen(colors.highlight,2));for(int k=0;k<4;++k){auto a=mCropLow,b=mCropLow;
        a[u]=b[u]=(k&1)?mCropHigh[u]:mCropLow[u];a[v]=b[v]=(k&2)?mCropHigh[v]:mCropLow[v];b[axis]=mCropHigh[axis];line(a,b);}
      auto gridColor=colors.highlight;gridColor.setAlpha(180);painter.setPen(QPen(gridColor,1,Qt::DashLine));
      const int cells=mCropCells[axis];for(int s=1;s<cells;s+=std::max(1,(cells+15)/16)){
        auto a=mCropLow;a[axis]=std::lerp(mCropLow[axis],mCropHigh[axis],double(s)/cells);auto b=a,c=a,d=a;
        b[u]=c[u]=mCropHigh[u];c[v]=d[v]=mCropHigh[v];line(a,b);line(b,c);line(c,d);line(d,a);}
    }
  }
  painter.setPen(overlayBorder());
  painter.setBrush(overlaySurface(colors.card, 225));

  const QString sceneName = mReconstructionReviewOnly
                                ? QCoreApplication::translate("Workbench", "重建质检（只读）")
                                : (trainingGpuPreviewForScene() && mTrainingGpuPreview.hasFrame())
                                ? mScene->mRenderMode == RenderMode::Points
                                      ? QCoreApplication::translate("Workbench", "训练中 · 点云增密预览")
                                      : QCoreApplication::translate("Workbench", "训练中 · GPU 实时预览")
                                : mScene->mScenePath.isEmpty()
                                      ? QCoreApplication::translate("Workbench", "未载入场景")
                                      : QFileInfo(mScene->mScenePath).fileName();
  const QString project =
      mProjectLabel.isEmpty() ? QCoreApplication::translate("Workbench", "未打开工程") : mProjectLabel;
  QString count;
  if (mReconstructionReviewOnly) {
    count = QCoreApplication::translate("Workbench", "显示稀疏点：%1 · 相机：%2 · 只读")
        .arg(formatCount(mScene->mPreviewPointCount), formatCount(cameraCount()));
  } else if ((trainingGpuPreviewForScene() && mTrainingGpuPreview.hasFrame())) {
    count = mScene->mRenderMode == RenderMode::Points
                ? QCoreApplication::translate("Workbench", "迭代 %1 | %2 高斯中心（点云）| 共享 GPU 显存")
                      .arg(mTrainingGpuPreview.iteration())
                      .arg(formatCount(mTrainingGpuPreview.pointCount()))
                : QCoreApplication::translate("Workbench", "迭代 %1 | %2 高斯 | 共享 GPU 显存")
                      .arg(mTrainingGpuPreview.iteration())
                      .arg(formatCount(mTrainingGpuPreview.pointCount()));
  } else if (mScene->previewLoadBusy) {
    count = QCoreApplication::translate("Workbench", "正在读取 PLY 场景...");
  } else if (mScene->previewLoadFailed) {
    count = QCoreApplication::translate("Workbench", "预览更新失败 · 继续显示上一结果");
  } else if (!mScene->mSceneLoadMessage.isEmpty()) {
    count = AppLanguage::diagnosticText(mScene->mSceneLoadMessage);
  } else if (pagedMeshAvailable()) {
    count = QCoreApplication::translate("Workbench", "%1 顶点 | %2 面 | %3 三角形 | %4 | 当前绘制 %5 | "
                "GPU LOD 缓存 %6 | 只读")
                .arg(formatCount(mScene->mMeshCache.fullVertexCount),
                     formatCount(mScene->mMeshCache.fullFaceCount),
                     formatCount(mScene->mMeshCache.renderableTriangleCount),
                     mScene->mProgressiveUploadActive
                         ? QCoreApplication::translate("Workbench", "磁盘分页")
                         : mInteractionLodActive
                               ? QCoreApplication::translate("Workbench", "网格分页预览")
                               : QCoreApplication::translate("Workbench", "叶级细节"),
                     formatCount(mScene->mDrawnFullResolutionMeshTriangleCount),
                     formatCount(mScene->mUploadedFullResolutionMeshTriangleCount));
    if (!mScene->mMeshCacheError.isEmpty()) {
      count += QCoreApplication::translate("Workbench", " | 分页错误");
    }
  } else if (mScene->mPreviewOnlyScene) {
    count = QCoreApplication::translate("Workbench", "%1 点 | %2 | GPU 驻留 %3 / %4 | 只读")
                .arg(formatCount(mScene->mPreviewPointCount),
                     mScene->mProgressiveUploadActive
                         ? QCoreApplication::translate("Workbench", "磁盘分页")
                         : mInteractionLodActive
                               ? QCoreApplication::translate("Workbench", "八叉树 LOD")
                               : QCoreApplication::translate("Workbench", "叶级细节"),
                     formatCount(mScene->mUploadedFullResolutionPointCount),
                     formatCount(mPointCacheGpuBudgetBytes /
                                 sizeof(PointPreviewVertex)));
    if (!mScene->mPointCacheError.isEmpty()) {
      count += QCoreApplication::translate("Workbench", " | 分页错误");
    }
  } else if (mScene->mSourceFaceCount > 0 && mScene->mPreviewTriangleCount > 0) {
    count = QCoreApplication::translate("Workbench", "%1 顶点 | %2 面 | %3 预览三角形")
                .arg(formatCount(mScene->mSourceVertexCount),
                     formatCount(mScene->mSourceFaceCount),
                     formatCount(mScene->mPreviewTriangleCount));
  } else if (mScene->mGaussianCount > 0 && mScene->mPreviewPointCount > 0 &&
             mScene->mGaussianCount != mScene->mPreviewPointCount) {
    count = QCoreApplication::translate("Workbench", "%1 %2 | 预览 %3")
                .arg(formatCount(mScene->mGaussianCount),
                     mScene->mHasGaussianAttributes ? QCoreApplication::translate("Workbench", "高斯")
                                            : QCoreApplication::translate("Workbench", "点"),
                     formatCount(mScene->mPreviewPointCount));
  } else if (mScene->mGaussianCount > 0) {
    count = QStringLiteral("%1 %2").arg(
        formatCount(mScene->mGaussianCount),
        mScene->mHasGaussianAttributes ? QCoreApplication::translate("Workbench", "高斯") : QCoreApplication::translate("Workbench", "点"));
  } else {
    count = QCoreApplication::translate("Workbench", "场景数据待载入");
  }
  if (mScene->mHasMesh) {
    if (mScene->mMeshTextureReady && mScene->mMeshTextureSize.isValid()) {
      count += QCoreApplication::translate("Workbench", " | 贴图 %1 · %2×%3")
                   .arg(QFileInfo(mScene->mMeshTexturePath).fileName())
                   .arg(mScene->mMeshTextureSize.width())
                   .arg(mScene->mMeshTextureSize.height());
    } else if (mScene->mMeshHasTextureCoordinates) {
      count += QCoreApplication::translate("Workbench", " | UV · 基础颜色回退");
    } else {
      count += QCoreApplication::translate("Workbench", " | 基础颜色");
    }
    if (!mScene->mMeshTextureError.isEmpty()) {
      count += QCoreApplication::translate("Workbench", " | 贴图警告");
    }
  }
  if (mShowCameras) {
    count += QCoreApplication::translate("Workbench", " | 相机 %1%2")
                 .arg(formatCount(cameraCount()),
                      mScene->mCameraGeometry.decimated ? QCoreApplication::translate("Workbench", "（抽稀）")
                                                : QString());
  }
  if (mScene->mSelectionBusy) {
    count += QCoreApplication::translate("Workbench", " | 正在计算选择");
  } else if (mScene->mEditModel.selectedCount() > 0 || mScene->mEditModel.deletedCount() > 0) {
    count += QCoreApplication::translate("Workbench", " | 已选 %1 | 已删 %2")
                 .arg(formatCount(mScene->mEditModel.selectedCount()),
                      formatCount(mScene->mEditModel.deletedCount()));
  }
  const auto hud = viewportHudLayout(size(), QFontMetricsF(font()).height());
  const QFont compactFont = viewportCaptionFont(font(), hud.tight);
  painter.setFont(compactFont);
  const QFontMetrics metrics(compactFont);
  const int lineHeight = metrics.height();
  const int viewportMargin = hud.tight ? 2 : 8;
  const int headerPaddingX = hud.tight ? 3 : 9;
  const int headerPaddingY = hud.tight ? 1 : 5;
  const int lineGap = 1;
  const QString mode =
      mEditToolsLocked ? QCoreApplication::translate("Workbench", "工具已锁定") :
      mScene->mSelectionBusy ? QCoreApplication::translate("Workbench", "选择处理中") : modeLabel(mMode);
  const auto nav = navigationGizmo();
  const int modeWidth = qRound(nav.rotateBounds.width());
  const QString compactCount = count + QStringLiteral(" · ") + mode;
  const bool oneLine = hud.compact && height() < 180 && !mEditToolsLocked &&
      selectableModelAvailable() &&
      transformToolStrip().background.top() < viewportMargin + headerPaddingY + 2 * lineHeight + lineGap + 2;
  const QString title = QStringLiteral("%1  ·  %2").arg(
      oneLine && mModelSelected && hud.sideLabel ? QCoreApplication::translate("Workbench", "已选中")
                                                : project, sceneName);
  const int widthHint =
      (std::max)(metrics.horizontalAdvance(title),
                 metrics.horizontalAdvance(compactCount)) +
      headerPaddingX * 2;
  const int headerHeight =
      headerPaddingY * 2 + lineHeight * 2 + lineGap;
  const qreal headingRight = std::min(nav.rotateBounds.left(), nav.projectionLabel.left());
  const int headerMaxWidth = qMax(1, int(std::floor(headingRight)) - viewportMargin - 4);
  const int headerMinWidth = (std::min)(160, headerMaxWidth);
  const QRect headerRect(
      viewportMargin, viewportMargin,
      std::clamp(widthHint, headerMinWidth, headerMaxWidth), headerHeight);
  // Blender-style unobtrusive viewport captions: no permanent card, border or
  // background wash. A one-pixel shadow keeps text readable over actual models.
  QFont strongFont = compactFont;
  strongFont.setWeight(QFont::DemiBold);
  painter.setFont(strongFont);
  QRect lineRect(headerRect.left() + headerPaddingX,
                 headerRect.top() + headerPaddingY,
                 headerRect.width() - headerPaddingX * 2, lineHeight);
  drawViewportCaption(painter,
      lineRect, Qt::AlignLeft | Qt::AlignVCenter,
      QFontMetrics(strongFont).elidedText(title, Qt::ElideMiddle,
                                          lineRect.width()), colors.text);
  painter.setFont(compactFont);
  painter.setPen(colors.accent);
  lineRect.translate(0, lineHeight + lineGap);
  if (!oneLine)
    drawViewportCaption(painter, lineRect, Qt::AlignLeft | Qt::AlignVCenter,
                        metrics.elidedText(compactCount, Qt::ElideRight, lineRect.width()), colors.muted);

  const QString photoStatus = calibratedPhotoStatusText();
  if (!mProcessingStage.isEmpty()) {
    const QString phase = processingPreviewLabel();
    const QString detail = processingPreviewDetail();
    const int panelWidth = std::min(width() - viewportMargin * 2,
        std::max({metrics.horizontalAdvance(phase), metrics.horizontalAdvance(detail),
                  metrics.horizontalAdvance(photoStatus)}) + headerPaddingX * 2);
    const int photoRowHeight = photoStatus.isEmpty() ? 0 : lineHeight + lineGap;
    const QRect panel(viewportMargin, headerRect.bottom() + 6, panelWidth, headerHeight + 3 + photoRowHeight);
    painter.setPen(overlayBorder());
    painter.setBrush(overlaySurface(colors.processCard, 225));
    painter.drawRoundedRect(panel, 5, 5);
    QRect row = panel.adjusted(headerPaddingX, headerPaddingY, -headerPaddingX, -headerPaddingY);
    row.setHeight(lineHeight);
    painter.setPen(colors.processText);
    painter.drawText(row, Qt::AlignVCenter, metrics.elidedText(phase, Qt::ElideRight, row.width()));
    row.translate(0, lineHeight + lineGap);
    painter.setPen(colors.processDetail);
    painter.drawText(row, Qt::AlignVCenter, metrics.elidedText(detail, Qt::ElideRight, row.width()));
    if (!photoStatus.isEmpty()) {
      row.translate(0, lineHeight + lineGap);
      painter.setPen(colors.processText);
      painter.drawText(row, Qt::AlignVCenter, metrics.elidedText(photoStatus, Qt::ElideMiddle, row.width()));
    }
    if (mProcessingActive && mProcessingProgress >= 0) {
      painter.setPen(Qt::NoPen);
      painter.setBrush(colors.progress);
      painter.drawRect(QRect(panel.left(), panel.bottom() - 2,
          panel.width() * std::clamp(mProcessingProgress, 0, 100) / 100, 2));
    }
  } else if (!photoStatus.isEmpty()) {
    const int left = !mEditToolsLocked && selectableModelAvailable()
        ? qMax(viewportMargin, int(std::ceil(transformToolStrip().background.right())) + viewportMargin)
        : viewportMargin;
    const int available = width() - left - modeWidth - viewportMargin * 2;
    if (available > headerPaddingX * 2) {
      const QString caption = metrics.elidedText(photoStatus, Qt::ElideMiddle, available - headerPaddingX * 2);
      const int badgeWidth = metrics.horizontalAdvance(caption) + headerPaddingX * 2;
      const QRect badge(left + (available - badgeWidth) / 2, headerRect.bottom() + 8,
          badgeWidth, lineHeight + headerPaddingY * 2);
      painter.setPen(overlayBorder());
      painter.setBrush(overlaySurface(colors.card, 240));
      painter.drawRoundedRect(badge, 4, 4);
      painter.setPen(colors.text);
      painter.drawText(badge, Qt::AlignCenter | Qt::TextSingleLine, caption);
    }
  }

  // This is a separate, labelled preview of the verified calibrated image,
  // never a simulated in-scene projection or an archived-original substitute.
  if (width() >= 400 && height() >= 280 && calibratedPhotoReady() &&
      (mCalibratedPhotoProjectionUnavailable || mCalibratedPhotoHasCoverage == false) &&
      !(displayingProcessingPreview() && (mProcessingPreviewPaused || mProcessingPreviewResumePending))) {
    const QSize limit(std::min(200, width() / 4), std::min(136, height() / 3));
    const QSize fitted = mCalibratedPhotoRead.pixels.size().scaled(limit, Qt::KeepAspectRatio);
    const int padding = 6;
    const int captionHeight = lineHeight + padding;
    const QRect pane(width() - viewportMargin - limit.width() - padding * 2,
        height() - viewportMargin - fitted.height() - captionHeight - padding * 2,
        limit.width() + padding * 2, fitted.height() + captionHeight + padding * 2);
    painter.setPen(overlayBorder());
    painter.setBrush(overlaySurface(colors.card, 245));
    painter.drawRoundedRect(pane, 5, 5);
    painter.setPen(colors.text);
    const QRect caption(pane.left() + padding, pane.top() + padding, limit.width(), lineHeight);
    const auto label = QCoreApplication::translate("Workbench", "仅预览 · %1")
        .arg(mCalibratedPhotos.value(mCalibratedPhotoIndex).imageName);
    painter.drawText(caption, Qt::AlignVCenter, metrics.elidedText(label, Qt::ElideMiddle, caption.width()));
    const QRect picture(pane.center().x() - fitted.width() / 2,
        pane.top() + padding + captionHeight, fitted.width(), fitted.height());
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.drawImage(picture, mCalibratedPhotoRead.pixels);
  }

  painter.restore();
}

void NativeViewport::drawAxisGizmo(QPainter &painter) {
  QElapsedTimer hostSpan;
  if (mUiPaintObservation.enabled) hostSpan.start();
  QJsonObject diagnostics;
  const bool recording = mRenderDiagnostics && mRenderDiagnostics->recording();
  const auto layout = navigationGizmo();
  const BlenderNavigationPresentationState state{
       .hover = mNavigationHover,
       .press = mNavigationPress,
       .interactionActive = mNavigationInteractionActive,
       .light = lightViewport(),
       .orthographic = mOrthographic,
       .cameraActive = mCameraViewActive,
       .cameraAvailable = camerasAvailable(),
       .backdrop = viewportColors().backdrop};
  const bool covered = mNavigationCoverage.paint(painter, navigationOverlayBounds(layout),
      navigationOverlayKey(layout, state, AppLanguage::current()),
      [&](QPainter &raster, QJsonObject &metadata) {
        drawBlenderNavigationPresentation(raster, layout, state, &metadata, mUiRasterTraceEnabled);
      });
  if (!covered)
    drawBlenderNavigationPresentation(painter, layout, state, recording ? &diagnostics : nullptr);
  if (recording) {
    if (covered) {
      diagnostics = mNavigationCoverage.diagnostics();
      diagnostics.insert("rasterPaint", diagnostics.value("paint"));
      const auto transform = painter.deviceTransform();
      diagnostics.insert("paint", QJsonObject{
          {"engine", painter.paintEngine() ? int(painter.paintEngine()->type()) : -1},
          {"dpr", devicePixelRatioF()},
          {"deviceTransform", QJsonArray{transform.m11(), transform.m12(), transform.m21(), transform.m22(), transform.dx(), transform.dy()}},
          {"opacity", painter.opacity()}, {"compositionMode", int(painter.compositionMode())}});
    }
    diagnostics.insert("coverage", QJsonObject{
        {"method", covered ? "native-dpr-raster-aa/1" : "original-vector-fallback"},
        {"generation", qint64(mNavigationCoverage.generation())}, {"cacheHit", mNavigationCoverage.lastHit()},
        {"peakOwnedCpuBytes", qint64(mNavigationCoverage.peakCpuBytes())},
        {"requestedImageUploadBytes", qint64(mNavigationCoverage.requestedGpuBytes())},
        {"fullViewportSupersampling", false}, {"actualDriverResidencyMeasured", false}});
    mRenderDiagnostics->note(QStringLiteral("navigation-presentation"), diagnostics);
  }
  if (mUiPaintObservation.enabled) {
    if (mUiPaintObservation.count < UiPaintObservation::capacity) {
      mUiPaintObservation.samples[mUiPaintObservation.count++] = {
          .frameSerial = mRenderedFrameSerial + 1,
          .hostNanoseconds = hostSpan.nsecsElapsed(),
          .logicalWidth = width(), .logicalHeight = height(),
          .devicePixelRatio = devicePixelRatioF(),
          .ownedCpuBytes = mNavigationCoverage.peakCpuBytes(),
          .requestedGpuBytes = mNavigationCoverage.requestedGpuBytes(),
          .cacheGeneration = mNavigationCoverage.generation(),
          .cacheHit = covered && mNavigationCoverage.lastHit(),
          .diagnosticOverlap = recording};
    } else {
      mUiPaintObservation.overflow = true;
    }
  }
}

} // namespace gsw
