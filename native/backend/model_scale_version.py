"""Content-bound scale constraints for an existing PLY, without fake cameras.

Inspection streams source/asset hashes and parses only a bounded PLY header.
Version creation validates and transforms real model records on CPU, retains
independent source bytes and never claims constraint agreement is accuracy.
"""

import copy
import hashlib
import io
import json
import math
import os
import re
from pathlib import Path, PurePosixPath
import stat

import numpy as np
from plyfile import PlyData, PlyElement

from native.backend.camera_scale_export import (
    _covariance_fields, _normal_fields, _position_fields, _rotate_quaternions, _similarity,
    _validate_assets, _validate_camera_reference)
from native.backend.atomic_file import atomic_sibling_directory
from native.backend.scale_constraints import solve_scale_constraints, validate_scale_solution


MAXIMUM_JSON_BYTES = 16 * 1024 * 1024
MAXIMUM_HEADER_BYTES = 8 * 1024 * 1024
_TYPES = {"char", "uchar", "short", "ushort", "int", "uint", "float", "double",
          "int8", "uint8", "int16", "uint16", "int32", "uint32", "float32", "float64"}


class ModelScaleVersionError(ValueError):
    def __init__(self, code, detail=""):
        self.code, self.detail = code, str(detail)
        super().__init__(code + (": " + self.detail if self.detail else ""))


def _fail(code, detail=""):
    raise ModelScaleVersionError(code, detail)


def _cancel(cancelled):
    if cancelled and cancelled():
        _fail("model_scale_cancelled")


def _emit(progress, stage, completed, total):
    if progress:
        progress({"stage": stage, "completed": completed, "total": total})


def _json_bytes(value):
    encoded = json.dumps(value, sort_keys=True, ensure_ascii=False, allow_nan=False, indent=2).encode("utf-8")
    if len(encoded) > MAXIMUM_JSON_BYTES:
        _fail("model_scale_metadata_too_large")
    return encoded


def _digest_json(value):
    return hashlib.sha256(json.dumps(value, sort_keys=True, separators=(",", ":"),
                                    ensure_ascii=False, allow_nan=False).encode("utf-8")).hexdigest()


def _no_links(path):
    for entry in (Path(path), *Path(path).parents):
        try:
            metadata = os.lstat(entry)
        except FileNotFoundError:
            continue
        if stat.S_ISLNK(metadata.st_mode) or getattr(metadata, "st_file_attributes", 0) & 0x400:
            _fail("model_scale_reparse_path", str(path))


def _source_file(path):
    path = Path(path)
    if not path.is_absolute():
        _fail("model_scale_absolute_path_required")
    _no_links(path)
    if not path.is_file():
        _fail("model_scale_missing_source", str(path))
    return path.resolve()


def is_reserved_model_sidecar(source, path):
    """Even a previously absent sidecar affects how the model reopens."""
    scale = source.with_suffix(".camera-scale.json")
    cameras = source.with_suffix(".cameras.json")
    if path in (scale, cameras, source.with_suffix(".quality.json")):
        return True
    # PortableProject falls back to the legacy shared file for an unbound scene.
    return path == source.parent / "cameras.json" and not scale.exists() and not cameras.exists()


def _new_directory(path, source):
    path = Path(path)
    if not path.is_absolute():
        _fail("model_scale_absolute_path_required")
    _no_links(path)
    if path.exists():
        _fail("model_scale_output_exists", str(path))
    path = path.resolve()
    if path == source or is_reserved_model_sidecar(source, path) or not path.parent.is_dir():
        _fail("model_scale_unsafe_destination", str(path))
    # Do not create output inside an original model's owned texture directory.
    try:
        path.relative_to(source.parent)
    except ValueError:
        pass
    else:
        # Sibling version directories are intentionally permitted. Only the
        # selected file and its explicitly owned assets are immutable inputs.
        if path == source.parent:
            _fail("model_scale_unsafe_destination", str(path))
    return path


def _hash(path, cancelled=None, progress=None, stage="hash_model"):
    path = _source_file(path)
    digest = hashlib.sha256()
    before = path.stat()
    completed = 0
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(4 * 1024 * 1024), b""):
            _cancel(cancelled)
            digest.update(block)
            completed += len(block)
            _emit(progress, stage, completed, before.st_size)
    after = path.stat()
    if (before.st_dev, before.st_ino, before.st_size, before.st_mtime_ns) != (
            after.st_dev, after.st_ino, after.st_size, after.st_mtime_ns):
        _fail("model_scale_source_changed", str(path))
    _cancel(cancelled)
    return digest.hexdigest()


