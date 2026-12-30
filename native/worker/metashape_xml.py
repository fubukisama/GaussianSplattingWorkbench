"""Opt-in, single-chunk Agisoft Cameras XML 2.0.0 for the locked importer.

See docs/METASHAPE_CAMERAS.md for the deliberately narrow profile and sources.
Never discover projects, follow photo references or infer missing zeros.
"""
import hashlib
import math
from pathlib import Path, PurePosixPath
import re
import xml.etree.ElementTree as ET

from native.backend import camera_dataset as cd
from native.worker.camera_import import _claim_output, _reparse


_MAX_BYTES = 16 * 1024 * 1024
_NUMBER = re.compile(r"[+-]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?")
_ZERO = ("k1", "k2", "k3", "k4", "p1", "p2", "b2")


def _require(condition, detail, code="camera_metashape_unsupported"):
    if not condition:
        raise cd.CameraDatasetError(code, detail)


def _poll(cancelled):
    if cancelled and cancelled():
        raise cd.CameraDatasetError("camera_import_cancelled")


def _structure(node, attrs=(), children=(), *, scalar=False):
    # White-list geometry-bearing fields. No image-variant overrides, rigs,
    # references/CRS, rolling shutter, extra models, groups or hidden frames.
    _require(not set(node.attrib).difference(attrs) and
             all(child.tag in children and not (child.tail or "").strip() for child in node)
             and (scalar or not (node.text or "").strip()), node.tag)


def _one(parent, tag, optional=False):
    items = parent.findall(tag)
    if optional and not items:
        return None
    _require(len(items) == 1, parent.tag + "/" + tag)
    return items[0]


def _integer(node, attr):
    value = node.get(attr, "")
    _require(re.fullmatch(r"0|[1-9][0-9]{0,9}", value), node.tag + "/@" + attr)
    return int(value)


def _numbers(node, n=1, *, locked=False):
    _structure(node, ("locked",) if locked else (), scalar=True)
    if locked:
        _require(node.get("locked", "false") in ("true", "false"), node.tag)
    fields = (node.text or "").split()
    _require(len(fields) == n, node.tag)
    result = []
    for token in fields:
        _require(len(token) <= 80 and _NUMBER.fullmatch(token), node.tag)
        value = float(token)
        # A nonzero decimal smaller than binary64 must never pass as zero.
        _require(math.isfinite(value) and (value or not re.search("[1-9]", token.lower().split("e")[0])),
                 node.tag, "camera_metashape_number")
        result.append(value)
    return result


def _size(node):
    resolution = _one(node, "resolution")
    _structure(resolution, ("width", "height"))
    size = tuple(_integer(resolution, key) for key in ("width", "height"))
    _require(min(size) > 0, "resolution")
    return size


def _sensor(sensor):
    _structure(sensor, ("id", "label", "type"), ("resolution", "calibration", "property"))
    _require(sensor.get("type") == "frame", "sensor type")
    for prop in sensor.findall("property"):
        _structure(prop, ("name", "value"))
        # EXIF millimetres and optimizer flags do not define the adjusted K.
        _require(prop.get("name") in ("pixel_width", "pixel_height", "focal_length", "fixed"), "property")
    cal = _one(sensor, "calibration")
    _structure(cal, ("type", "class"), ("resolution", "f", "cx", "cy", "b1") + _ZERO)
    _require(cal.get("type") == "frame" and cal.get("class") == "adjusted", "adjusted frame")
    width, height = _size(sensor)
    _require(_size(cal) == (width, height), "sensor/calibration resolution")
    for name in _ZERO:
        _require(len(cal.findall(name)) == 1 and _numbers(cal.find(name))[0] == 0.,
                 name, "camera_metashape_pinhole_required")
    f, cx, cy, b1 = (_numbers(_one(cal, name))[0] for name in ("f", "cx", "cy", "b1"))
    # The center of the first pixel is (.5, .5) in both conventions.
    k = cd._intrinsics([[f + b1, 0., width * .5 + cx],
                        [0., f, height * .5 + cy], [0., 0., 1.]])
    return width, height, k


