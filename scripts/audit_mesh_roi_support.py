# SPDX-License-Identifier: MIT
"""Finite-triangle ROI support / 复核有限三角面的最近点 / 有限三角形上の最近点を照合"""
from fractions import Fraction
from functools import partial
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


class ProjectionBudget:
    """One shared allowance for both directions, including every seed."""
    def __init__(self):
        self.used = 0

    def project(self, face, point):
        replay.require(self.used < replay.MAX_MESH_PAIRS, "mesh_projection_limit")
        self.used += 1
        return face.nearest(point)


def retained(np, boxes, point, seed_squared, band):
    """Keep every possible winner and tie under both RC161 distance comparisons."""
    lo, hi = boxes
    fallback = range(len(lo))
    # A seed on any actual triangle upper-bounds the exact global minimum.
    # Also bound RC161's rounded sqrt(float(d2)) + 2*band test explicitly.
    cutoff = math.sqrt(float(seed_squared)) + 2*band
    radius = Fraction(cutoff) + Fraction(band)
    inner = radius - 2*Fraction(band)
    if (inner < 0 or inner*inner < seed_squared or math.sqrt(float(radius*radius)) <= cutoff):
        return fallback
    lower, upper = [], []
    for x in point:
        a, b = x-radius, x+radius
        left = math.nextafter(float(a), -math.inf)
        right = math.nextafter(float(b), math.inf)
        if Fraction(left) > a or Fraction(right) < b:
            return fallback
        lower.append(left)
        upper.append(right)
    # Bounds are original binary64 extrema. Strict separation on one axis
    # proves distance > radius for the entire finite triangle. Keep contact.
    return np.flatnonzero(np.all((lo <= upper) & (hi >= lower), axis=1))


def locate(engine, row, distance, faces, kernel, box, extent, cancelled, *, budget=None, boxes=None):
    np = engine.np
    point = exact(row)
    band = max(1e-140, 128*math.ulp(max(extent, max(map(abs, row)))))
    if budget is None:
        choices = []
        for index, triangle in enumerate(faces):
            if index % 32 == 0:
                engine._poll(cancelled)
            choices.append(triangle.nearest(point))
        winner = min(range(len(choices)), key=lambda i: choices[i][0])
        rows = enumerate(choices)
        actual = np.sqrt(engine._triangle_squared(row, kernel))
    else:
        # Evaluate ALL faces, including ones the production BVH skipped.
        # The floating winner is just a starting point for exact projection.
        engine._poll(cancelled)
        actual = np.sqrt(engine._triangle_squared(row, kernel))
        seed = int(actual.argmin())
        seed_choice = budget.project(faces[seed], point)
        indices = retained(np, boxes, point, seed_choice[0], band)
        replay.require(budget.used + len(indices)-1 <= replay.MAX_MESH_PAIRS, "mesh_projection_limit")
        choices = {}
        for slot, i in enumerate(indices):
            if slot % 32 == 0:
                engine._poll(cancelled)
            choices[i] = seed_choice if i == seed else budget.project(faces[i], point)
        replay.require(seed in choices, "mesh_box_inconsistent")
        # Ascending original indices preserve even the exhaustive first-minimum order.
        winner = min(choices, key=lambda i: choices[i][0])
        rows = choices.items()
    minimum, nearest, feature = choices[winner]
    if not math.isfinite(distance) or not np.isfinite(actual).all():
        return "unknown", "nonfinite", None
    best = math.sqrt(float(minimum))
    if abs(distance-best) > band or abs(distance-float(actual.min())) > band:
        return "unknown", "distance_disagreement", None
    if (any(i != winner and math.sqrt(float(choice[0])) <= best + 2*band
            for i, choice in rows) or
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


def classify(engine, query, target, archived, box, threshold, cancelled, *, budget=None):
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
    boxes = (kernel.min(axis=1), kernel.max(axis=1)) if budget is not None else None
    support, within = (dict.fromkeys(replay.CLASSES, 0) for _ in range(2))
    labels, reasons, features = [], [], []
    for row, distance, hit in zip(query, archived, hits):
        label, reason, feature = locate(engine, row, distance, faces, kernel, bounds, extent, cancelled,
                                        budget=budget, boxes=boxes)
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
    if not getattr(args, "certify_boxes", False):
        return replay._replay(args, mesh_classifier=classify)
    budget = ProjectionBudget()
    result = replay._replay(args, mesh_classifier=partial(classify, budget=budget), certified=True)
    pairs = sum(d.get("pairs", 0) for d in result["directions"].values())
    result["box_work"] = dict(full_pairs=pairs, exact_projections=budget.used,
                              excluded_projections=pairs-budget.used)
    return result


if __name__ == "__main__":
    sys.exit(replay._cli(audit, __doc__, mesh=True))