# Only forward standalone unit declarations. Keep obj_info out of the indexed
# comment list used to rebind textures and out of the existing identity layout.
_OBJECT_UNIT = re.compile(r"(?:coordinate[_ ]?unit|units?)(?:\s*[:=]\s*|\s+)[a-z]+", re.IGNORECASE)


def _header(path, cancelled=None):
    object_units = []
    comments, elements, current, size = [], [], None, 0
    format_name = None
    try:
        with path.open("rb") as stream:
            if stream.readline(128).strip() != b"ply":
                _fail("model_scale_invalid_ply", "missing PLY magic")
            while True:
                _cancel(cancelled)
                raw = stream.readline(MAXIMUM_HEADER_BYTES + 1)
                size += len(raw)
                if not raw or size > MAXIMUM_HEADER_BYTES:
                    _fail("model_scale_invalid_ply", "missing or oversized header")
                line = raw.decode("ascii").strip()
                if line == "end_header":
                    break
                parts = line.split()
                if not parts:
                    continue
                if parts[0] == "format":
                    if format_name is not None or len(parts) != 3 or parts[2] != "1.0" or parts[1] not in (
                            "ascii", "binary_little_endian", "binary_big_endian"):
                        _fail("model_scale_invalid_ply", "unsupported format")
                    format_name = parts[1]
                elif parts[0] == "comment":
                    comments.append(line[len("comment"):].strip())
                elif parts[0] == "obj_info":
                    declaration = line[len("obj_info"):].strip()
                    if _OBJECT_UNIT.fullmatch(declaration):
                        object_units.append(declaration)
                elif parts[0] == "element":
                    if len(parts) != 3 or not parts[2].isdigit() or any(item["name"] == parts[1] for item in elements):
                        _fail("model_scale_invalid_ply", "element")
                    current = {"name": parts[1], "count": int(parts[2]), "properties": []}
                    elements.append(current)
                elif parts[0] == "property":
                    if current is None:
                        _fail("model_scale_invalid_ply", "property without element")
                    if len(parts) == 3 and parts[1] in _TYPES:
                        item = {"name": parts[2], "type": parts[1], "kind": "scalar"}
                    elif len(parts) == 5 and parts[1] == "list" and all(value in _TYPES for value in parts[2:4]):
                        item = {"name": parts[4], "count_type": parts[2], "type": parts[3], "kind": "list"}
                    else:
                        _fail("model_scale_invalid_ply", "unsupported property")
                    if any(previous["name"] == item["name"] for previous in current["properties"]):
                        _fail("model_scale_invalid_ply", "duplicate property")
                    current["properties"].append(item)
                else:
                    _fail("model_scale_invalid_ply", "unknown header record")
    except (OSError, UnicodeError) as error:
        _fail("model_scale_invalid_ply", error)
    vertices = next((item for item in elements if item["name"] == "vertex"), None)
    if format_name is None or vertices is None or vertices["count"] <= 0:
        _fail("model_scale_empty_model")
    scalar_names = {item["name"] for item in vertices["properties"] if item["kind"] == "scalar"}
    positions = _position_fields(item["name"] for item in vertices["properties"])
    if positions is None or not scalar_names.issuperset(positions):
        _fail("model_scale_missing_xyz")
    scales = sorted(name for name in scalar_names if name.startswith("scale_") and name[6:].isdigit())
    gaussian = "opacity" in scalar_names and bool(scales)
    face_count = next((item["count"] for item in elements if item["name"] == "face"), 0)
    if gaussian and scales not in (["scale_0", "scale_1"], ["scale_0", "scale_1", "scale_2"]):
        # A valid mixed group can look gapped when only lowercase axes are counted.
        mixed = _mixed_gaussian_fields(vertices) if not face_count else None
        if not mixed:
            _fail("model_scale_invalid_gaussian_scales")
        scales = [k for k in mixed if k.startswith("scale_")]
    return {"format": format_name, "elements": elements, "comments": comments,
            "vertex_count": vertices["count"],
            "face_count": face_count,
            "gaussian_dimensions": len(scales) if gaussian else 0,
            "has_directional_sh": any(name.startswith("f_rest_") for name in scalar_names)}, object_units


