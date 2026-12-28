"""Transactional staging adapter for explicitly selected fixed-camera inputs.

Only referenced images/calibration/initialization are copied, never flattened,
hard-linked, resampled, solved or inferred from incidental directory contents.
Publication/rollback remain owned by gsw_worker's existing import transaction.
"""

import copy
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import stat
import struct
import sys
import threading
import unicodedata


_XML_ADAPTERS = ("metashape_xml", "metashape_xml_local")
_MANAGED_EXCHANGE_ADAPTERS = ("colmap", "blender_transforms", "research_json", "trajectory_dataset") + _XML_ADAPTERS


class _InputCancellation:
    """Nonblocking control-pipe polling; no stdin thread delays worker exit."""

    def __init__(self):
        self.cancelled = False
        self.descriptor = None
        self.pending = b""
        try:
            descriptor = sys.stdin.fileno()
            if os.name == "nt":
                import ctypes
                from ctypes import wintypes
                import msvcrt
                kernel = ctypes.WinDLL("kernel32", use_last_error=True)
                kernel.GetFileType.argtypes = [wintypes.HANDLE]
                kernel.GetFileType.restype = wintypes.DWORD
                kernel.PeekNamedPipe.argtypes = [wintypes.HANDLE, wintypes.LPVOID, wintypes.DWORD,
                                                wintypes.LPDWORD, wintypes.LPDWORD, wintypes.LPDWORD]
                kernel.PeekNamedPipe.restype = wintypes.BOOL
                handle = wintypes.HANDLE(msvcrt.get_osfhandle(descriptor))
                if kernel.GetFileType(handle) != 3:
                    return

                def available():
                    count = wintypes.DWORD()
                    if not kernel.PeekNamedPipe(handle, None, 0, None, ctypes.byref(count), None):
                        raise ctypes.WinError(ctypes.get_last_error())
                    return count.value
            else:
                import select

                def available():
                    return 256 if select.select([descriptor], [], [], 0)[0] else 0
            self.available = available
            self.descriptor = descriptor
        except (OSError, ValueError, AttributeError):
            pass

    def __call__(self):
        if self.cancelled:
            return True
        if self.descriptor is not None:
            try:
                for _ in range(16):
                    available = self.available()
                    if not available:
                        break
                    chunk = os.read(self.descriptor, min(256, available))
                    if not chunk:
                        self.descriptor = None
                        break
                    self.pending += chunk
                    while b"\n" in self.pending:
                        line, self.pending = self.pending.split(b"\n", 1)
                        if line.strip().lower() == b"cancel":
                            self.cancelled = True
                            return True
                    if len(self.pending) > 4096:
                        self.descriptor = None
                        break
            except (OSError, ValueError):
                self.descriptor = None
        return self.cancelled


def _reparse(path):
    try:
        metadata = os.lstat(path)
    except FileNotFoundError:
        return False
    return stat.S_ISLNK(metadata.st_mode) or bool(getattr(metadata, "st_file_attributes", 0)
                                               & getattr(stat, "FILE_ATTRIBUTE_REPARSE_POINT", 0x400))


def _reference(root, relative):
    if not isinstance(relative, str) or "\\" in relative or ":" in relative or "\x00" in relative:
        raise ValueError("Invalid fixed-camera relative path")
    path = PurePosixPath(relative)
    if not relative or path.is_absolute() or ".." in path.parts:
        raise ValueError("Fixed-camera path leaves its dataset")
    target = root.joinpath(*path.parts)
    try:
        target.resolve().relative_to(root.resolve())
    except ValueError as error:
        raise ValueError("Fixed-camera path leaves its dataset") from error
    return target


_DEVICE = re.compile(r"(?:CON|PRN|AUX|NUL|CLOCK\$|CONIN\$|CONOUT\$|COM[1-9¹²³]|LPT[1-9¹²³])(?:\.|$)", re.I)
_SPECIAL = re.compile(r'[<>:"|?*\\\x00-\x1f]')


def _portable_key(part):
    # Match PortableProject's NFC + simple case folding. Full case folding
    # would also collapse otherwise distinct names such as Straße and STRASSE.
    part = unicodedata.normalize("NFC", part)
    folded = part.casefold()
    if len(folded) == len(part):
        return folded
    return "".join(c.casefold() if len(c.casefold()) == 1 else
                   c.lower() if len(c.lower()) == 1 else c for c in part)