def _matrix(node, n):
    values = _numbers(node, n * n, locked=n == 3)
    matrix = [values[i:i+n] for i in range(0, len(values), n)]
    if n == 4:
        _require(matrix[3] == [0., 0., 0., 1.], "homogeneous row")
    rotation = cd._rotation([row[:3] for row in matrix[:3]], node.tag)
    # Require a rigid camera pose even where legacy imports allow rounded R.
    _require(all(abs(math.fsum(row[i] * row[j] for row in rotation) - (i == j)) <= 1e-10
                 for i in range(3) for j in range(3)), "non-rigid rotation")
    return matrix


def _chunk_transform(chunk):
    node = _one(chunk, "transform", optional=True)
    if node is None:
        return None
    _structure(node, children=("rotation", "translation", "scale"))
    similarity = cd._sim3({"R": _matrix(_one(node, "rotation"), 3),
                           "t": _numbers(_one(node, "translation"), 3, locked=True),
                           "s": _numbers(_one(node, "scale"), locked=True)[0]},
                          "chunk_internal", "chunk_local")
    return {key: similarity[key] for key in ("input_frame", "output_frame", "s", "R", "t")}


def _image(root, label, size, cancelled):
    from PIL import Image
    # Labels are identifiers, not trusted absolute paths. This profile
    # requires exact, extension-bearing POSIX paths under a fixed images/.
    _require(0 < len(label) <= 4096, "label", "camera_invalid_image_path")
    name = PurePosixPath(label)
    _require(label == name.as_posix() and len(name.parts) <= 128 and not name.is_absolute() and ".." not in name.parts
             and not any(c in label for c in "\\:\x00")
             and name.suffix.lower() in (".png", ".jpg", ".jpeg", ".tif", ".tiff"),
             "label", "camera_invalid_image_path")
    # Apply the importer’s portable path rules before opening any component.
    _claim_output({}, label, "camera_invalid_image_path")
    path = root
    for part in ("images",) + name.parts:
        path = path / part
        _require(not _reparse(path), label, "camera_invalid_image_path")
    _require(path.is_file(), label, "camera_missing_image")
    # Bind the pre-decode bytes to the shared reader's post-decode hash.
    digest = cd._hash(path, cancelled)
    try:
        with Image.open(path) as image:
            _require(image.size == size, label, "camera_image_dimensions_mismatch")
            _require(image.format in ("PNG", "JPEG", "TIFF") and getattr(image, "n_frames", 1) == 1
                     and image.getexif().get(274, 1) == 1, label, "camera_metashape_image")
            image.load()
    except cd.CameraDatasetError:
        raise
    except (Image.DecompressionBombError, OSError, ValueError, EOFError, SyntaxError) as exc:
        raise cd.CameraDatasetError("camera_metashape_image", label) from exc
    return "images/" + label, digest


class _ExportTree(ET.TreeBuilder):
    def __init__(self):
        super().__init__()
        self.depth = self.count = 0

    def start(self, tag, attrs):
        self.depth += 1
        self.count += 1
        _require(self.depth <= 8 and self.count <= 200000, "XML limit")
        return super().start(tag, attrs)

    def end(self, tag):
        self.depth -= 1
        return super().end(tag)

    def doctype(self, name, pubid, system):
        raise cd.CameraDatasetError("camera_metashape_unsupported", "DOCTYPE")


def _read(path, cancelled):
    _require(path.suffix.lower() == ".xml" and path.is_file() and not _reparse(path)
             and not _reparse(path.parent), "XML file")
    digest = hashlib.sha256()
    parser = ET.XMLParser(target=_ExportTree(), encoding="utf-8")
    size = 0
    with path.open("rb") as stream:
        while True:
            _poll(cancelled)
            block = stream.read(65536)
            if not block:
                break
            size += len(block)
            _require(size <= _MAX_BYTES and b"\0" not in block, "XML size/encoding")
            digest.update(block)
            parser.feed(block)
    doc = parser.close()
    _require(doc.tag == "document" and doc.attrib == {"version": "2.0.0"}, "document version")
    _structure(doc, ("version",), ("chunk",))
    return _one(doc, "chunk"), digest.hexdigest()