def _textures(path, header, cancelled=None, progress=None):
    textures = []
    for index, comment in enumerate(header["comments"]):
        if not comment.lower().startswith("texturefile") or (len(comment) > 11 and not comment[11].isspace()):
            continue
        relative = comment[11:].strip()
        if len(relative) >= 2 and relative[0] == relative[-1] and relative[0] in ("'", '"'):
            relative = relative[1:-1]
        normalized = relative.replace("\\", "/")
        name = PurePosixPath(normalized)
        if (not normalized or name.is_absolute() or ".." in name.parts or ":" in normalized or "\x00" in normalized):
            _fail("model_scale_texture_outside_source", relative)
        texture = _source_file(path.parent.joinpath(*name.parts))
        if texture == path:
            _fail("model_scale_invalid_texture", "model cannot be its own texture")
        try:
            texture.relative_to(path.parent)
        except ValueError:
            _fail("model_scale_texture_outside_source", relative)
        digest = _hash(texture, cancelled, progress, "hash_texture")
        textures.append({"relative_path": name.as_posix(), "sha256": digest,
                         "byte_size": texture.stat().st_size, "comment_index": index})
    return textures


def _associated_sidecar(path, model_digest, cancelled=None, progress=None):
    sidecar = path.with_suffix(".camera-scale.json")
    if not sidecar.exists() and not sidecar.is_symlink():
        return None, None
    sidecar = _source_file(sidecar)
    if sidecar.stat().st_size > MAXIMUM_JSON_BYTES:
        _fail("model_scale_metadata_too_large")
    from native.backend.camera_dataset import _read_json
    metadata = _read_json(sidecar)
    if metadata.get("schema") not in ("gsw.training_camera_contract/1", "gsw.coordinate_export/1", "gsw.model_scale_export/1"):
        _fail("model_scale_unsupported_sidecar")
    if metadata.get("ply_sha256") != model_digest:
        _fail("model_scale_sidecar_hash_mismatch")
    return {"sha256": _hash(sidecar, cancelled, progress, "hash_sidecar"),
            "byte_size": sidecar.stat().st_size, "schema": metadata["schema"]}, metadata


def inspect_model_scale_input(model, expected_identity=None, cancelled=None, progress=None):
    """Return a portable semantic envelope; absolute display paths are not identity."""
    _cancel(cancelled)
    model = _source_file(model)
    if model.suffix.lower() != ".ply":
        _fail("model_scale_unsupported_format", model.suffix)
    header, object_units = _header(model, cancelled)
    digest = _hash(model, cancelled, progress)
    textures = _textures(model, header, cancelled, progress)
    sidecar, _ = _associated_sidecar(model, digest, cancelled, progress)
    semantic = {"schema": "gsw.scale_input/1", "kind": "model", "model": {
        "sha256": digest, "byte_size": model.stat().st_size, "header": header,
        "textures": textures, "sidecar": sidecar}}
    identity = _digest_json(semantic)
    if expected_identity is not None and expected_identity != identity:
        _fail("model_scale_input_identity_mismatch")
    # The source may have changed between parsing the header and hashing it.
    if _hash(model, cancelled, None) != digest or _header(model, cancelled) != (header, object_units):
        _fail("model_scale_source_changed")
    result = dict(semantic, data_identity=identity, views=[])
    result["model"] = dict(semantic["model"], path=str(model), file_name=model.name,
                           vertex_count=header["vertex_count"], face_count=header["face_count"],
                           gaussian_dimensions=header["gaussian_dimensions"],
                           has_directional_sh=header["has_directional_sh"])
    # The PLY digest already binds these bytes. Preserve existing request IDs.
    if object_units and sidecar is None:
        result["model"]["obj_info_units"] = object_units
    return result


def _mixed_gaussian_fields(vertex, *, for_export=False):
    # None preserves the exact-name path, including older lowercase layouts.
    fields = [p for p in vertex["properties"]
              if re.fullmatch(r"opacity|(?:scale|rot)_[0-9]+", p["name"].lower())]
    if all(p["name"].islower() for p in fields):
        return None
    names = {p["name"].lower(): p["name"] for p in fields}
    axes = {"opacity", "scale_0", "scale_1"}
    rotation = {"rot_0", "rot_1", "rot_2", "rot_3"}
    required = axes | rotation
    if (len(names) == len(fields) and all(p["kind"] == "scalar" for p in fields)
            and names.keys() in (required, required | {"scale_2"})):
        return names
    # A partial or conflicting group must not silently produce a model with
    # scaled centres and unchanged radii. Ignore isolated survey attributes.
    if for_export and (axes <= names.keys() or
                       (rotation <= names.keys() and any(k.startswith("scale_") for k in names))):
        _fail("model_scale_invalid_gaussian_scales")
    return {}


