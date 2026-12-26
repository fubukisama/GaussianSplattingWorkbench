# SPDX-FileCopyrightText: 2026 Gaussian Scene Workbench Contributors
# SPDX-License-Identifier: MIT
"""Bounded CPU image-pair measurements; never render, train, resize or register.

Inputs are encoded RGB8 samples, normalized by 255 without a color transform.
PSNR uses pooled valid-channel MSE. SSIM uses an 11x11 Gaussian (sigma 1.5),
valid convolution, population covariance, RGB channel mean and only windows
whose entire mask is valid. These are not training-loss SSIM boundary semantics.
"""
from copy import deepcopy
import hashlib
import json
import math
import os
from pathlib import Path


MAX_REPORT_BYTES = 16 * 1024 * 1024
MAX_IMAGE_PIXELS = 64 * 1024 * 1024
MAX_FILE_BYTES = 512 * 1024 * 1024
TILE_WIDTH, TILE_HEIGHT = 256, 64
PROTOCOL = {"version": 1, "input": "encoded_rgb8_div_255_float64", "color_transform": "none",
            "icc_conversion": "none", "colorimetry": "not_assumed_from_code_values",
            "resize": "none", "registration": "none", "crop": "none", "exif_orientation": "identity_only",
            "mask": "L8_nonzero_valid_same_shape", "psnr": "pooled_valid_channel_mse_peak_1",
            "ssim": "gaussian_11_sigma_1.5_valid_population_rgb_mean_all_valid_mask_windows",
            "ssim_constants": [0.0001, 0.0009], "ssim_numerical_bounds": [-1, 1],
            "ssim_fp64_roundoff_tolerance": 1e-9,
            "input_binding": "hash_and_decode_same_owned_byte_snapshot",
            "ssim_aggregation": "valid_window_weighted_mean", "failed_views": "fail_entire_measurement"}


def _json_bytes(value):
    return json.dumps(value, sort_keys=True, separators=(",", ":"), ensure_ascii=True,
                      allow_nan=False).encode("utf-8")


def _identity(value):
    return "sha256:" + hashlib.sha256(_json_bytes(value)).hexdigest()


def _hash(path, cancelled=None, copy_to=None):
    digest = hashlib.sha256()
    copied = 0
    with path.open("rb") as handle:
        while True:
            _check_cancel(cancelled)
            block = handle.read(min(1024 * 1024, MAX_FILE_BYTES - copied + 1))
            if not block:
                break
            copied += len(block)
            if copied > MAX_FILE_BYTES:
                raise ValueError("Measurement input exceeds the bounded read/copy byte budget")
            if copy_to is not None and copy_to.write(block) != len(block):
                raise OSError("Incomplete owned image snapshot write")
            digest.update(block)
    return digest.hexdigest()


def _psnr(mse):
    return ({"value": None, "special": "positive_infinity", "reason": "zero_mse"}
            if mse == 0 else -10.0 * math.log10(mse))


def _check_cancel(cancelled):
    if cancelled is not None and cancelled():
        raise InterruptedError("image_quality_measurement_cancelled")


def _settings_json(value, depth=0):
    if depth > 16:
        raise ValueError("Measurement settings exceed the JSON nesting budget")
    if type(value) is dict:
        if any(type(key) is not str for key in value):
            raise ValueError("Measurement settings require string object keys")
        for child in value.values():
            _settings_json(child, depth + 1)
    elif type(value) is list:
        for child in value:
            _settings_json(child, depth + 1)
    elif type(value) in (int, float):
        try:
            finite = math.isfinite(value)
        except OverflowError:
            finite = False
        if not finite:
            raise ValueError("Measurement settings require finite JSON numbers")
    elif value is not None and type(value) not in (str, bool):
        raise ValueError("Measurement settings require JSON values")


def _frame(record, view_id):
    """Normalize a declared, pre-crop pinhole camera in Workbench conventions."""
    from native.backend.camera_dataset import _intrinsics, _pose
    fields = {"view_id", "coordinate_frame", "projection_model", "pixel_coordinates",
              "width", "height", "K", "c2w_opencv", "crop_xywh"}
    if (type(record) is not dict or set(record) != fields or record["view_id"] != view_id
            or type(record["coordinate_frame"]) is not str or not record["coordinate_frame"].strip()
            or record["projection_model"] != "PINHOLE" or record["pixel_coordinates"] != "pixel_border"):
        raise ValueError("Expected the same view ID and an explicit pixel-border PINHOLE camera frame")
    crop = record["crop_xywh"]
    if (type(crop) is not list or len(crop) != 4
            or any(type(n) is not int or not 0 <= n <= 2147483647 for n in [record["width"], record["height"], *crop])
            or min(crop[2:]) < 11 or crop[0] + crop[2] > record["width"] or crop[1] + crop[3] > record["height"]):
        raise ValueError("Invalid declared image crop or source dimensions")
    try:
        return dict(record, K=_intrinsics(record["K"]), c2w_opencv=_pose(record["c2w_opencv"]))
    except (OverflowError, ValueError) as error:
        raise ValueError("Invalid declared intrinsics or camera pose") from error


