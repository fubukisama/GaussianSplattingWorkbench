#include "ScreenSpaceSelection.h"

#include <QVector4D>

#include <algorithm>
#include <cmath>
#include <limits>

namespace gsw {

namespace {
constexpr float kVisibleDepthTolerance = 0.006F;
// In perspective NDC depth compresses near the far plane. Also limit
// the allowed separation to 0.6% of the nearest eye-space distance.
// Orthographic clip W is constant, so its existing NDC test is unchanged.
constexpr float kRelativeEyeDepthTolerance = 0.006F;
constexpr int kMaximumDepthGridDimension = 1280;

struct ProjectedSourcePoint {
  float x = 0.0F;
  float y = 0.0F;
  float depth = 0.0F;
  float clipW = 0.0F;
};

struct CellDepth {
  float depth = std::numeric_limits<float>::infinity();
  float clipW = std::numeric_limits<float>::infinity();
};

bool projectSourcePoint(const PointPosition &point,
                        const QMatrix4x4 &viewProjection,
                        const QSize &viewport,
                        ProjectedSourcePoint &projected) {
  if (!std::isfinite(point.x) || !std::isfinite(point.y) ||
      !std::isfinite(point.z) || viewport.isEmpty()) {
    return false;
  }
  const QVector4D clip =
      viewProjection * QVector4D(point.x, point.y, point.z, 1.0F);
  // Clip in homogeneous space. A fixed minimum W would discard valid
  // close-ups and non-finite coordinates must never reach grid indexing.
  if (!std::isfinite(clip.x()) || !std::isfinite(clip.y()) ||
      !std::isfinite(clip.z()) || !std::isfinite(clip.w()) || clip.w() <= 0 ||
      std::abs(clip.x()) > clip.w() || std::abs(clip.y()) > clip.w() ||
      std::abs(clip.z()) > clip.w()) {
    return false;
  }
  const float normalizedX = clip.x() / clip.w();
  const float normalizedY = clip.y() / clip.w();
  projected.x = (normalizedX * 0.5F + 0.5F) * viewport.width();
  projected.y =
      (1.0F - (normalizedY * 0.5F + 0.5F)) * viewport.height();
  projected.depth = clip.z() / clip.w();
  projected.clipW = clip.w();
  return true;
}

qreal squaredDistanceToSegment(const QPointF &point, const QPointF &start,
                               const QPointF &end) {
  const QPointF segment = end - start;
  const qreal lengthSquared = QPointF::dotProduct(segment, segment);
  if (lengthSquared <= 1.0e-9) {
    const QPointF offset = point - start;
    return QPointF::dotProduct(offset, offset);
  }
  const qreal projection = std::clamp(
      QPointF::dotProduct(point - start, segment) / lengthSquared, 0.0, 1.0);
  const QPointF offset = point - (start + segment * projection);
  return QPointF::dotProduct(offset, offset);
}

bool isDeleted(const QBitArray &deleted, const qsizetype index) {
  return index < deleted.size() && deleted.testBit(index);
}

bool validBrush(const ScreenSelectionRequest &request) {
  return !request.path.isEmpty() && request.brushRadius > 0.0 &&
         std::isfinite(request.brushRadius * request.brushRadius) &&
         std::all_of(request.path.cbegin(), request.path.cend(), [](QPointF p) {
           return std::isfinite(p.x()) && std::isfinite(p.y());
         });
}

bool strokeContains(const QPointF &point, const ScreenSelectionRequest &request,
                    qsizetype first, qsizetype last) {
  const qreal radiusSquared = request.brushRadius * request.brushRadius;
  if (first == last) {
    const auto offset = point - request.path.at(first);
    return QPointF::dotProduct(offset, offset) <= radiusSquared;
  }
  for (qsizetype i = first; i < last; ++i) {
    if (squaredDistanceToSegment(point, request.path.at(i),
                                 request.path.at(i + 1)) <= radiusSquared)
      return true;
  }
  return false;
}

// A brush is the union of round-ended segments in logical pixels. Rasterizing
// with a fill would close open paths, and rounding a centre loses edge hits.
// Bound consecutive segments once so long strokes need no full scan per point.
class BrushStroke {
public:
  explicit BrushStroke(const ScreenSelectionRequest &request) : mRequest(request) {
    if (request.shape == ScreenSelectionShape::Brush && validBrush(request))
      build(0, request.path.size() - 1);
  }

  bool contains(const QPointF &point) const {
    for (qsizetype i = 0; i < mNodes.size();) {
      const auto &node = mNodes.at(i);
      if (point.x() < node.left || point.x() > node.right ||
          point.y() < node.top || point.y() > node.bottom) {
        i = node.after;
        continue;
      }
      ++i;
      if (i == node.after && strokeContains(point, mRequest, node.first, node.last))
        return true;
    }
    return false;
  }

private:
  struct Node {
    qreal left, top, right, bottom;
    qsizetype first, last, after;
  };