def _gaussian_layout(model, *, for_export=False):
    # Resolve original property names without changing identity-bound headers.
    vertex = next(e for e in model["header"]["elements"] if e["name"] == "vertex")
    names = None if model["face_count"] else _mixed_gaussian_fields(vertex, for_export=for_export)
    if names is None:
        scales = [f"scale_{i}" for i in range(model["gaussian_dimensions"])]
        rotations = [f"rot_{i}" for i in range(4)]
    else:
        scales = [names[k] for k in ("scale_0", "scale_1", "scale_2") if k in names]
        rotations = [names[f"rot_{i}"] for i in range(4)] if names else []
    directional = model["has_directional_sh"]
    if scales and not model["face_count"]:
        directional = directional or any(re.fullmatch(r"f_rest_[0-9]+", p["name"].lower())
                                         for p in vertex["properties"])
    return scales, rotations, directional


def model_scale_input_summary(envelope):
    model = envelope["model"]
    scales, _, directional = _gaussian_layout(model)
    return {"sourceKind": "model", "inputDataIdentity": envelope["data_identity"],
            "modelSha256": model["sha256"], "modelFileName": model["file_name"],
            "vertexCount": model["vertex_count"], "faceCount": model["face_count"],
            "gaussianDimensions": len(scales), "hasDirectionalSH": directional,
            "textureCount": len(model["textures"]), "modelGeometryAccuracy": "not_measured"}


def estimate_model_scale_constraints(model, request, expected_identity=None, cancelled=None, progress=None):
    envelope = inspect_model_scale_input(model, expected_identity, cancelled, progress)
    _json_bytes(request)
    solution = solve_scale_constraints(envelope, request, cancelled)
    validate_scale_solution(envelope, request, solution, cancelled)
    _json_bytes(solution)
    return {"envelope": envelope, "solution": solution}


def _copy_file(source, destination, digest, cancelled=None, progress=None):
    source = _source_file(source)
    destination.parent.mkdir(parents=True, exist_ok=True)
    if destination.exists() or destination.is_symlink():
        _fail("model_scale_output_exists", str(destination))
    copied = hashlib.sha256()
    total, completed = source.stat().st_size, 0
    with source.open("rb") as incoming, destination.open("xb") as outgoing:
        for block in iter(lambda: incoming.read(4 * 1024 * 1024), b""):
            _cancel(cancelled)
            copied.update(block)
            outgoing.write(block)
            completed += len(block)
            _emit(progress, "copy_model_asset", completed, total)
        outgoing.flush()
        os.fsync(outgoing.fileno())
    if copied.hexdigest() != digest or os.path.samefile(source, destination):
        _fail("model_scale_source_changed", str(source))


def _write_json(value, destination):
    destination.parent.mkdir(parents=True, exist_ok=True)
    encoded = _json_bytes(value)
    with destination.open("xb") as stream:
        stream.write(encoded)
        stream.flush()
        os.fsync(stream.fileno())
    return hashlib.sha256(encoded).hexdigest()


class _CancellableIO(io.RawIOBase):
    """Bounded reads/writes also cover plyfile's text/list record loops."""
    def __init__(self, path, mode, cancelled):
        super().__init__()
        self._stream = Path(path).open(mode, buffering=0)
        self._writing = "w" in mode or "x" in mode
        self._cancelled = cancelled

    def readable(self):
        return not self._writing

    def writable(self):
        return self._writing

    def seekable(self):
        return True

    def fileno(self):
        return self._stream.fileno()

    def seek(self, offset, whence=0):
        _cancel(self._cancelled)
        return self._stream.seek(offset, whence)

    def tell(self):
        return self._stream.tell()

    def readinto(self, target):
        _cancel(self._cancelled)
        return self._stream.readinto(memoryview(target)[:4 * 1024 * 1024])

    def write(self, value):
        view = memoryview(value)
        completed = 0
        while completed < len(view):
            _cancel(self._cancelled)
            written = self._stream.write(view[completed:completed + 4 * 1024 * 1024])
            if not written:
                raise OSError("PLY output write made no progress")
            completed += written
        return completed

    def flush(self):
        if not self._stream.closed:
            self._stream.flush()
            if self._writing:
                os.fsync(self._stream.fileno())

    def close(self):
        if not self.closed:
            try:
                super().close()
            finally:
                self._stream.close()


