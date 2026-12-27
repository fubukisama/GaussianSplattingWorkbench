"""Inspect synthetic fixed-camera input and prepared pixels. Run from a checkout without -O."""
import hashlib
import json
from pathlib import Path
import runpy
import struct
import tempfile
import zlib

import numpy as np
from PIL import Image, ImageCms, __version__ as pillow

# Reuse the worker invocation, original-byte checks and admission checks from RC42.
controls = runpy.run_path(str(Path(__file__).with_name("rc40-photo-orientation-2026-12-27.py")))
cd, ct = controls["cd"], controls["ct"]
WARNING = "camera_high_bit_depth_check_training_pixels"
SIZE = (12, 8)
SAMPLES = [(0x1211, 0x3480, 0x56fe), (0x12fe, 0x3400, 0x5680)]


def png16(channels):
    def chunk(name, data):
        return struct.pack(">I", len(data)) + name + data + struct.pack(">I", zlib.crc32(name + data))

    width, height = SIZE
    kind = {1: 0, 2: 4, 3: 2, 4: 6}[channels]
    header = struct.pack(">IIBBBBB", width, height, 16, kind, 0, 0, 0)
    pixels = [rgb[:1 if channels < 3 else 3] + ((0x80ff,) if channels % 2 == 0 else ()) for rgb in SAMPLES]
    row = b"".join(struct.pack(">" + "H" * channels, *p) for p in pixels) * (width // 2)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) +
            chunk(b"IDAT", zlib.compress((b"\0" + row) * height)) + chunk(b"IEND", b""))


def tiff16():
    # Little-endian, one uncompressed strip with three unsigned samples per pixel.
    width, height = SIZE
    pixels = b"".join(struct.pack("<HHH", *p) for p in SAMPLES) * (width * height // 2)
    bits_offset = 8 + 2 + 10 * 12 + 4
    entries = [(256, 4, 1, width), (257, 4, 1, height), (258, 3, 3, bits_offset),
               (259, 3, 1, 1), (262, 3, 1, 2), (273, 4, 1, bits_offset + 6),
               (277, 3, 1, 3), (278, 4, 1, height), (279, 4, 1, len(pixels)), (284, 3, 1, 1)]
    return (b"II" + struct.pack("<HIH", 42, 8, len(entries)) +
            b"".join(struct.pack("<HHII", *item) for item in entries) +
            struct.pack("<IHHH", 0, 16, 16, 16) + pixels)


def fixtures():
    rgb = (250, 120, 40)
    yield "rgb", Image.new("RGB", SIZE, rgb), {}, rgb, rgb
    yield "gray", Image.new("L", SIZE, 73), {}, (73,)*3, (73,)*3
    yield "gray-jpeg", Image.new("L", SIZE, 73), {}, (73,)*3, (73,)*3
    yield "rgb-tiff", Image.new("RGB", SIZE, rgb), {}, rgb, rgb
    yield "opaque", Image.new("RGBA", SIZE, rgb+(255,)), {}, rgb, rgb
    yield "half", Image.new("RGBA", SIZE, rgb+(128,)), {}, (125, 60, 20), (252, 187, 147)
    yield "clear", Image.new("RGBA", SIZE, rgb+(0,)), {}, (0,)*3, (255,)*3
    yield "la", Image.new("LA", SIZE, (85, 128)), {}, (42,)*3, (169,)*3
    yield "key", Image.new("RGB", SIZE, rgb), {"transparency": rgb}, (0,)*3, (255,)*3
    palette = Image.new("P", SIZE, 1)
    palette.putpalette([0, 0, 0, *rgb])
    yield "palette", palette, {"transparency": 1}, (0,)*3, (255,)*3
    profile = ImageCms.ImageCmsProfile(ImageCms.createProfile("sRGB")).tobytes()
    yield "icc", Image.new("RGB", SIZE, rgb), {"icc_profile": profile}, rgb, rgb
    yield "rgb16", png16(3), {}, (18, 52, 86), (18, 52, 86)
    yield "rgba16", png16(4), {}, (9, 26, 43), (136, 153, 170)
    yield "la16", png16(2), {}, (9,)*3, (136,)*3
    yield "rgb16-tiff", tiff16(), {}, (18, 52, 86), (18, 52, 86)
    yield "gray16", png16(1), {}, None, None
    yield "gray16-tiff", Image.new("I;16", SIZE, 4625), {}, None, None


def check(folder, label, photo, options, black, white):
    source = folder / "input"
    source.mkdir()
    suffix = ".tiff" if label.endswith("-tiff") else ".jpg" if label.endswith("-jpeg") else ".png"
    path = source / ("photo" + suffix)
    if isinstance(photo, bytes):
        path.write_bytes(photo)
    else:
        photo.save(path, **options)
    view = dict(image_path=path.name, width=12, height=8, K=controls["K"],
                pixel_coordinates="opencv_integer", c2w_opencv=np.eye(4).tolist())
    selected = source / "camera.json"
    selected.write_bytes(json.dumps({"schema": cd.SCHEMA, "views": [view]}).encode())
    init = dict(kind="random", count=8, seed=7, frame="source", bounds=[[-.1, -.1, 3.9], [.1, .1, 4.1]])
    final, warnings = controls["run"](folder, cameraInput=dict(adapter="auto", posePolicy="locked",
                                     sourcePath=str(selected), initialization=init))
    hashes = controls["exchange"].hashes
    before = hashes(final)
    report = ct.prepare_training_dataset(final, folder / "prepared", resolution=1)
    data = ct.load_prepared_training_dataset(report["manifestPath"], final)
    assert data["input_data_identity"] == cd.load_camera_dataset(final)["data_identity"]
    prepared, = data["views"]
    assert prepared["source_K"] == view["K"] and prepared["c2w_opencv"] == view["c2w_opencv"]
    assert prepared["training_size"] == list(SIZE) and prepared["training_K"] == prepared["K"]
    with Image.open(final / prepared["image_path"]) as im:
        if "icc_profile" in options:
            assert im.info["icc_profile"] == options["icc_profile"]
        mode = im.mode
        if black is None:
            try:
                ct.composite_training_image(im)
            except ValueError as exc:
                assert "eight-bit" in str(exc)
            else:
                raise AssertionError("Expected rejection of a 16-bit grayscale mode")
        else:
            for background, expected in ((False, black), (True, white)):
                values = np.asarray(ct.composite_training_image(im, background))
                assert values.dtype == np.uint8 and values.shape == (8, 12, 3)
                assert np.all(values == expected), (label, background, values[0, :2], expected)
    assert hashes(final) == before and path.read_bytes() == (final / path.name).read_bytes()
    return warnings, mode, (final / cd.MANIFEST_NAME).read_bytes()


def main():
    counts = {"controls": 0, "highDepth": 0, "advised": 0}
    differences = []
    digest = hashlib.sha256()
    for label, photo, options, black, white in fixtures():
        with tempfile.TemporaryDirectory() as tmp:
            warnings, mode, manifest = check(Path(tmp).resolve(), label, photo, options, black, white)
            high = "16" in label
            counts["highDepth" if high else "controls"] += 1
            counts["advised"] += int(WARNING in warnings)
            if warnings != ([WARNING] if high else []):
                differences.append(label)
            # LCMS creates a time-stamped ICC profile. Compare its bytes within a run only.
            if label != "icc":
                digest.update(manifest)
            print(json.dumps([label, mode, black, white, warnings]))
    print(json.dumps(dict(pillow=pillow, **counts, differences=differences, manifestSha256=digest.hexdigest())))
    return int(bool(differences))


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O")
    raise SystemExit(main())
