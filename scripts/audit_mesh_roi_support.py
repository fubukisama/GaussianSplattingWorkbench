# SPDX-License-Identifier: MIT
"""Finite-triangle ROI support / 复核有限三角面的最近点 / 有限三角形上の最近点を照合"""
from fractions import Fraction
import math
from pathlib import Path
import sys

if __name__ == "__main__":
    sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from scripts import audit_geometry_roi_support as replay


def exact(row):
    # Operate on the actual transformed binary64 operands, never decimal
    # approximations of them or an inferred pre-quantization surface.
    return tuple(Fraction(float(x)) for x in row)


def sub(x, y):
    return tuple(a-b for a, b in zip(x, y))


def dot(x, y):
    return sum(a*b for a, b in zip(x, y))


def squared(x, y):
    delta = sub(x, y)
    return dot(delta, delta)


class Triangle:
    def __init__(self, a, b, c):
        self.a = a
        self.u, self.v = sub(b, a), sub(c, a)
        self.uu, self.uv, self.vv = dot(self.u, self.u), dot(self.u, self.v), dot(self.v, self.v)
        self.det = self.uu*self.vv - self.uv**2
        self.edges = [(p, sub(q, p), squared(p, q)) for p, q in ((a, b), (b, c), (c, a))]
        longest2 = max(edge[2] for edge in self.edges)
        # Limit very small and thin triangles even if replay succeeded. The
        # independent projection is exact, the official distance uses doubles.
        replay.require(longest2 >= Fraction(1, 10**100) and self.det * 2**60 > longest2**2,
                       "triangle_precision_limit")

    def nearest(self, point):
        """Solve the Gram system exactly, then check all three bounded segments if needed."""
        delta = sub(point, self.a)
        du, dv = dot(delta, self.u), dot(delta, self.v)
        s = (du*self.vv - dv*self.uv) / self.det
        t = (dv*self.uu - du*self.uv) / self.det
        weights = (1-s-t, s, t)
        if min(weights) >= 0:
            location = tuple(a + s*u + t*v for a, u, v in zip(self.a, self.u, self.v))
            feature = ("face", "edge", "vertex")[weights.count(0)]
            return squared(location, point), location, feature
        best = None
        for start, vector, length2 in self.edges:
            k = min(1, max(0, dot(sub(point, start), vector) / length2))
            location = tuple(a + k*u for a, u in zip(start, vector))
            d2 = squared(location, point)
            if best is None or d2 < best[0]:
                best = d2, location, "edge" if 0 < k < 1 else "vertex"
        return best


def locate(engine, row, distance, faces, kernel, box, extent, cancelled):
    np = engine.np
    point = exact(row)
    choices = []
    for index, triangle in enumerate(faces):
        if index % 32 == 0:
            engine._poll(cancelled)
        choices.append(triangle.nearest(point))
    winner = min(range(len(choices)), key=lambda i: choices[i][0])
    minimum, nearest, feature = choices[winner]
    # Also require agreement with the full production kernel, including
    # faces a BVH run may have pruned. It supplies no support coordinates.
    actual = np.sqrt(engine._triangle_squared(row, kernel))
    if not math.isfinite(distance) or not np.isfinite(actual).all():
        return "unknown", "nonfinite", None
    best = math.sqrt(float(minimum))
    band = max(1e-140, 128*math.ulp(max(extent, max(map(abs, row)))))
    if abs(distance-best) > band or abs(distance-float(actual.min())) > band:
        return "unknown", "distance_disagreement", None
    if (any(i != winner and math.sqrt(float(choice[0])) <= best + 2*band
            for i, choice in enumerate(choices)) or
            np.count_nonzero(actual <= actual.min() + 2*band) > 1):
        return "tied_or_ambiguous", "multiple_faces", None
    if actual.argmin() != winner or abs(float(actual[winner])-best) > band:
        return "unknown", "face_disagreement", None
    # The smallest signed margin is negative if ANY axis is outside.
    # A different axis lying on a boundary cannot hide a clear exterior hit.
    margin = min(min(x-lo, hi-x) for x, lo, hi in zip(nearest, *box))
    if abs(margin) <= Fraction(band):
        return "tied_or_ambiguous", "on_or_near_boundary", feature
    return ("inside_only" if margin > 0 else "outside_only"), "resolved", feature


def classify(engine, query, target, archived, box, threshold, cancelled):
    np = engine.np
    hits = np.isfinite(archived) & (archived <= threshold)
    base = dict(query_count=len(query), threshold_hit_count=int(hits.sum()),
                threshold_hit_by_archive_row=hits.tolist())
    if target["kind"] != "mesh":
        return dict(base, status="point_target_not_audited")
    kernel = target["points"][target["faces"]]
    extent = float(np.max(np.abs(kernel)))
    replay.require(extent <= 1e60 and (not len(query) or np.max(np.abs(query)) <= 1e60),
                   "coordinate_precision_limit")
    faces = []
    for i, vertices in enumerate(kernel):
        if i % 32 == 0:
            engine._poll(cancelled)
        faces.append(Triangle(*map(exact, vertices)))
    bounds = tuple(map(exact, box))
    support, within = (dict.fromkeys(replay.CLASSES, 0) for _ in range(2))
    labels, reasons, features = [], [], []
    for row, distance, hit in zip(query, archived, hits):
        label, reason, feature = locate(engine, row, distance, faces, kernel, bounds, extent, cancelled)
        labels.append(label)
        reasons.append(reason)
        features.append(feature)
        support[label] += 1
        if hit:
            within[label] += 1
    return dict(base, status="mesh_target_audited", triangle_count=len(faces), pairs=len(faces)*len(query),
                support=support, within_threshold=within, by_archive_row=labels,
                reason_by_archive_row=reasons, feature_by_archive_row=features)


def audit(args):
    return replay._replay(args, mesh_classifier=classify)


if __name__ == "__main__":
    sys.exit(replay._cli(audit, __doc__))