_CRS_COMMENT = re.compile(r"(?:EPSG\s*[:=]?\s*\d{3,8}|(?:crs|coordinate[_ ]?system)\s*[:=])", re.IGNORECASE)
# Same unit declarations accepted by native SceneCoordinates, including ':'
# and '=' forms. Removing only a whitespace prefix leaves contradictory units
# on an otherwise correctly baked metric PLY.
_UNIT_COMMENT = re.compile(
    r"(?:^|\b)(?:coordinate[_ ]?unit|units?)\s*[:=]?\s*"
    r"(?:mm|millimet(?:er|re)s?|cm|centimet(?:er|re)s?|m|met(?:er|re)s?)\b", re.IGNORECASE)


def _transform_metadata_comment(value):
    return (bool(_CRS_COMMENT.search(value)) or bool(_UNIT_COMMENT.search(value))
            or value.lower().startswith(("gsw_coordinate_frame", "gsw_scale_status")))


def _input_declared_crs(envelope, obj_info):
    """Retain input declarations only; a local Sim3 never establishes an output CRS."""
    # Use the archived PLY, without adding obj_info to the identity-bound
    # header or to the indexed texture comments. Ignore incidental mentions.
    object_declarations = [line.strip() for line in obj_info
                           if re.match(r"\s*(?:crs|coordinate[_ ]?system|epsg)\b", line, re.IGNORECASE)]
    declarations = []
    for comment in envelope["model"]["header"]["comments"] + object_declarations:
        if not _CRS_COMMENT.search(comment):
            continue
        epsg = re.search(r"EPSG\s*[:=]?\s*(\d{3,8})", comment, re.IGNORECASE)
        declarations.append("EPSG:" + epsg.group(1) if epsg else comment)
    return "; ".join(dict.fromkeys(declarations))


