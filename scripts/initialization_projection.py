"""Opt-in read-only diagnostic. Never used for preparation, replay or training."""
import hashlib
from pathlib import Path

import numpy as np

from native.backend import initialization as init
from native.worker import canonical_training as camera


# Restrict this independent numerical implementation to the reviewed reference.
# These are compatibility checks on shipped code, not plan/checkpoint overrides.
_REFERENCES = (
    (init, "cee516a52f77e1cfb736b70e03404b04c7aea7572554780de8c05b7681b0fa8f"),
    (camera, "7cf35c7eb65c48ce889b5070ffdae7b4866b9f46c8a589e48e7d295403ff9ae9"),
)


def _require(ok):
    if not ok:
        raise init.InitializationError("initialization_reference_mismatch")


def _project(train, points, norm, resolution, cancelled):
    local64 = camera.transform_points(norm, points)
    if not np.isfinite(local64).all() or np.any(np.abs(local64) > np.finfo(np.float32).max):
        raise init.InitializationError("initialization_invalid_request")
    xyz = local64.T.astype(np.float32, order="C")
    del local64
    rotation = np.asarray(norm["R"], dtype=np.float64)
    local = np.empty((len(points), 3), dtype=np.float32)
    rows, witnesses = [], []
    union = np.zeros(len(points), dtype=bool)
    for view in train:
        init._cancel(cancelled)
        pose = np.asarray(view["c2w_opencv"], dtype=np.float64).copy()
        pose[:3, 3] = camera.transform_points(norm, [pose[:3, 3]])[0]
        pose[:3, :3] = rotation @ pose[:3, :3]
        w2c = np.linalg.inv(pose).astype(np.float32)
        # Same ordered float32 operations as _coverage. No dot product or FMA.
        for axis in range(3):
            products = xyz * w2c[axis, :3, None]
            local[:, axis] = ((products[0] + products[1]) + products[2]) + w2c[axis, 3]
        _require(np.isfinite(local).all())
        # The three depth products from the final axis define the uncertainty.
        margin = (8. * np.finfo(np.float32).eps) * (
            np.abs(products).sum(axis=0, dtype=np.float64) + abs(float(w2c[2, 3])))
        del products
        z = local[:, 2]
        boundary = np.abs(z.astype(np.float64) - float(np.float32(.2))) <= margin
        safe = (z > np.float32(.2)) & ~boundary
        original = (view["width"], view["height"])
        size = camera._training_size(*original, resolution)
        k = np.asarray(camera.resized_intrinsics(view["K"], original, size))
        idx = np.flatnonzero(safe)
        # Float32 division *before* double precision intrinsics.
        xy = (local[idx, :2] / local[idx, 2:3]).astype(np.float64)
        xy *= [k[0, 0], k[1, 1]]
        xy += [k[0, 2], k[1, 2]]
        _require(np.isfinite(xy).all())
        inside = np.zeros_like(safe)
        inside[idx] = ((xy[:, 0] >= 0) & (xy[:, 0] < size[0])
                       & (xy[:, 1] >= 0) & (xy[:, 1] < size[1]))
        del xy, idx
        union |= inside
        rows.append({"view_id": view["view_id"], "split": "train", "initial_points": len(points),
                     "positive_depth": int((z > 0).sum()), "forward_past_backend_near": int(safe.sum()),
                     "inside_image": int(inside.sum()), "near_boundary_uncertain": int(boundary.sum()),
                     "ratios": {"forward": float(safe.mean()), "inside_image": float(inside.mean())},
                     "minimum_view_z": float(z.min()), "maximum_view_z": float(z.max())})
        witnesses.append(int(inside.argmax()) if inside.any() else None)
    return rows, witnesses, int(union.sum())


def _confirm(train, points, norm, resolution, cancelled, rows, witnesses, union):
    # Check the first view and EVERY rejection on the full original point set.
    # For every other pass, require the stock projector to independently place
    # an actual source point in that same image under the same normalization.
    full, expected = [], []
    for view, row, index in zip(train, rows, witnesses, strict=True):
        init._cancel(cancelled)
        _require(row["view_id"] == view["view_id"] and row["initial_points"] == len(points)
                 and len(points) >= row["positive_depth"] >= row["forward_past_backend_near"]
                 >= row["inside_image"] >= 0 and (index is None) == (row["inside_image"] == 0))
        if not full or index is None:
            full.append(view)
            expected.append(row)
            continue
        _require(0 <= index < len(points))
        one = init.check_initialization_visibility(
            {"views": [view]}, points[index:index + 1], norm, resolution, cancelled)
        _require(len(one["per_view"]) == 1 and one["per_view"][0]["view_id"] == view["view_id"]
                 and one["per_view"][0]["inside_image"] == 1 and one["any_training_view"] == 1)
    _require(full)
    ref = init.check_initialization_visibility({"views": full}, points, norm, resolution, cancelled)
    _require(ref["per_view"] == expected and ref["any_training_view"] == rows[0]["inside_image"])
    counts = [r["inside_image"] for r in rows]
    _require(max(counts) <= union <= min(len(points), sum(counts)))
    return {"full_reference_views": len(full), "witness_reference_views": len(rows) - len(full)}


def inspect_diagnostic(data, root, request, cancelled):
    """Return only the fields the standalone diagnostic needs. No publication."""
    init._cancel(cancelled)
    for module, expected in _REFERENCES:
        source = Path(module.__file__).read_bytes().replace(b"\r\n", b"\n")
        _require(hashlib.sha256(source).hexdigest() == expected)
    request = init._request(data, request)
    recipe = request["initialization"]
    if recipe["kind"] == "random" and recipe.get("bounds") is None:
        return init.inspect_initialization(data, root, request, cancelled)
    clip = init._kernel_contract(request["backend"])
    _require(clip["minimum_positive_view_z"] == .2)
    train = [v for v in data["views"] if v["split"] == "train"]
    _require(train)
    with np.errstate(over="raise", invalid="raise", divide="raise"):
        points, colors, resolved = init.resolve_initialization_points(
            dict(data, initialization=recipe), root, cancelled)
        del colors  # already included in the authoritative point digest
        corners = np.asarray(resolved["bounds_corners"], dtype=np.float64)
        configured = data["transforms"]["canonical_to_training"]
        norm = camera.training_normalization(train, points=np.concatenate((points, corners)),
            explicit=configured if configured.get("mode") == "explicit" else None)
        norm["applied"] = True
        _require(np.isfinite(camera.transform_points(norm, corners)).all())
        init._cancel(cancelled)
        rows, witnesses, union = _project(train, points, norm, request["resolution"], cancelled)
        checks = _confirm(train, points, norm, request["resolution"], cancelled, rows, witnesses, union)
    errors = []
    if any(r["forward_past_backend_near"] == 0 for r in rows):
        errors.append("initialization_backend_near_excludes_all_points")
    if any(r["forward_past_backend_near"] and not r["inside_image"] for r in rows):
        errors.append("initialization_no_points_inside_training_image")
    return {"status": "invalid" if errors else "geometry_pass_only", "errors": errors,
            "coverage": {"per_view": rows, "any_training_view": union}, "fast_diagnostic": checks,
            "clipping": clip, "point_count": len(points), "point_sha256": resolved["point_sha256"],
            "initialization": resolved["initialization"], "frames": {"training_unit": "numerical_training_units"},
            "transforms": {"canonical_to_training": norm}}