def _claim_output(directory, relative, error_code):
    """Reserve one managed file, comparing sibling names without rewriting them."""
    from native.backend.camera_dataset import CameraDatasetError
    parts = relative.split("/")
    for index, part in enumerate(parts):
        if (not part or part.endswith((" ", ".")) or _SPECIAL.search(part) or _DEVICE.match(part)):
            raise CameraDatasetError(error_code, relative)
        key = _portable_key(part)
        leaf = index == len(parts) - 1
        if key in directory:
            spelling, children = directory[key]
            if leaf or children is None or spelling != part:
                raise CameraDatasetError(error_code, relative)
        else:
            children = None if leaf else {}
            directory[key] = (part, children)
        directory = children


def _output(root, relative):
    path = _reference(root, relative)
    current = root
    for part in path.relative_to(root).parts:
        current = current / part
        if _reparse(current):
            raise ValueError("Fixed-camera managed output cannot traverse a reparse point")
    path.parent.mkdir(parents=True, exist_ok=True)
    return path


def _copy_verified(source, destination, expected_digest, cancelled):
    from native.backend.camera_dataset import CameraDatasetError
    if cancelled():
        raise CameraDatasetError("camera_import_cancelled")
    digest = hashlib.sha256()
    with source.open("rb") as incoming, destination.open("xb") as outgoing:
        for block in iter(lambda: incoming.read(1024 * 1024), b""):
            if cancelled():
                raise CameraDatasetError("camera_import_cancelled")
            digest.update(block)
            outgoing.write(block)
        outgoing.flush()
        os.fsync(outgoing.fileno())
    if digest.hexdigest() != expected_digest:
        raise ValueError("Source bytes changed during fixed-camera import: " + str(source))
    if os.path.samefile(source, destination):
        raise ValueError("Fixed-camera import requires an independent image copy")
    return destination.stat().st_size


def validate_camera_input(config):
    value = config.get("cameraInput")
    if not isinstance(value, dict) or not value:
        raise ValueError("cameraInput must be a nonempty object")
    if value.get("posePolicy", "locked") != "locked":
        raise ValueError("Fixed-camera import requires posePolicy=locked; no SfM fallback is available")
    adapter = value.get("adapter", "auto")
    if adapter not in ("auto", "blender_transforms", "colmap", "generic_json", "research_json", "trajectory_dataset") + _XML_ADAPTERS:
        raise ValueError("Unsupported fixed-camera input adapter")
    source = Path(str(value.get("sourcePath") or ""))
    if not source.is_absolute() or not source.exists() or not (source.is_file() or source.is_dir()):
        raise ValueError("Fixed-camera sourcePath must be an existing absolute file or directory")
    if adapter in _XML_ADAPTERS:
        if not source.is_file() or source.suffix.lower() != ".xml":
            raise ValueError("camera_metashape_xml_file_required")
        if set(value) - {"adapter", "sourcePath", "posePolicy", "normalization", "initialization",
                         "scale", "splitByPath"}:
            raise ValueError("camera_metashape_unsupported: cameraInput")
    if "splitByPath" in value:
        splits = value["splitByPath"]
        if (adapter not in ("colmap",) + _XML_ADAPTERS or not isinstance(splits, dict) or not splits
                or any(split not in ("train", "val", "test") for split in splits.values())):
            raise ValueError("camera_invalid_split")
    final = (Path(config["datasetRoot"]) / config["scene"]).resolve()
    try:
        source.resolve().relative_to(final)
    except ValueError:
        pass
    else:
        raise ValueError("An import must not overwrite the selected fixed-camera source dataset")
    for name in ("scale", "normalization", "initialization"):
        if name in value and not isinstance(value[name], dict):
            raise ValueError("cameraInput.{} must be an object".format(name))
    return value


def _selected_adapter(source, adapter):
    """Keep a selected manifest from silently importing adjacent Blender views."""
    if adapter not in ("auto", "blender_transforms") or not source.is_file():
        return adapter
    from native.backend import camera_dataset
    selected = source.resolve()
    if adapter == "auto":
        if not selected.name.startswith("transforms_"):
            return adapter
        if selected.suffix.lower() == ".json":
            schema = camera_dataset._read_json(selected).get("schema")
            if schema == camera_dataset.SCHEMA:
                return "generic_json"
            if schema == "gsw.trajectory_dataset/1":
                return "trajectory_dataset"
    # The Blender reader consumes only these files in the selected directory.
    if Path(selected.name) not in (Path("transforms_train.json"), Path("transforms_val.json"),
                                    Path("transforms_test.json")):
        raise camera_dataset.CameraDatasetError("camera_invalid_manifest", selected.name)
    return "blender_transforms"