def _matched_frame(view, hashes, size):
    pairing = view["pairing"]
    expected = {"reference", "render"} | ({"mask_sha256"} if "mask" in view else set())
    if type(pairing) is not dict or set(pairing) != expected:
        raise ValueError("Pairing requires both image records and a digest for any supplied mask")
    if "mask" in view and pairing["mask_sha256"] != hashes["mask"]:
        raise ValueError("Declared mask hash differs from measured bytes")
    frames = []
    for role in ("reference", "render"):
        record = pairing[role]
        if type(record) is not dict or record.get("sha256") != hashes[role]:
            raise ValueError("Declared " + role + " hash differs from measured bytes")
        frame = _frame({k: v for k, v in record.items() if k != "sha256"}, view["id"])
        if frame["crop_xywh"][2:] != size:
            raise ValueError("Declared crop dimensions differ from measured images")
        frames.append(frame)
    if frames[0] != frames[1]:
        raise ValueError("Reference and render camera or crop declarations differ")
    return frames[0]


def _validate_manifest(manifest):
    if (type(manifest) is not dict or set(manifest) - {"version", "views", "split", "settings"}
            or type(manifest.get("version")) is not int or manifest["version"] != 1
            or type(manifest.get("views")) is not list or not 1 <= len(manifest["views"]) <= 4096):
        raise ValueError("Measurement manifest requires version 1 and 1..4096 explicit views")
    if manifest.get("split", "unverified") not in ("unverified", "training_fit"):
        raise ValueError("Paired images do not prove held-out provenance; split must be unverified or training_fit")
    if "settings" in manifest and type(manifest["settings"]) is not dict:
        raise ValueError("Measurement settings must be a JSON object")
    _settings_json(manifest.get("settings", {}))
    seen = set()
    for view in manifest["views"]:
        if (type(view) is not dict or set(view) - {"id", "reference", "render", "mask", "pairing"}
                or not {"id", "reference", "render"}.issubset(view)
                or type(view["id"]) is not str or not view["id"].strip() or "\0" in view["id"] or len(view["id"]) > 1024
                or view["id"] in seen):
            raise ValueError("Each view requires a unique nonempty id and explicit reference/render paths")
        if ("pairing" in view) != ("pairing" in manifest["views"][0]):
            raise ValueError("Provide camera and crop pairing for every view or omit it for all views")
        seen.add(view["id"])
        for key in ("reference", "render") + (("mask",) if "mask" in view else ()):
            if type(view[key]) is not str or not view[key].strip() or "\0" in view[key]:
                raise ValueError("Measurement file paths must be nonempty strings")
    try:
        encoded = _json_bytes(manifest)
    except (TypeError, ValueError, RecursionError) as error:
        raise ValueError("Measurement manifest requires finite JSON values") from error
    if len(encoded) > MAX_REPORT_BYTES:
        raise ValueError("Measurement manifest exceeds 16 MiB")
    return json.loads(encoded)


def _verify_png_snapshot(snapshot, cancelled):
    """Pixel decoding alone can succeed with a bad IDAT checksum or missing IEND."""
    import zlib
    if snapshot.read(8) != b"\x89PNG\r\n\x1a\n":
        return
    while True:
        _check_cancel(cancelled)
        header = snapshot.read(8)
        if len(header) != 8:
            raise ValueError("Incomplete PNG chunk or missing IEND")
        remaining, kind = int.from_bytes(header[:4], "big"), header[4:]
        if kind == b"IEND" and remaining != 0:
            raise ValueError("Invalid PNG end chunk")
        # Never allocate a buffer the size of an untrusted chunk.
        checksum = zlib.crc32(kind)
        while remaining:
            _check_cancel(cancelled)
            block = snapshot.read(min(remaining, 1024 * 1024))
            if not block:
                raise ValueError("Incomplete PNG chunk data")
            checksum = zlib.crc32(block, checksum)
            remaining -= len(block)
        if snapshot.read(4) != checksum.to_bytes(4, "big"):
            raise ValueError("Invalid or missing PNG chunk checksum")
        if kind == b"IEND":
            return


