"""Explicit, offline preparation of locked OpenCV Brown4 cameras.

No discovery, training, calibration, auto crop or change to existing readers.
Only a fully covered export can contain a generic camera_dataset.json.
"""
from decimal import Decimal
import hashlib
import io
import json
import math
import os
from pathlib import Path
import re
import stat

import numpy as np
from PIL import Image

from native.backend import camera_dataset as cameras
from native.backend.atomic_file import atomic_sibling_directory
from native.backend.camera_admission import _is_reparse, admit_locked_dataset
from native.backend.path_budget import require_legacy_windows_paths


INPUT = "gsw.opencv_brown4/1"
OUTPUT = "gsw.undistortion/1"
CALIBRATION = "calibration.json"
RECORD = "undistortion.json"
POLICIES = ("keep-k", "explicit-k")
_MAX_BYTES = 128 * 1024 * 1024
_COEFFS = ("k1", "k2", "p1", "p2")
_SAMPLING = {"map": "opencv_brown4_destination_to_source_float64_v1",
             "filter": "bilinear_rgb8_encoded_half_up", "output": "png",
             "resolution": "unchanged", "invalid_rgb": [0, 0, 0],
             "validity": "L8_255_iff_all_nonzero_taps_inside_source_else_0"}


def _require(ok, code, detail=""):
    if not ok:
        raise cameras.CameraDatasetError(code, str(detail))


def _poll(cancelled):
    _require(not (cancelled and cancelled()), "camera_import_cancelled")


def _fields(obj, keys):
    _require(isinstance(obj, dict), "undistort_object_required")
    _require(set(obj) == set(keys), "undistort_fields", sorted(set(obj) ^ set(keys)))


def _regular(path):
    _require(path.is_absolute() and ".." not in path.parts
             and not any(_is_reparse(p) for p in (path, *path.parents))
             and stat.S_ISREG(path.lstat().st_mode), "undistort_unsafe_file", path)
    return path


def _input(root, relative):
    _require(isinstance(relative, str) and bool(relative)
             and all(part and part not in (".", "..") and not part.endswith((" ", "."))
                     and not re.search(r'[\\:\x00-\x1f<>|"?*]', part)
                     and not re.match(r'(?i)^(CON|AUX|NUL|PRN|COM[1-9¹²³]|LPT[1-9¹²³])(\.|$)', part)
                     for part in relative.split("/")), "camera_invalid_image_path", relative)
    return _regular(root / relative)


def _sha(data):
    return hashlib.sha256(data).hexdigest()


def _json_bytes(obj):
    return json.dumps(obj, sort_keys=True, allow_nan=False, separators=(",", ":")).encode("utf-8")


def _read(path, limit):
    with _regular(path).open("rb") as stream:
        data = stream.read(limit + 1)
    _require(0 < len(data) <= limit, "undistort_invalid_file_size", path.name)
    return data


def _k(matrix, convention, width, height):
    k = cameras._intrinsics(matrix)
    _require(k[0][1] == k[1][0] == 0 and k[2] == [0, 0, 1], "camera_invalid_intrinsics")
    delta = .5 if convention == "pixel_border" else 0.
    fx, fy, cx, cy = k[0][0], k[1][1], k[0][2] - delta, k[1][2] - delta
    _require(1 <= fx <= 1e7 and 1 <= fy <= 1e7
             and 0 <= cx <= width - 1 and 0 <= cy <= height - 1, "camera_invalid_intrinsics")
    return fx, fy, cx, cy


def _check_domain(k, w, h, coeffs):
    # Bound the symmetric distortion Jacobian over a disk containing all
    # normalized pixel centers. The tangential part has norm <= 6 |p| r.
    fx, fy, cx, cy = k
    radius = math.hypot(max(cx, w - 1 - cx) / fx, max(cy, h - 1 - cy) / fy)
    k1, k2, p1, p2 = coeffs
    _require(radius <= 3 and max(abs(k1), abs(k2)) <= 1
             and max(abs(p1), abs(p2)) <= .1, "undistort_unsupported_domain")
    t = radius ** 2
    margin = 6 * math.hypot(p1, p2) * radius
    # Radial and transverse eigenvalues, extremized on [0, radius²].
    for a, b in ((3 * k1, 5 * k2), (k1, k2)):
        values = [1., 1 + t * (a + b * t)]
        if b and 0 < -a / (2 * b) < t:
            values.append(1 - a * a / (4 * b))
        _require(min(values) - margin > .05 and max(values) + margin <= 4.,
                 "undistort_unsupported_domain")