def _transformed_ply(source, destination, transform, envelope, texture_comments, scales, rotations,
                     cancelled=None, progress=None):
    _cancel(cancelled)
    try:
        with _CancellableIO(source, "rb", cancelled) as raw:
            with io.BufferedReader(raw, buffer_size=4 * 1024 * 1024) as stream:
                # This PLY lives inside the transaction's staging directory.
                # A mapping held by an exception traceback would keep original.ply
                # locked during Windows rollback, hiding cancellation/validation
                # errors. Use the bounded cancellable reader for that platform.
                ply = PlyData.read(stream, mmap=False) if os.name == "nt" else PlyData.read(stream)
    except (OSError, ValueError, TypeError) as error:
        _cancel(cancelled)
        _fail("model_scale_invalid_ply", error)
    transform = _similarity(transform)
    scale, rotation, translation = transform["s"], np.asarray(transform["R"]), np.asarray(transform["t"])
    rotated = not np.allclose(rotation, np.eye(3), rtol=0., atol=1e-12)
    gaussian = bool(scales)
    # Header inspection records all comments in file order, whereas plyfile
    # stores global and element-local comments separately. Keep that order for
    # the already-hashed texture comment indexes; never guess a replacement.
    ordered_comments = list(ply.comments)
    for element in ply.elements:
        ordered_comments.extend(element.comments)
    if [value.strip() for value in ordered_comments] != envelope["model"]["header"]["comments"]:
        _fail("model_scale_header_comment_layout_changed")
    comment_index = 0

    def transformed_comments(values):
        nonlocal comment_index
        result = []
        for value in values:
            original_index = comment_index
            comment_index += 1
            if original_index in texture_comments:
                result.append("TextureFile " + texture_comments[original_index])
            elif not _transform_metadata_comment(value):
                result.append(value)
        return result

    comments = transformed_comments(ply.comments)
    elements = []
    for element in ply.elements:
        element.comments = transformed_comments(element.comments)
        data = element.data
        names = data.dtype.names
        is_vertex = element.name == "vertex"
        normals = _normal_fields(element, rotated) if rotated else ()
        if normals is None or any(data.dtype[name].kind not in "fiu" for name in normals):
            _fail("model_scale_incomplete_normals", element.name)
        directions = [normals] if normals else []
        if rotated and element.name in ("vertex", "face"):
            # Match recorded PLY directions. Partial or non-floating custom
            # properties are not a supported tangent vector.
            for fields in (("tangent_x", "tangent_y", "tangent_z"),
                           ("bitangent_x", "bitangent_y", "bitangent_z")):
                if all(name in names and data.dtype[name].kind == "f" for name in fields):
                    directions.append(fields)
        if not is_vertex and not directions:
            elements.append(element)
            continue
        covariance = _covariance_fields(names) if is_vertex else None
        if is_vertex and gaussian:
            if any(data.dtype.fields[name][0].kind != "f" for name in scales):
                _fail("model_scale_invalid_gaussian_scales")
            if rotated and not all(name in names for name in rotations):
                _fail("model_scale_missing_gaussian_rotation")
        positions = _position_fields(names) if is_vertex else ()
        if positions is None or any(data.dtype[name].kind not in "fiu" for name in positions):
            _fail("model_scale_missing_xyz")
        promoted = set(positions)
        if is_vertex and gaussian and rotated:
            # A valid integral identity quaternion needs fractional components
            # after rotation. Integer storage would truncate them to zero.
            promoted.update(name for name in rotations if data.dtype[name].kind in "iu")
        promoted.update(normals)
        if covariance:
            promoted.update(covariance)
        changed = np.empty(len(data), dtype=[(name, "f8" if name in promoted else data.dtype.fields[name][0]) for name in names])
        for name in names:
            changed[name] = data[name]
        for start in range(0, len(changed), 65536):
            _cancel(cancelled)
            block = changed[start:start + 65536]
            if is_vertex:
                xyz = np.stack([block[name] for name in positions], axis=1)
                xyz = scale * (xyz @ rotation.T) + translation
                if not np.isfinite(xyz).all():
                    _fail("model_scale_nonfinite_geometry")
                for index, name in enumerate(positions):
                    block[name] = xyz[:, index]
                for name in scales:
                    if not np.isfinite(block[name]).all():
                        _fail("model_scale_nonfinite_gaussian")
                    np.add(block[name], math.log(scale), out=block[name], dtype=np.float64)
                if rotated and gaussian:
                    values = _rotate_quaternions(np.stack([block[name] for name in rotations], axis=1), rotation)
                    for index, name in enumerate(rotations):
                        block[name] = values[:, index]
                if covariance:
                    values = np.stack([block[name] for name in covariance], axis=1)
                    matrix = np.zeros((len(block), 3, 3), dtype=np.float64)
                    matrix[:, 0, 0], matrix[:, 0, 1], matrix[:, 0, 2] = values[:, 0], values[:, 1], values[:, 2]
                    matrix[:, 1, 0], matrix[:, 1, 1], matrix[:, 1, 2] = values[:, 1], values[:, 3], values[:, 4]
                    matrix[:, 2, 0], matrix[:, 2, 1], matrix[:, 2, 2] = values[:, 2], values[:, 4], values[:, 5]
                    matrix = scale * scale * (rotation @ matrix @ rotation.T)
                    if not np.isfinite(matrix).all():
                        _fail("model_scale_nonfinite_covariance")
                    for name, pair in zip(covariance, ((0, 0), (0, 1), (0, 2), (1, 1), (1, 2), (2, 2))):
                        block[name] = matrix[:, pair[0], pair[1]]
            for fields in directions:
                values = np.stack([block[name] for name in fields], axis=1) @ rotation.T
                if not np.isfinite(values).all():
                    _fail("model_scale_nonfinite_normals" if fields == normals else "model_scale_nonfinite_geometry")
                for index, name in enumerate(fields):
                    if block.dtype[name].itemsize == 4 and np.any(np.abs(values[:, index]) > np.finfo(np.float32).max):
                        _fail("model_scale_nonfinite_geometry")
                    block[name] = values[:, index]
            _emit(progress, "transform_model", min(start + len(block), len(changed)), len(changed))
        # Preserve list count/value types so face topology and UVs are not
        # silently rewritten into a different integer/float convention.
        list_types = {property.name: property.len_dtype for property in element.properties if hasattr(property, "len_dtype")}
        value_types = {property.name: property.val_dtype for property in element.properties if hasattr(property, "len_dtype")}
        elements.append(PlyElement.describe(changed, element.name, len_types=list_types, val_types=value_types,
                                            comments=element.comments))
    comments.extend(["units m", "gsw_coordinate_frame metric"])
    _cancel(cancelled)
    with _CancellableIO(destination, "xb", cancelled) as raw:
        with io.BufferedWriter(raw, buffer_size=4 * 1024 * 1024) as stream:
            PlyData(elements, text=False, byte_order="<", comments=comments,
                    obj_info=[value for value in ply.obj_info if not _transform_metadata_comment(value)]).write(stream)
    _cancel(cancelled)
    return _input_declared_crs(envelope, ply.obj_info)