def _checked_image(stack, snapshot, mask=False):
    import warnings
    from PIL import Image
    try:
        with warnings.catch_warnings():
            warnings.simplefilter("error", Image.DecompressionBombWarning)
            snapshot.seek(0)
            image = stack.enter_context(Image.open(snapshot))
    except (Image.DecompressionBombError, Image.DecompressionBombWarning) as error:
        raise ValueError("Image decoding exceeds the bounded pixel budget") from error
    if image.format not in ("PNG", "JPEG") or image.mode != ("L" if mask else "RGB"):
        raise ValueError("Only explicit PNG/JPEG RGB8 images and grayscale8 masks are supported")
    width, height = image.size
    if min(width, height) < 11 or max(width, height) > 32768 or width * height > MAX_IMAGE_PIXELS:
        raise ValueError("Image dimensions exceed the measurement budget or 11x11 SSIM minimum")
    if getattr(image, "n_frames", 1) != 1 or "transparency" in image.info:
        raise ValueError("Image measurement does not silently discard animation or alpha")
    if image.getexif().get(274, 1) != 1:
        raise ValueError("Nonidentity EXIF orientation requires explicit preprocessing; no implicit transpose is performed")
    if image.format == "PNG":
        position = snapshot.tell()
        snapshot.seek(0)
        header = snapshot.read(29)
        snapshot.seek(position)
        if (len(header) < 29 or header[:8] != b"\x89PNG\r\n\x1a\n" or
                header[24] != 8 or header[25] != (0 if mask else 2)):
            raise ValueError("PNG requires actual eight-bit RGB/grayscale samples without alpha or a palette")
    elif getattr(image, "bits", 8) != 8:
        raise ValueError("JPEG measurement requires eight-bit samples")
    return image


def _rgb_tile(image, box, np):
    return np.asarray(image.crop(box), dtype=np.float64) / 255.0


def _valid_ssim_windows(mask, np):
    integral = np.pad(mask.astype(np.int64), ((1, 0), (1, 0))).cumsum(0).cumsum(1)
    return (integral[11:, 11:] - integral[:-11, 11:] - integral[11:, :-11] + integral[:-11, :-11]) == 121


def _ssim_windows(reference, rendered, valid, np):
    coefficients = np.asarray([math.exp(-((index - 5) ** 2) / 4.5) for index in range(11)],
                              dtype=np.float64)
    coefficients /= coefficients.sum()
    height, width, _ = reference.shape
    def smooth(value):
        horizontal = np.zeros((height, width - 10, 3), dtype=np.float64)
        for index, weight in enumerate(coefficients):
            horizontal += weight * value[:, index:index + width - 10]
        output = np.zeros((height - 10, width - 10, 3), dtype=np.float64)
        for index, weight in enumerate(coefficients):
            output += weight * horizontal[index:index + height - 10]
        return output
    mu_x, mu_y = smooth(reference), smooth(rendered)
    variance_x = np.maximum(smooth(reference * reference) - mu_x * mu_x, 0)
    variance_y = np.maximum(smooth(rendered * rendered) - mu_y * mu_y, 0)
    covariance = smooth(reference * rendered) - mu_x * mu_y
    scores = ((2 * mu_x * mu_y + .0001) * (2 * covariance + .0009) /
              ((mu_x * mu_x + mu_y * mu_y + .0001) * (variance_x + variance_y + .0009)))
    if not np.isfinite(scores).all() or scores.min() < -1 - 1e-9 or scores.max() > 1 + 1e-9:
        raise ValueError("SSIM produced nonfinite or materially out-of-range values")
    # Population SSIM has this mathematical range; bound only recorded FP roundoff.
    scores = np.clip(scores, -1.0, 1.0).mean(axis=2)
    if valid is None:
        return float(scores.sum(dtype=np.float64)), int(scores.size)
    return float(scores[valid].sum(dtype=np.float64)), int(valid.sum())