def _parameters(view):
    w, h = view["width"], view["height"]
    convention = view["pixel_coordinates"]
    old = _k(view["K"], convention, w, h)
    new = _k(view.get("output_K", view["K"]), convention, w, h)
    _fields(view["distortion"], _COEFFS)
    d = tuple(cameras._number(view["distortion"][key], key) for key in _COEFFS)
    _check_domain(old, w, h, d)
    _check_domain(new, w, h, d)
    return old, new, d


def _json_number(token):
    # Reject underflow (especially nonzero skew parsed as zero) and integer
    # coordinates that cannot be carried losslessly through binary64.
    if token.lstrip("-").isdigit():
        number = int(token)
        _require(abs(number) <= 2**53, "camera_numeric_range_exceeded")
        return number
    number = float(token)
    _require(math.isfinite(number) and (number != 0 or not Decimal(token)),
             "camera_numeric_range_exceeded")
    return number


def _unique(pairs):
    result = {}
    for key, value in pairs:
        _require(key not in result, "camera_duplicate_json_key", key)
        result[key] = value
    return result


def _request(path, policy):
    _require(policy in POLICIES, "undistort_policy_required")
    raw = _read(path, 16 * 1024 * 1024)
    obj = json.loads(raw.decode("utf-8-sig"), object_pairs_hook=_unique,
                     parse_int=_json_number, parse_float=_json_number, parse_constant=_json_number)
    _fields(obj, ("schema", "pose_policy", "world_frame", "source_unit", "views"))
    _require(obj["schema"] == INPUT and obj["pose_policy"] == "locked"
             and obj["world_frame"] == "local_right_handed"
             and obj["source_unit"] in ("unknown", "m", "cm", "mm"), "undistort_source_contract")
    views = obj["views"]
    _require(isinstance(views, list) and 1 <= len(views) <= 10000, "undistort_view_count")
    keys = {"view_id", "split", "image_path", "width", "height", "pixel_coordinates",
            "K", "projection_model", "distortion", "c2w_opencv"}
    if policy == "explicit-k":
        keys.add("output_K")
    ids = set()
    for v in views:
        _fields(v, keys)
        ident = v["view_id"]
        _require(isinstance(ident, str) and ident.strip() and len(ident) <= 256
                 and min(map(ord, ident)) >= 32 and ident not in ids, "camera_invalid_view_id")
        ids.add(ident)
        _require(v["projection_model"] == "OPENCV", "camera_unsupported_projection", ident)
        _require(v["split"] in ("train", "val", "test"), "camera_invalid_split", ident)
        _require(v["pixel_coordinates"] in ("opencv_integer", "pixel_border"),
                 "camera_unsupported_pixel_coordinates", ident)
        w, h = v["width"], v["height"]
        _require(all(type(n) is int and 2 <= n <= 16384 for n in (w, h))
                 and w * h <= 32000000, "undistort_dimensions", ident)
        _parameters(v)
        pose = cameras._pose(v["c2w_opencv"], ident)
        _require(pose[3] == [0., 0., 0., 1.], "camera_invalid_pose", ident)
    _require(any(v["split"] == "train" for v in views), "camera_no_training_views")
    return raw, obj


def _coordinates(u, v, old, new, coeffs):
    """Destination center to distorted source center, OpenCV integer frame."""
    fx, fy, cx, cy = old
    fx2, fy2, cx2, cy2 = new
    k1, k2, p1, p2 = coeffs
    x, y = (u - cx2) / fx2, (v - cy2) / fy2
    r2 = x*x + y*y
    delta = r2 * (k1 + k2*r2)
    dx = x*delta + 2*p1*x*y + p2*(r2 + 2*x*x)
    dy = y*delta + p1*(r2 + 2*y*y) + 2*p2*x*y
    # Express the mapping as an offset so exact identity retains both edges.
    return (u + (cx - cx2) + (fx - fx2)*x + fx*dx,
            v + (cy - cy2) + (fy - fy2)*y + fy*dy)