def _check_metric_lens(archive, cancelled):
    # The metric JSON adapter reads K and poses, but its normalized views
    # no longer carry explicit lens restrictions. Check the verified copy
    # before publishing it as an undistorted pinhole dataset.
    from native.backend import camera_dataset
    for camera in camera_dataset._read_json(archive).get("cameras", ()):
        if cancelled():
            raise camera_dataset.CameraDatasetError("camera_import_cancelled")
        if camera.get("projection_model", "PINHOLE") not in ("PINHOLE", "SIMPLE_PINHOLE"):
            raise camera_dataset.CameraDatasetError("camera_unsupported_projection", archive.name)
        distortion = camera.get("distortion", [])
        if (camera.get("undistorted", True) is not True or not isinstance(distortion, list)
                or any(camera_dataset._number(x, "distortion") != 0. for x in distortion)):
            raise camera_dataset.CameraDatasetError("camera_unsupported_distortion", archive.name)


def _image_advisories(path, check_orientation):
    """Read the verified copy's header without decoding or changing pixels."""
    from PIL import Image
    with path.open("rb") as stream, Image.open(stream) as image:
        if image.format == "TIFF":
            # Read BitsPerSample and orientation before decoding can remove tag 274.
            bits = image.tag_v2.get(258, ())
            if not isinstance(bits, (tuple, list)):
                bits = (bits,)
            return (check_orientation and image.tag_v2.get(274, 1) != 1,
                    any(isinstance(value, int) and value > 8 for value in bits))
        # Without a header eXIf chunk, PNG getexif() can decode the full raster.
        orientation = False
        if check_orientation and image.info.get("exif"):
            try:
                orientation = image.getexif().get(274, 1) != 1
            except (OSError, ValueError, TypeError, SyntaxError, EOFError, struct.error):
                # Optional metadata is inconclusive. Keep the usual dataset validation.
                orientation = True
        # Pillow can report RGB or RGBA for 16-bit PNGs. Read the source IHDR depth.
        high_depth = False
        if image.format == "PNG":
            stream.seek(24)
            high_depth = stream.read(1) == b"\x10"
        return orientation, high_depth


def camera_dataset_info(dataset, metadata_path="camera_dataset.json"):
    """Presentation-only summary; no preview or metric-accuracy claim."""
    from native.backend.camera_admission import camera_dataset_summary
    return camera_dataset_summary(dataset, metadata_path)