def _measure_pair(reference_snapshot, render_snapshot, mask_snapshot, cancelled):
    import numpy as np
    from contextlib import ExitStack
    with ExitStack() as stack:
        reference = _checked_image(stack, reference_snapshot)
        rendered = _checked_image(stack, render_snapshot)
        mask = _checked_image(stack, mask_snapshot, mask=True) if mask_snapshot is not None else None
        width, height = reference.size
        if reference.mode != "RGB" or rendered.mode != "RGB":
            raise ValueError("Image measurement requires explicit RGB8 inputs")
        if reference.size != rendered.size or (mask is not None and mask.size != reference.size):
            raise ValueError("Image measurement never resizes mismatched images or masks")
        if mask is not None and mask.mode != "L":
            raise ValueError("Image masks require explicit grayscale8 storage")
        if min(width, height) < 11 or width * height > MAX_IMAGE_PIXELS:
            raise ValueError("Image dimensions exceed the measurement budget or 11x11 SSIM minimum")
        squared_error, valid_pixels = 0.0, 0
        for top in range(0, height, TILE_HEIGHT):
            for left in range(0, width, TILE_WIDTH):
                _check_cancel(cancelled)
                box = (left, top, min(width, left + TILE_WIDTH), min(height, top + TILE_HEIGHT))
                x, y = _rgb_tile(reference, box, np), _rgb_tile(rendered, box, np)
                difference = (x - y) ** 2
                if mask is None:
                    squared_error += float(difference.sum(dtype=np.float64))
                    valid_pixels += int(difference.shape[0] * difference.shape[1])
                else:
                    valid = np.asarray(mask.crop(box)) > 0
                    squared_error += float(difference[valid].sum(dtype=np.float64))
                    valid_pixels += int(valid.sum())
        ssim_sum, windows = 0.0, 0
        for top in range(0, height - 10, TILE_HEIGHT):
            for left in range(0, width - 10, TILE_WIDTH):
                _check_cancel(cancelled)
                box = (left, top, min(width, left + TILE_WIDTH + 10), min(height, top + TILE_HEIGHT + 10))
                valid = None
                if mask is not None:
                    # Include the same 10-pixel overlap as the RGB tiles, even at tile boundaries.
                    valid = _valid_ssim_windows(np.asarray(mask.crop(box)) > 0, np)
                    if not valid.any():
                        continue
                value, count = _ssim_windows(_rgb_tile(reference, box, np), _rgb_tile(rendered, box, np), valid, np)
                ssim_sum += value
                windows += count
        if not valid_pixels or not windows:
            raise ValueError("Image mask has no valid pixels or no complete valid 11x11 SSIM windows")
    return width, height, squared_error, valid_pixels, ssim_sum, windows


def _measure_snapshots(reference, rendered, mask, cancelled):
    """Hash the bytes copied to owned disk spools and decode only those bytes."""
    from contextlib import ExitStack
    import tempfile
    paths = {path for path in (reference, rendered, mask) if path is not None}
    # Native workers supply a workspace-owned TEMP on the data drive. An
    # explicit environment path avoids a previously cached system temp choice.
    temporary_directory = os.environ.get("TMPDIR") or os.environ.get("TEMP") or os.environ.get("TMP")
    with ExitStack() as owned:
        snapshots, hashes = {}, {}
        for path in paths:
            snapshot = owned.enter_context(tempfile.TemporaryFile(mode="w+b", dir=temporary_directory))
            hashes[path] = _hash(path, cancelled, copy_to=snapshot)
            snapshot.flush()
            snapshot.seek(0)
            _verify_png_snapshot(snapshot, cancelled)
            snapshot.seek(0)
            snapshots[path] = snapshot
        measured = _measure_pair(snapshots[reference], snapshots[rendered],
                                 snapshots[mask] if mask is not None else None, cancelled)
        # A visible original-file change still fails the complete measurement.
        # Even an A->B->A change cannot substitute B into the private decoder.
        if any(_hash(path, cancelled) != hashes[path] for path in paths):
            raise ValueError("Measurement input changed while it was being decoded or measured")
        return measured, hashes


def _measurement_identity(views, protocol):
    references = [[view["id"], view["reference_sha256"]] for view in views]
    ordered = references
    resolutions = [[view["id"], view["width"], view["height"]] for view in views]
    if "frame" in views[0]:
        # Keep old identities for ordinary pairs. A new rendering of the same
        # camera may have different pixel values without changing the protocol.
        ordered = []
        for ref, resolution, view in zip(references, resolutions, views):
            frame = view["frame"]
            resolution.extend([frame["width"], frame["height"], frame["crop_xywh"]])
            ordered.append(ref + [{k: v for k, v in frame.items() if k not in ("width", "height", "crop_xywh")}])
    return {"dataset_id": _identity(sorted(references)), "viewset_id": _identity(ordered),
            "resolution_id": _identity(resolutions),
            "mask_id": _identity([[view["id"], view["mask_sha256"]] for view in views]),
            "metric_protocol_id": _identity(protocol)}