  QRectF build(qsizetype first, qsizetype last) {
    const auto index = mNodes.size();
    mNodes.append(Node{});
    QRectF bounds;
    if (last - first <= 2) {
      const auto r = mRequest.brushRadius;
      for (qsizetype i = first; i <= last; ++i) {
        const auto p = mRequest.path.at(i);
        bounds |= QRectF(p.x() - r, p.y() - r, 2 * r, 2 * r);
      }
    } else {
      const auto mid = first + (last - first) / 2;
      bounds = build(first, mid);
      bounds |= build(mid, last);
    }
    // Preorder layout: the next node is the first child, or 'after' for a leaf.
    mNodes[index] = {bounds.left(), bounds.top(), bounds.right(), bounds.bottom(),
                     first, last, mNodes.size()};
    return bounds;
  }

  const ScreenSelectionRequest &mRequest;
  QVector<Node> mNodes;
};
} // namespace

bool screenPointInsideSelection(const QPointF &point,
                                const ScreenSelectionRequest &request) {
  switch (request.shape) {
  case ScreenSelectionShape::Rectangle:
    return request.rectangle.normalized().contains(point);
  case ScreenSelectionShape::Lasso:
    return request.path.size() >= 3 &&
           request.path.boundingRect().contains(point) &&
           request.path.containsPoint(point, Qt::OddEvenFill);
  case ScreenSelectionShape::Brush:
    return validBrush(request) &&
           strokeContains(point, request, 0, request.path.size() - 1);
  }
  return false;
}

QVector<quint32> selectSourcePoints(
    const QVector<PointPosition> &positions, const QBitArray &deleted,
    const QMatrix4x4 &viewProjection, const QSize &viewport,
    const ScreenSelectionRequest &request) {
  QVector<quint32> matches;
  matches.reserve(std::min<qsizetype>(positions.size() / 10, 1'000'000));
  if (positions.isEmpty() || viewport.isEmpty()) {
    return matches;
  }
  const BrushStroke brush(request);

  int gridWidth = 0;
  int gridHeight = 0;
  QVector<CellDepth> depthGrid;
  if (request.visibleOnly) {
    const int maximumViewportDimension =
        std::max(viewport.width(), viewport.height());
    const float scale = std::min(
        1.0F, static_cast<float>(kMaximumDepthGridDimension) /
                  static_cast<float>(maximumViewportDimension));
    gridWidth = std::max(1, qRound(viewport.width() * scale));
    gridHeight = std::max(1, qRound(viewport.height() * scale));
    depthGrid.resize(qsizetype(gridWidth) * gridHeight);

    for (qsizetype index = 0; index < positions.size(); ++index) {
      if (isDeleted(deleted, index)) {
        continue;
      }
      ProjectedSourcePoint point;
      if (!projectSourcePoint(positions.at(index), viewProjection, viewport,
                              point)) {
        continue;
      }
      const int gridX = std::clamp(
          static_cast<int>(point.x / viewport.width() * gridWidth), 0,
          gridWidth - 1);
      const int gridY = std::clamp(
          static_cast<int>(point.y / viewport.height() * gridHeight), 0,
          gridHeight - 1);
      auto &nearest = depthGrid[gridY * gridWidth + gridX];
      nearest.depth = std::min(nearest.depth, point.depth);
      nearest.clipW = std::min(nearest.clipW, point.clipW);
    }
  }

  for (qsizetype index = 0; index < positions.size(); ++index) {
    if (isDeleted(deleted, index)) {
      continue;
    }
    ProjectedSourcePoint point;
    if (!projectSourcePoint(positions.at(index), viewProjection, viewport,
                            point)) {
      continue;
    }
    const bool insideSelection =
        request.shape == ScreenSelectionShape::Brush
            ? brush.contains(QPointF(point.x, point.y))
            : screenPointInsideSelection(QPointF(point.x, point.y), request);
    if (!insideSelection) {
      continue;
    }
    if (request.visibleOnly) {
      const int gridX = std::clamp(
          static_cast<int>(point.x / viewport.width() * gridWidth), 0,
          gridWidth - 1);
      const int gridY = std::clamp(
          static_cast<int>(point.y / viewport.height() * gridHeight), 0,
          gridHeight - 1);
      const auto &nearest = depthGrid.at(gridY * gridWidth + gridX);
      if (point.depth > nearest.depth + kVisibleDepthTolerance ||
          point.clipW > nearest.clipW * (1.0F + kRelativeEyeDepthTolerance)) {
        continue;
      }
    }
    matches.append(static_cast<quint32>(index));
  }
  return matches;
}

} // namespace gsw