def _archive_coordinate_references(source, original, record, digest, cancelled, progress):
    # Check the exact metadata copied into staging. A coordinate export's
    # camera filename is relative to that record, even after renaming the PLY.
    if record.get("quality_reference") is not None:
        _fail("quality_mip_sidecar_required")
    if record.get("schema") != "gsw.coordinate_export/1":
        return
    if record.get("output_sha256", digest) != digest:
        _fail("model_scale_sidecar_hash_mismatch")
    try:
        camera = _validate_camera_reference(source, record, digest)
    except FileNotFoundError:
        _fail("camera_scale_export_camera_reference_missing")
    if camera is not None:
        _copy_file(camera, original.parent / camera.name, record["camera_reference"]["sha256"], cancelled, progress)
    if record.get("export_version", 1) >= 3:
        _validate_assets(original, record)


def create_scaled_model_version(model, request, output_directory, expected_identity=None, cancelled=None, progress=None,
                                expected_solution_sha256=None):
    """Publish a fresh physical PLY or an explicit unbaked transform manifest."""
    source = _source_file(model)
    destination = _new_directory(output_directory, source)
    estimated = estimate_model_scale_constraints(source, request, expected_identity, cancelled, progress)
    envelope, solution = estimated["envelope"], estimated["solution"]
    if expected_solution_sha256 is not None and solution["solution_sha256"] != expected_solution_sha256:
        _fail("scale_constraints_solution_mismatch")
    if solution["independent_checks"]["status"] == "fail":
        _fail("model_scale_independent_checks_failed")
    rotated = not np.allclose(solution["source_to_metric"]["R"], np.eye(3), rtol=0., atol=1e-12)
    scales, rotations, directional = _gaussian_layout(envelope["model"], for_export=True)
    representation = "transform_manifest" if rotated and directional else "baked_model"
    # Model-only versions cannot rebind Full Mip filter provenance to a
    # renamed original or a newly scaled PLY. Never issue an orphan marker.
    quality = source.with_suffix(".quality.json")
    if quality.exists() or quality.is_symlink():
        _fail("model_scale_unsupported_sidecar", quality.name)
    if any(value.startswith("GSW_QUALITY_REQUIRES_SIDECAR ") for value in envelope["model"]["header"]["comments"]):
        _fail("quality_mip_sidecar_required")
    with atomic_sibling_directory(destination) as temporary:
        original = temporary / "source/original.ply"
        _copy_file(source, original, envelope["model"]["sha256"], cancelled, progress)
        texture_comments, owned_assets, copied_texture_paths = {}, [], set()
        for index, texture in enumerate(envelope["model"]["textures"]):
            path = source.parent / texture["relative_path"]
            # The exact independent source copy remains usable with its
            # original relative texture names; the output gets safe names.
            if texture["relative_path"] not in copied_texture_paths:
                _copy_file(path, temporary / "source" / texture["relative_path"], texture["sha256"], cancelled, progress)
                copied_texture_paths.add(texture["relative_path"])
            output_name = "assets/texture-" + str(index) + "-" + texture["sha256"][:12] + path.suffix.lower()
            _copy_file(path, temporary / output_name, texture["sha256"], cancelled, progress)
            texture_comments[texture["comment_index"]] = output_name
            owned_assets.append(dict(texture, output_path=output_name))
        source_sidecar = envelope["model"]["sidecar"]
        prior = None
        if source_sidecar:
            _copy_file(source.with_suffix(".camera-scale.json"), temporary / "source/original.camera-scale.json",
                       source_sidecar["sha256"], cancelled, progress)
            from native.backend.camera_dataset import _read_json
            prior = _read_json(original.with_suffix(".camera-scale.json"))
            _archive_coordinate_references(source, original, prior, envelope["model"]["sha256"], cancelled, progress)
        lineage = copy.deepcopy(prior.get("lineage", [])) if prior and prior.get("schema") == "gsw.model_scale_export/1" else []
        if not isinstance(lineage, list) or len(lineage) >= 8:
            _fail("model_scale_lineage_depth_exceeded")
        lineage.append({"input_data_identity": envelope["data_identity"], "model_sha256": envelope["model"]["sha256"],
                        "sidecar_sha256": source_sidecar["sha256"] if source_sidecar else None})
        _write_json(envelope, temporary / "source/input_descriptor.json")
        _write_json(request, temporary / "constraints.json")
        _write_json(solution, temporary / "solution.json")
        descriptor_hash = _hash(temporary / "source/input_descriptor.json", cancelled)
        scale = {"status": "independently_checked" if solution["independent_checks"]["status"] == "pass" else "constraint_derived",
            "source_unit": "source_units", "meters_per_unit": solution["source_to_metric"]["s"], "canonical_unit": "m",
            "verification_origin": "gsw_replay_verified", "evidence": [{"kind": "scale_constraints",
                "input_data_identity": envelope["data_identity"], "solution_sha256": solution["solution_sha256"],
                "scope": solution["scope"], "model_geometry_accuracy": "not_measured"}],
            "derivation": {"schema": "gsw.scale_derivation/1", "input_kind": "model",
                "input_data_identity": envelope["data_identity"], "input_manifest": {
                    "path": "source/input_descriptor.json", "sha256": descriptor_hash},
                "request": copy.deepcopy(request), "solution": copy.deepcopy(solution), "lineage": lineage}}
        applied = dict(solution["source_to_metric"], applied=representation == "baked_model")
        transform_record = {"schema": "gsw.model_scale_transform/1", "representation": representation,
            "input_model": "source/original.ply", "transform": applied,
            "appearance_rotation": "not_baked" if representation == "transform_manifest" else "DC_only" if rotated else "unchanged",
            "reason": "directional_sh_rotation_unsupported" if representation == "transform_manifest" else "supported_positive_similarity",
            "solution_sha256": solution["solution_sha256"], "model_geometry_accuracy": "not_measured"}
        transform_digest = _write_json(transform_record, temporary / "transform.json")
        sidecar_digest = None
        output = temporary / "scaled.ply"
        if representation == "baked_model":
            # Bake exactly the verified bytes retained alongside this version.
            # The live source can change and revert between the two identity checks.
            input_crs = _transformed_ply(original, output, applied, envelope, texture_comments, scales, rotations,
                                         cancelled, progress)
            sidecar = {"schema": "gsw.model_scale_export/1", "ply_sha256": _hash(output, cancelled),
                "input_declared_crs": input_crs,
                "coordinate_frame": "metric", "input_model": {"sha256": envelope["model"]["sha256"],
                    "path": "source/original.ply", "coordinate_frame": "source", "data_identity": envelope["data_identity"]},
                "scale": scale, "solution_sha256": solution["solution_sha256"], "applied_transform": applied,
                "model_geometry_accuracy": "not_measured", "lineage": lineage, "textures": owned_assets,
                "representation": representation, "original_model_retained": True}
            sidecar_digest = _write_json(sidecar, output.with_suffix(".camera-scale.json"))
        version = {"schema": "gsw.model_scale_version/1", "representation": representation,
                   "input_data_identity": envelope["data_identity"], "scale": scale,
                   "model_path": "scaled.ply" if representation == "baked_model" else "",
                   "transform_path": "transform.json", "solution_path": "solution.json",
                   "model_geometry_accuracy": "not_measured", "lineage": lineage}
        manifest_digest = _write_json(version, temporary / "model-scale-version.json")
        inspect_model_scale_input(source, envelope["data_identity"], cancelled, progress)
        _cancel(cancelled)
        _new_directory(destination, source)
        os.rename(str(temporary), str(destination))
        from native.backend.camera_admission import scale_solution_summary
        summary = dict(model_scale_input_summary(envelope), representation=representation,
                       scale={key: copy.deepcopy(value) for key, value in scale.items() if key != "derivation"},
                       scaleDerivation=scale_solution_summary(solution),
                       modelPath=str(destination / "scaled.ply") if representation == "baked_model" else "")
        return {"versionPath": str(destination), "modelPath": summary["modelPath"], "summary": summary,
                "solution": solution, "manifestSha256": manifest_digest,
                "transformSha256": transform_digest, "sidecarSha256": sidecar_digest}