class CameraImportService:
    """Fits the existing import staging/status seam without a compute backend."""

    def __init__(self, config):
        self.config = config
        self.camera_input = validate_camera_input(config)
        self.DATASETS_DIR = Path(config["datasetRoot"])
        self._snapshot = None
        self._lock = threading.Lock()
        self._job_id = None
        self._cancel = _InputCancellation()

    def _update(self, **values):
        with self._lock:
            self._snapshot.update(values)

    def import_job_snapshot(self, job_id):
        with self._lock:
            if job_id != self._job_id or self._snapshot is None:
                raise ValueError("Import job not found")
            return dict(self._snapshot)

    def save_path_dataset(self, request):
        from native.backend import camera_dataset
        self._job_id = request["import_job_id"]
        with self._lock:
            self._snapshot = {"status": "running", "stage": "preparing", "total_files": 0,
                              "processed_files": 0, "total_videos": 0, "saved_images": 0,
                              "image_count": 0, "error": ""}
        try:
            selected = self.camera_input
            # Preserve the selected path until the trajectory reader has
            # checked the manifest and its root for reparse points.
            source = Path(selected["sourcePath"])
            adapter = _selected_adapter(source, selected.get("adapter", "auto"))
            options = {name: copy.deepcopy(selected[name]) for name in ("scale", "normalization", "initialization")
                       if name in selected}
            options["pose_policy"] = "locked"
            if "splitByPath" in selected:
                options["split_by_path"] = selected["splitByPath"]
            # Import-only dispatch. The canonical reader and training source
            # fingerprints remain identical for existing jobs.
            if adapter in _XML_ADAPTERS:
                from native.worker.metashape_xml import load_export
                dataset = load_export(source, adapter, options, self._cancel)
            else:
                dataset = camera_dataset.load_camera_dataset(source, adapter=adapter, options=options,
                                                             cancelled=self._cancel)
            if "splitByPath" in selected:
                actual = {view["image_path"]: view["split"] for view in dataset["views"]}
                if actual != selected["splitByPath"]:
                    raise camera_dataset.CameraDatasetError("camera_split_membership_mismatch")
            source = source.resolve()
            source_root = camera_dataset.camera_dataset_root(source, adapter=adapter)
            destination = self.DATASETS_DIR / request["scene"]
            if destination.exists() or _reparse(destination):
                raise ValueError("Fixed-camera import staging must be a new owned directory")
            if destination.parent.resolve() != self.DATASETS_DIR.resolve():
                raise ValueError("Fixed-camera import staging leaves the managed dataset root")
            destination.mkdir()
            metadata = (camera_dataset.MANIFEST_NAME, "camera_dataset_info.json",
                        "source/metadata_manifest.json", ".gsw-name.json")
            path_error = ("trajectory_invalid_path" if dataset["source"].get("adapter") == "trajectory_dataset"
                          else "camera_invalid_output_path")
            paths = {}
            for name in metadata:
                _claim_output(paths, name, path_error)

            def output(relative):
                _claim_output(paths, relative, path_error)
                return _output(destination, relative)

            final = (self.DATASETS_DIR / self.config["scene"]).resolve()
            replacing = final.exists()

            # A manifest outside the scene can reference files in the directory
            # publication will replace. Protect the actual input after archive lookup.
            def protect_input(path):
                if replacing and (final in path.parents or final in path.resolve().parents):
                    relative = path.relative_to(source_root).as_posix()
                    raise camera_dataset.CameraDatasetError("camera_invalid_output_path", relative)

            def copy_input(path, target, digest):
                protect_input(path)
                return _copy_verified(path, target, digest, self._cancel)

            records, copied = [], set()
            check_orientation = high_depth = False
            self._update(stage="copying_images", total_files=len(dataset["views"]))
            for view in dataset["views"]:
                relative = view["image_path"]
                source_image = _reference(source_root, relative)
                target = output(relative)
                byte_size = copy_input(source_image, target, view["sha256"])
                need_orientation = not check_orientation and adapter not in _XML_ADAPTERS
                if need_orientation or not high_depth:
                    orientation_warning, depth_warning = _image_advisories(target, need_orientation)
                    check_orientation |= orientation_warning
                    high_depth |= depth_warning
                copied.add(relative)
                records.append({"kind": "image", "viewId": view["view_id"], "split": view["split"],
                                "relativePath": relative, "trainingPath": relative,
                                "sourcePath": str(source_image), "sha256": view["sha256"],
                                "byteSize": byte_size, "archiveMode": "copy", "sourceUnchanged": True})
                self._update(saved_images=len(records), image_count=len(records), processed_files=len(records),
                             current_file=relative)
            initialization = dataset["initialization"]
            if initialization["kind"] != "random":
                relative = initialization["path"]
                if relative in copied:
                    raise ValueError("Initialization path conflicts with an image path")
                copy_input(_reference(source_root, relative), output(relative), initialization["sha256"])
                copied.add(relative)
            elif replacing and initialization.get("reason") == "empty_sfm_sparse":
                # Empty point tables are read but not copied. A relocated managed
                # dataset may legitimately have only the old provenance record.
                unused = initialization.get("unused_source")
                if isinstance(unused, dict) and unused.get("path"):
                    table = _reference(source_root, unused["path"])
                    if table.is_file():
                        protect_input(table)
            # Reimporting a fitted version requires its replayable ancestry,
            # not merely its derived status strings or a cached summary.
            for record in camera_dataset.scale_derivation_archive_records(dataset):
                relative = record["path"]
                if relative in copied:
                    raise ValueError("Scale ancestry path conflicts with an image or initialization")
                copy_input(_reference(source_root, relative), output(relative), record["sha256"])
                copied.add(relative)
            from native.backend.initialization import initialization_reference_records
            for record in initialization_reference_records(dataset, source_root, self._cancel):
                relative = record["path"]
                if relative in copied:
                    if camera_dataset._hash(_output(destination, relative), self._cancel) != record["sha256"]:
                        raise ValueError("Conflicting initialization reference")
                    continue
                copy_input(_reference(source_root, relative), output(relative), record["sha256"])
                copied.add(relative)
            # Archive calibration bytes separately from the canonical manifest.
            # A generic source may itself be named camera_dataset.json.
            source_files = copy.deepcopy(dataset["source"].get("files", []))
            selected_relative = source.relative_to(source_root).as_posix() if source.is_file() else None
            if source.is_file() and not any(record.get("path") == selected_relative for record in source_files):
                source_files.append({"path": selected_relative,
                                     "sha256": camera_dataset._hash(source, self._cancel)})
            calibration_records = []
            # A managed copy keeps the original relative paths in its identity,
            # but the actual calibration bytes live under source/camera_input.
            # Prefer a present input (even if stale: a mismatch must fail).
            managed_exchange = (dataset["source"].get("adapter") in _MANAGED_EXCHANGE_ADAPTERS
                                and adapter in ("auto", "generic_json")
                                and (source.is_dir() or source.name == camera_dataset.MANIFEST_NAME)
                                and (source_root / camera_dataset.MANIFEST_NAME).is_file())
            for record in source_files:
                relative = record["path"]
                source_file = _reference(source_root, relative)
                archived = "source/camera_input/" + relative
                if managed_exchange:
                    try:
                        source_file.lstat()
                    except FileNotFoundError:
                        source_file = _reference(source_root, archived)
                target = output(archived)
                copy_input(source_file, target, record["sha256"])
                if (adapter == "research_json" or (adapter == "auto" and relative == selected_relative
                        and dataset["source"].get("adapter") == "research_json")):
                    _check_metric_lens(target, self._cancel)
                calibration_records.append(dict(record, archivePath=archived))
            # Re-read the copied images/point cloud using the same protocol and
            # verify exact semantic identity before publishing the transaction.
            verified = camera_dataset.validate_camera_dataset(dataset, destination, cancelled=self._cancel)
            # Also catch aliases resolved only by the host filesystem before
            # publishing any metadata (including the worker's display name).
            for name in metadata:
                if (destination / name).exists():
                    raise camera_dataset.CameraDatasetError(path_error, name)
            camera_dataset.write_camera_dataset(verified, destination / camera_dataset.MANIFEST_NAME)
            info = camera_dataset_info(verified)
            # Import advisories must not affect canonical split independence.
            if check_orientation:
                info["warnings"].append("camera_exif_orientation_check_decoded_pixels")
            if high_depth:
                info["warnings"].append("camera_high_bit_depth_check_training_pixels")
            camera_dataset.write_camera_dataset(info, destination / "camera_dataset_info.json")
            manifest = {"version": 2, "kind": "fixed_camera_dataset", "files": records,
                        "cameraSources": calibration_records, "dataIdentity": verified["data_identity"],
                        "posePolicy": "locked", "normalizationAppliedToImages": False,
                        "sourcePath": str(source), "sourceRoot": str(source_root), "cameraDatasetInfo": info}
            camera_dataset.write_camera_dataset(manifest, destination / "source/metadata_manifest.json")
            if self._cancel():
                raise camera_dataset.CameraDatasetError("camera_import_cancelled")
            if check_orientation:
                print("[worker] Warning: Check EXIF orientation and verify calibration against decoded pixels "
                      "before training. Camera parameters are not adjusted for EXIF.", flush=True)
            if high_depth:
                print("[worker] Warning: High bit depth PNG or TIFF detected. Fixed-camera training uses 8-bit "
                      "image modes. Decoding may lose precision or leave an unsupported mode. "
                      "Check the decoded pixels before training. Original files are unchanged.", flush=True)
            result = {"image_count": len(dataset["views"]), "cameraDatasetInfo": info}
            self._update(status="done", stage="done", current_file="", **result)
            return result
        except Exception as error:
            cancelled = isinstance(error, camera_dataset.CameraDatasetError) and error.code == "camera_import_cancelled"
            self._update(status="cancelled" if cancelled else "failed", stage="cancelled" if cancelled else "failed",
                         error=str(error))
            raise