def _blocks(view, cancelled):
    w, h = view["width"], view["height"]
    params = _parameters(view)
    u = np.arange(w, dtype=np.float64)[None, :]
    step = max(1, 65536 // w)
    for start in range(0, h, step):
        _poll(cancelled)
        rows = slice(start, min(h, start + step))
        v = np.arange(rows.start, rows.stop, dtype=np.float64)[:, None]
        x, y = _coordinates(u, v, *params)
        valid = (x >= 0) & (x <= w - 1) & (y >= 0) & (y <= h - 1)
        yield rows, x, y, valid


def _resample(rgb, view, cancelled):
    out = np.zeros_like(rgb)
    mask = np.zeros(rgb.shape[:2], dtype=np.uint8)
    for rows, sx, sy, valid in _blocks(view, cancelled):
        x, y = sx[valid], sy[valid]
        ix, iy = x.astype(np.intp), y.astype(np.intp)
        # At an exact last pixel center the out-of-range tap has zero weight.
        jx, jy = np.minimum(ix + 1, rgb.shape[1] - 1), np.minimum(iy + 1, rgb.shape[0] - 1)
        a, b = (x - ix)[:, None], (y - iy)[:, None]
        top = (1 - a)*rgb[iy, ix] + a*rgb[iy, jx]
        bottom = (1 - a)*rgb[jy, ix] + a*rgb[jy, jx]
        out[rows][valid] = np.floor((1 - b)*top + b*bottom + .5).astype(np.uint8)
        mask[rows][valid] = 255
    _require(mask.any(), "undistort_no_coverage", view["view_id"])
    return out, mask


def _decode(raw, view, mode="RGB", source=False):
    with Image.open(io.BytesIO(raw), formats=("PNG", "JPEG") if source else ("PNG",)) as im:
        _require(im.size == (view["width"], view["height"]), "camera_image_dimensions_mismatch")
        _require(im.mode == mode and getattr(im, "n_frames", 1) == 1
                 and im.getexif().get(274, 1) == 1 and "transparency" not in im.info
                 and not im.info.get("icc_profile")
                 and (im.format != "PNG" or raw[24] == 8), "undistort_image_encoding")
        return np.asarray(im)


def _save_png(path, array):
    with path.open("xb") as stream:
        Image.fromarray(array).save(stream, format="PNG", compress_level=3)
        stream.flush()
        os.fsync(stream.fileno())


def _names(index):
    name = "v%08d.png" % index
    return "rectified/" + name, "validity/" + name


def _row(view, index, source_sha, digest, mask_digest, valid):
    image, mask = _names(index)
    pixels = view["width"] * view["height"]
    result = {key: view[key] for key in ("view_id", "split", "width", "height",
                                         "pixel_coordinates", "c2w_opencv")}
    result.update(projection_model="PINHOLE", distortion=[], undistorted=True,
                  K=view.get("output_K", view["K"]), image_path=image, sha256=digest)
    return {"source": dict(view, sha256=source_sha), "output": result,
            "mask": {"path": mask, "sha256": mask_digest},
            "valid_pixels": valid, "invalid_pixels": pixels - valid}


def _record(raw, request, rows, policy):
    restricted = any(row["invalid_pixels"] for row in rows)
    record = {"schema": OUTPUT, "pose_policy": "locked", "policy": policy,
              "world_frame": request["world_frame"], "crs": None, "source_unit": request["source_unit"],
              "calibration": {"path": CALIBRATION, "sha256": _sha(raw)},
              "sampling": _SAMPLING, "views": rows,
              "scope": "masked_export_only" if restricted else "locked_import"}
    return dict(record, version=_sha(_json_bytes(record)))


def _canonical(root, record, cancelled):
    unit = record["source_unit"]
    scale = {"status": "arbitrary", "source_unit": "unknown", "meters_per_unit": None}
    if unit != "unknown":
        scale = {"status": "source_declared", "source_unit": unit,
                 "evidence": [{"kind": "user_declaration", "source": CALIBRATION}]}
    # The unmodified worker archives source.files separately on generic import.
    files = [record["calibration"], {"path": RECORD, "sha256": cameras._hash(root / RECORD, cancelled)}]
    files.extend(row["mask"] for row in record["views"])
    dataset = {"schema": cameras.SCHEMA, "pose_policy": "locked", "scale": scale,
               "source": {"kind": "manual", "adapter": "generic_json", "world_axes": "local_right_handed",
                          "files": files, "crs": None, "preparation": OUTPUT},
               "data_version": record["version"], "views": [row["output"] for row in record["views"]]}
    result = cameras.validate_camera_dataset(dataset, root, cancelled=cancelled)
    _require(not any(w["code"] == "camera_cross_split_duplicate_content" for w in result["warnings"]),
             "camera_cross_split_duplicate_content")
    return result


def _guard_split(seen, digest, view):
    _require(seen.setdefault(digest, view["split"]) == view["split"],
             "camera_cross_split_duplicate_content", view["view_id"])


def _check_result(root, request, record, cancelled):
    # Read the actual bytes again. Never take a mask path or image path from
    # the report as authority. Require the exact analytic coverage predicate.
    _require(len(record["views"]) == len(request["views"]), "undistort_record_mismatch")
    seen = {}
    for i, view in enumerate(request["views"]):
        _poll(cancelled)
        row = record["views"][i]
        source_sha = row["source"]["sha256"]
        _require(re.fullmatch("[0-9a-f]{64}", source_sha), "undistort_hash_mismatch")
        _guard_split(seen, source_sha, view)
        image_name, mask_name = _names(i)
        raw_mask = _read(root / mask_name, _MAX_BYTES)
        mask = _decode(raw_mask, view, "L")
        raw_image = _read(root / image_name, _MAX_BYTES)
        rgb = _decode(raw_image, view)
        count = int(np.count_nonzero(mask))
        expected = _row(view, i, source_sha, _sha(raw_image), _sha(raw_mask), count)
        _require(count and _json_bytes(expected) == _json_bytes(row), "undistort_record_mismatch")
        for rows, _, _, valid in _blocks(view, cancelled):
            _require(np.array_equal(mask[rows], valid * np.uint8(255))
                     and not rgb[rows][~valid].any(), "undistort_invalid_mask")
        del mask, rgb, raw_mask, raw_image
    return _canonical(root, record, cancelled)


def _reopen(root, version, cancelled, publish=False):
    _poll(cancelled)
    record = cameras._read_json(_regular(root / RECORD))
    policy = record["policy"]
    raw, request = _request(root / CALIBRATION, policy)
    rebuilt = _record(raw, request, record["views"], policy)
    _require(version == rebuilt["version"] and _json_bytes(rebuilt) == _json_bytes(record),
             "undistort_version_mismatch")
    dataset = _check_result(root, request, record, cancelled)
    manifest = root / cameras.MANIFEST_NAME
    identity = None
    if record["scope"] == "locked_import":
        if publish:
            cameras.write_camera_dataset(dataset, manifest)
        _regular(manifest)
        identity = dataset["data_identity"]
        admit_locked_dataset(root, expected_identity=identity, run_colmap=False)
    else:
        _require(not os.path.lexists(manifest), "undistort_masked_manifest_forbidden")
    _poll(cancelled)
    return {"success": True, "scope": record["scope"], "version": version, "data_identity": identity,
            "splits": dataset["splits"], "invalid_pixels": sum(r["invalid_pixels"] for r in record["views"])}


def verify(directory, expected_version, cancelled=None):
    """Read back an export against a separately retained version receipt."""
    return _reopen(Path(directory).absolute(), expected_version, cancelled)


def _destination(path, source_root):
    path = Path(path).absolute()
    _require(path.name and not path.name.endswith((" ", ".")) and ":" not in path.name
             and ".." not in path.parts and path.parent.is_dir()
             and not any(_is_reparse(p) for p in path.parents), "undistort_unsafe_destination")
    target = path.parent.resolve(strict=True) / path.name
    _require(source_root not in target.parents and not os.path.lexists(target),
             "undistort_destination_not_fresh")
    return target


def _selection(source, raw, target, policy, photo_root):
    root = Path(photo_root).absolute()
    _require(root.is_dir() and not any(_is_reparse(p) for p in (root, *root.parents))
             and root.resolve(strict=True) == source.parent.resolve(strict=True),
             "undistort_photo_root_mismatch")
    return _sha(_json_bytes([str(source), _sha(raw), str(target), policy]))


def inspect_inputs(source, destination, policy, photo_root, cancelled=None):
    """Read-only inspection. Use the same mapper, source checks and pixel convention."""
    _poll(cancelled)
    source = _regular(Path(source).absolute())
    root = source.parent.resolve(strict=True)
    target = _destination(destination, root)
    raw, request = _request(source, policy)
    selection = _selection(source, raw, target, policy, photo_root)
    rows, digests, seen, identities = [], [], {}, set()
    for view in request["views"]:
        _poll(cancelled)
        data, digest = _source_bytes(root, view, seen, identities)
        _decode(data, view, source=True)
        del data
        digests.append(digest)
        valid = sum(int(np.count_nonzero(block)) for _, _, _, block in _blocks(view, cancelled))
        _require(valid, "undistort_no_coverage", view["view_id"])
        k = view.get("output_K", view["K"])
        rows.append([view["view_id"], view["split"], view["image_path"], view["width"], view["height"],
                     view["pixel_coordinates"], k[0][0], k[1][1], k[0][2], k[1][2], valid])
    return {"success": True, "scope": "inspection", "views": rows, "source_unit": request["source_unit"],
            "plan": selection + _sha(_json_bytes(digests))}


def _source_bytes(root, view, seen, identities):
    path = _input(root, view["image_path"])
    info = path.stat()
    _require((info.st_dev, info.st_ino) not in identities, "camera_duplicate_view")
    identities.add((info.st_dev, info.st_ino))
    data = _read(path, _MAX_BYTES)
    digest = _sha(data)
    _guard_split(seen, digest, view)
    return data, digest


def prepare(source, destination, policy, cancelled=None, *, photo_root=None, expected_plan=None):
    """Create a new sibling-staged export without editing any source asset."""
    _poll(cancelled)
    source = _regular(Path(source).absolute())
    root = source.parent.resolve(strict=True)
    target = _destination(destination, root)
    raw, request = _request(source, policy)
    if expected_plan is not None or photo_root is not None:
        _require(isinstance(expected_plan, str) and re.fullmatch("[0-9a-f]{128}", expected_plan)
                 and photo_root is not None, "undistort_plan_required")
        _require(expected_plan[:64] == _selection(source, raw, target, policy, photo_root),
                 "undistort_selection_changed")
    require_legacy_windows_paths(files=[target / name for name in
                                        (CALIBRATION, RECORD, cameras.MANIFEST_NAME, *_names(0))])
    rows, seen, identities = [], {}, set()
    with atomic_sibling_directory(target) as stage:
        for directory in ("rectified", "validity"):
            (stage / directory).mkdir()
        with (stage / CALIBRATION).open("xb") as stream:
            stream.write(raw)
            stream.flush()
            os.fsync(stream.fileno())
        for index, view in enumerate(request["views"]):
            _poll(cancelled)
            data, digest = _source_bytes(root, view, seen, identities)
            rgb = _decode(data, view, source=True)
            del data
            image, mask = _resample(rgb, view, cancelled)
            del rgb
            image_name, mask_name = _names(index)
            _poll(cancelled)
            _save_png(stage / image_name, image)
            _save_png(stage / mask_name, mask)
            rows.append(_row(view, index, digest, cameras._hash(stage / image_name, cancelled),
                             cameras._hash(stage / mask_name, cancelled), int(np.count_nonzero(mask))))
            del image, mask

        if expected_plan is not None:
            _require(expected_plan[64:] == _sha(_json_bytes([r["source"]["sha256"] for r in rows])),
                     "undistort_selection_changed")
        record = _record(raw, request, rows, policy)
        cameras.write_camera_dataset(record, stage / RECORD)
        result = _reopen(stage, record["version"], cancelled, publish=True)
        # Bind conversion to actual source bytes, including the calibration.
        for row in rows:
            original = row["source"]
            path = _input(root, original["image_path"])
            _require(cameras._hash(path, cancelled) == original["sha256"], "camera_image_hash_mismatch")
        _require(cameras._hash(_regular(source), cancelled) == _sha(raw), "undistort_calibration_changed")
        _poll(cancelled)
        _require(_destination(destination, root) == target, "undistort_unsafe_destination")
        os.rename(stage, target)
    return result