def _matches_metric(value, expected):
    if type(expected) is dict:
        return value == expected  # Explicit zero-MSE positive infinity.
    # Allow roundoff from reconstructing sums with divided per-view values.
    # This tolerance never participates in user threshold comparisons.
    return type(value) in (int, float) and math.isclose(value, expected, rel_tol=0., abs_tol=1e-10)


def _valid_digest(value):
    return type(value) is str and len(value) == 64 and all(c in "0123456789abcdef" for c in value)


def comparison_image_summary(report):
    """Check internal consistency without reading paths from a supplied report."""
    evidence = report["evidence"]
    rows, aggregate = evidence.get("views"), evidence.get("aggregate")
    if (type(rows) is not list or not 1 <= len(rows) <= 4096 or type(aggregate) is not dict
            or type(evidence.get("protocol")) is not dict):
        raise ValueError("Incomplete paired-image measurement evidence")
    bound = evidence.get("camera_crop", "unverified")
    if bound not in ("unverified", "matched_declarations"):
        raise ValueError("Unknown camera and crop evidence")
    totals = dict(views=len(rows), valid_pixels=0, valid_channels=0, ssim_windows=0)
    seen = set()
    error_sum, ssim_sum = 0., 0.
    for row in rows:
        if (type(row) is not dict or type(row.get("id")) is not str or not row["id"].strip() or row["id"] in seen
                or ("frame" in row) != (bound == "matched_declarations")
                or any(type(row.get(k)) is not int for k in ("width", "height", "valid_pixels", "valid_channels", "ssim_windows"))
                or not _valid_digest(row.get("reference_sha256")) or not _valid_digest(row.get("render_sha256"))
                or "mask_sha256" not in row or (row["mask_sha256"] is not None and not _valid_digest(row["mask_sha256"]))):
            raise ValueError("Invalid paired-image evidence row")
        seen.add(row["id"])
        w, h, pixels, windows = row["width"], row["height"], row["valid_pixels"], row["ssim_windows"]
        if (min(w, h) < 11 or max(w, h) > 32768 or w * h > MAX_IMAGE_PIXELS
                or not 121 <= pixels <= w * h or row["valid_channels"] != pixels * 3
                or not 1 <= windows <= min(pixels, (w - 10) * (h - 10))
                or (row["mask_sha256"] is None and (pixels != w * h or windows != (w - 10) * (h - 10)))):
            raise ValueError("Invalid paired-image sample counts")
        if "frame" in row and _frame(row["frame"], row["id"])["crop_xywh"][2:] != [w, h]:
            raise ValueError("Paired-image frame dimensions differ")
        metrics = row.get("metrics")
        if (type(metrics) is not dict or type(metrics.get("mse")) not in (int, float)
                or not 0 <= metrics["mse"] <= 1 or type(metrics.get("ssim")) not in (int, float)
                or not -1 <= metrics["ssim"] <= 1 or not _matches_metric(metrics.get("psnr"), _psnr(metrics["mse"]))):
            raise ValueError("Invalid paired-image metric evidence")
        error_sum += metrics["mse"] * row["valid_channels"]
        ssim_sum += metrics["ssim"] * windows
        for key in ("valid_pixels", "valid_channels", "ssim_windows"):
            totals[key] += row[key]
    if any(type(aggregate.get(k)) is not int or aggregate[k] != v for k, v in totals.items()):
        raise ValueError("Paired-image totals disagree with per-view evidence")
    if (not _matches_metric(report["metrics"].get("psnr"), _psnr(error_sum / totals["valid_channels"]))
            or not _matches_metric(report["metrics"].get("ssim"), ssim_sum / totals["ssim_windows"])):
        raise ValueError("Paired-image scores disagree with per-view evidence")
    if report["identity"] != _measurement_identity(rows, evidence["protocol"]):
        raise ValueError("Paired-image identity disagrees with per-view evidence")
    return dict(totals, camera_crop=bound, render_set_id=_identity([[r["id"], r["render_sha256"]] for r in rows]))