def _load(path, adapter, options, cancelled):
    _require(adapter in ("metashape_xml", "metashape_xml_local")
             and options.get("pose_policy", "locked") == "locked", "locked")
    if "scale" in options:
        _require(not set(options["scale"]) - {"status", "source_unit", "meters_per_unit", "evidence"},
                 "scale", "camera_conflicting_units")
        scale = cd._scale(options["scale"])
        _require(scale["status"] == "arbitrary" and scale["source_unit"] == "unknown"
                 and not scale["evidence"], "scale", "camera_conflicting_units")
    chunk, digest = _read(path, cancelled)
    _structure(chunk, ("label", "enabled"), ("sensors", "cameras", "transform"))
    _require(chunk.get("enabled", "true") == "true", "disabled chunk")
    transform = _chunk_transform(chunk)
    local = adapter == "metashape_xml_local"
    _require(not local or transform is not None, "chunk transform", "camera_metashape_local_required")
    sensors = _one(chunk, "sensors")
    _structure(sensors, ("next_id",), ("sensor",))
    intrinsics = {}
    for sensor in sensors:
        _poll(cancelled)
        sid = _integer(sensor, "id")
        _require(sid not in intrinsics, str(sid), "camera_duplicate_calibration")
        intrinsics[sid] = _sensor(sensor)
    cameras = _one(chunk, "cameras")
    _structure(cameras, ("next_id", "next_group_id"), ("camera",))
    views, identifiers = [], set()
    for camera in cameras:
        _poll(cancelled)
        _structure(camera, ("id", "sensor_id", "label", "enabled"), ("transform", "orientation"))
        _require(camera.get("enabled", "true") == "true", "disabled camera")
        orientation = _one(camera, "orientation", optional=True)
        _require(orientation is None or _numbers(orientation) == [1.], "orientation")
        identifier, sid = _integer(camera, "id"), _integer(camera, "sensor_id")
        _require(identifier not in identifiers, str(identifier), "camera_duplicate_view")
        identifiers.add(identifier)
        _require(sid in intrinsics, str(sid), "camera_missing_calibration")
        width, height, k = intrinsics[sid]
        pose = _matrix(_one(camera, "transform"), 4)
        relative, photo_hash = _image(path.parent, camera.get("label", ""), (width, height), cancelled)
        views.append({"source_image_id": str(identifier), "source_camera_id": str(sid), "sha256": photo_hash,
                      "image_path": relative, "split": options.get("split_by_path", {}).get(relative, "train"),
                      "width": width, "height": height, "K": k, "pixel_coordinates": "pixel_border",
                      "c2w_opencv": pose, "projection_model": "PINHOLE", "undistorted": True})
    source = {"kind": "external_sfm", "format": "agisoft_cameras_xml/2.0.0",
              "camera_axes": "opencv", "world_axes": "chunk_internal", "crs": None,
              "chunk_transform": transform, "chunk_transform_applied": local,
              "files": [{"path": path.name, "sha256": digest}]}
    data = {"source": source, "views": views}
    if local:
        # Keep source c2w in the internal frame. The existing canonicalizer
        # applies the Sim(3) once to centers, and only R to directions.
        data["transforms"] = {"source_to_canonical": {key: transform[key] for key in ("s", "R", "t")}}
    dataset = cd._finish(data, path.parent, adapter, options, cancelled)
    if local:
        # Do not collapse distinct camera centers at huge translated origins.
        centers = {}
        for view in dataset["views"]:
            _poll(cancelled)
            canonical = tuple(row[3] for row in view["c2w_opencv"][:3])
            internal = tuple(row[3] for row in view["source_c2w_opencv"][:3])
            _require(centers.setdefault(canonical, internal) == internal,
                     "chunk translation", "camera_numeric_range_exceeded")
    return dataset


def load_export(path, adapter, options, cancelled=None):
    """Return the same validated, immutable manifest as the legacy importers."""
    try:
        return _load(Path(path), adapter, options, cancelled)
    except cd.CameraDatasetError:
        raise
    except FileNotFoundError as exc:
        raise cd.CameraDatasetError("camera_missing_file", str(exc)) from exc
    except (ET.ParseError, OSError, OverflowError, ValueError, TypeError, KeyError, SyntaxError) as exc:
        raise cd.CameraDatasetError("camera_metashape_unsupported", str(exc)) from exc