def measure_image_quality(manifest, base_dir=None, progress=None, cancelled=None):
    """Measure explicitly paired RGB8 files; unknown split stays unverified.

    ``progress`` receives one immutable-style JSON dict per completed view;
    ``cancelled`` is an optional callable checked between bounded CPU tiles.
    Originals are read-only. Owned, bounded temporary disk snapshots bind hashes
    to the exact decoded bytes and are removed on completion/error/cancellation.
    This interface publishes no output file; the CLI owns the new JSON output.
    """
    if (progress is not None and not callable(progress)) or (cancelled is not None and not callable(cancelled)):
        raise ValueError("Measurement progress and cancellation hooks must be callable")
    _check_cancel(cancelled)
    manifest = _validate_manifest(manifest)
    import numpy as np
    import PIL
    from PIL import features
    protocol = deepcopy(PROTOCOL)
    protocol["runtime"] = {"numpy": np.__version__, "pillow": PIL.__version__,
        "libjpeg_build": features.version_codec("jpg"), "zlib_build": features.version_codec("zlib"),
        "libjpeg_turbo_build": (features.version_feature("libjpeg_turbo")
                                 if "libjpeg_turbo" in features.get_supported_features() else None)}
    base = Path(base_dir or ".").resolve()
    if not base.is_dir():
        raise ValueError("Measurement base directory is unavailable")
    seen_references, seen_reference_files = set(), set()
    views, sum_error, total_pixels, sum_ssim, total_windows = [], 0.0, 0, 0.0, 0
    for view in manifest["views"]:
        _check_cancel(cancelled)
        reference, rendered = (base / view["reference"]).resolve(), (base / view["render"]).resolve()
        mask = (base / view["mask"]).resolve() if view.get("mask") else None
        key = os.path.normcase(str(reference))
        if key in seen_references:
            raise ValueError("Duplicate reference views are not silently weighted more than once")
        seen_references.add(key)
        paths = {path for path in (reference, rendered, mask) if path is not None}
        for path in paths:
            if not path.is_file() or path.stat().st_size > MAX_FILE_BYTES:
                raise ValueError("Measurement input is missing, not a file, or exceeds the 512 MiB file budget")
        info = reference.stat()
        if type(info.st_dev) is int and type(info.st_ino) is int and info.st_dev >= 0 and info.st_ino > 0:
            file_identity = (info.st_dev, info.st_ino)
            if file_identity in seen_reference_files:
                raise ValueError("Duplicate reference views include a hardlink/file identity alias")
            seen_reference_files.add(file_identity)
        measured, hashes = _measure_snapshots(reference, rendered, mask, cancelled)
        width, height, error, pixels, ssim, windows = measured
        mse = error / (pixels * 3)
        views.append({"id": view["id"], "width": width, "height": height,
                      "reference": str(reference), "render": str(rendered), "mask": str(mask) if mask else None,
                      "reference_sha256": hashes[reference], "render_sha256": hashes[rendered],
                      "mask_sha256": hashes[mask] if mask else None,
                      "valid_pixels": pixels, "valid_channels": pixels * 3, "ssim_windows": windows,
                      "metrics": {"mse": mse, "psnr": _psnr(mse), "ssim": ssim / windows}})
        if "pairing" in view:
            digests = {"reference": hashes[reference], "render": hashes[rendered],
                       "mask": hashes[mask] if mask else None}
            try:
                views[-1]["frame"] = _matched_frame(view, digests, [width, height])
            except ValueError as error:
                raise ValueError(f"Pair {len(views)} ({view['id']!a}): {error}") from error
        sum_error += error
        total_pixels += pixels
        sum_ssim += ssim
        total_windows += windows
        if progress is not None:
            progress({"event": "progress", "completed": len(views), "total": len(manifest["views"]), "view_id": view["id"]})
    report = {"version": 1, "split": manifest.get("split", "unverified"),
              "identity": _measurement_identity(views, protocol),
              "metrics": {"psnr": _psnr(sum_error / (total_pixels * 3)), "ssim": sum_ssim / total_windows},
              "settings": deepcopy(manifest.get("settings", {})),
              "evidence": {"version": 1, "producer": "gsw-image-quality-v1", "held_out_verified": False,
                  "protocol": protocol, "aggregate": {"views": len(views), "valid_pixels": total_pixels,
                      "valid_channels": total_pixels * 3, "ssim_windows": total_windows}, "views": views}}
    if "frame" in views[0]:
        report["evidence"]["camera_crop"] = "matched_declarations"
    if len(_json_bytes(report)) + 1 > MAX_REPORT_BYTES:
        raise ValueError("Image measurement report exceeds 16 MiB")
    return report
