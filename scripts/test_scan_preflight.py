# SPDX-License-Identifier: MIT
"""Exercise the public command with tiny synthetic files. PLY uses its existing dependencies."""
from contextlib import redirect_stdout
import hashlib
import json
from io import StringIO
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import scan_preflight as batch
from test_e57_station_preflight import sample
from test_las_coordinate_precision import COMPOUND, fixture, wkt
from test_ptx_station_preflight import BOTH


def wall():
    header = (b"ply\nformat binary_little_endian 1.0\ncomment units m\nelement vertex 2\n"
              b"property uchar red\nproperty float y\nproperty double x\nproperty float64 z\nend_header\n")
    return header + b"".join(struct.pack("<Bfdd", i, y, 500000.625, 125.125)
                             for i, y in enumerate((4200100.242, 4200100.237)))


class Batch(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)

    def put(self, name, data):
        path = self.root / name
        path.write_bytes(data)
        return path

    def snapshot(self):
        return {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in self.root.iterdir() if p.is_file()}

    def cli(self, *args, code=0, bare=False):
        before = self.snapshot()
        proc = subprocess.run([sys.executable, "-ISB" if bare else "-B", str(HERE / "scan_preflight.py"),
                               *map(str, args)], capture_output=True, encoding="utf-8", timeout=20)
        self.assertEqual(self.snapshot(), before)
        self.assertEqual(proc.returncode, code, proc.stdout + proc.stderr)
        self.assertNotIn("Traceback", proc.stderr)
        self.assertNotIn(str(self.root), proc.stdout + proc.stderr)
        self.assertNotIn("private", proc.stdout)
        return proc

    def test_mixed_declarations(self):
        output = self.cli(self.put("private.PLY", wall()), self.put("private.LaS", fixture(4, [wkt(COMPOUND)])),
                          self.put("private.PTX", BOTH), self.put("private.E57", sample()))
        self.assertEqual(output.stderr, "")
        for token in ("[1] PLY", "Y float32 · step=0.5 · step_mm=500.0", "[2] LAS",
                      "scale=0.002 offset=650000.125 · cm", "step_mm=0.25", "[3] PTX",
                      "仅核对首站头", "[4] E57", "9/68", "3234", "有效点数、单位、坐标系和测量精度未知"):
            self.assertIn(token, output.stdout)

    def test_ptx_scope_and_units(self):
        first = self.put("a.ptx", BOTH)
        second = self.put("b.ptx", BOTH)
        args = ("--summary", "en_US", "--ptx-full", "--confirm-cyclone-metres")
        output = self.cli(first, self.put("c.las", fixture()), *args, bare=True).stdout
        self.assertIn("valid 1 · missing 1", output)
        self.assertEqual(output.count("Metres confirmed by user"), 1)
        self.assertIn("unknown (missing)", output)
        for files, flags in [([first, second], args), ([first], args[-1:]), ([self.root / "c.las"], args)]:
            self.assertEqual(self.cli(*files, *flags, code=2).stdout, "")
        interrupted = self.put("short.ptx", BOTH.rsplit(b"\n", 2)[0] + b"\n")
        self.assertIn("仅核对首站头", self.cli(interrupted).stdout)
        problem = self.cli(interrupted, *args, code=2).stdout
        self.assertIn("unexpected_eof", problem)
        self.assertNotIn("Metres confirmed", problem)

    def test_compression_and_extent(self):
        prefix = fixture(laz_prefix=True)
        header = self.cli(self.put("grid.laz", prefix), code=2).stdout
        self.assertIn("payload=absent", header)
        self.assertIn("未解码", header)
        short = self.cli(self.put("cut.las", fixture()[:-1]), code=2).stdout
        self.assertIn("short_for_declared_count", short)
        for name, data in [("wrong.laz", fixture()), ("wrong.las", prefix)]:
            self.assertIn("压缩声明不符", self.cli(self.put(name, data), code=2).stdout)

    def test_mismatch_no_fallback(self):
        for name, data in [("a.ply", BOTH), ("b.las", sample()), ("c.e57", fixture()),
                           ("d.ptx", wall()), ("e.bin", BOTH), ("f.ptx", b"unrecognized format\n")]:
            with self.subTest(name=name):
                result = self.cli(self.put(name, data), code=2, bare=True)
                self.assertIn("需要核对", result.stdout)
                self.assertNotIn("1617", result.stdout)

    def test_no_directory_scan_and_continue(self):
        self.put("not-selected.e57", sample())
        folder = self.root / "private.ptx"
        folder.mkdir()
        out = self.cli(folder, self.root / "missing.ply", self.put("grid.las", fixture()),
                       "--summary", "ja_JP", code=2, bare=True)
        self.assertEqual(out.stdout.count("要確認"), 2)
        self.assertIn("[3] LAS", out.stdout)
        self.assertNotIn("E57", out.stdout)
        self.assertEqual(self.cli(code=2).stdout, "")

    def test_optional_ply_dependency(self):
        output = self.cli(self.put("a.ply", wall()), self.put("b.e57", sample()), code=2, bare=True)
        self.assertIn("plyfile", output.stdout)
        self.assertIn("9/68", output.stdout)

    def test_ascii_unknown_and_invalid(self):
        header = (b"ply\nformat ascii 1.0\ncomment unit m\nobj_info unit cm\nelement vertex 1\n"
                  b"property float x\nproperty float y\nproperty float z\nend_header\n")
        result = self.cli(self.put("a.ply", header + b"1.0000 2 3\n"), self.put("b.ply", header), code=2)
        self.assertIn("unknown (conflict)", result.stdout)
        self.assertEqual(result.stdout.count("step_mm=unknown"), 3)
        self.assertEqual(result.stdout.count("需要核对"), 1)

    def test_path_equivalence(self):
        # The batch command emits text. Compare JSON separately via each original tool.
        data = {"ply": wall(), "las": fixture(4, [wkt(COMPOUND)]), "ptx": BOTH, "e57": sample()}
        tools = ("ply_coordinate_precision", "las_coordinate_precision", "ptx_station_preflight",
                 "e57_station_preflight")
        paths = [("plain", "scan"), ("建筑", "测量"), ("調査", "スキャン"),
                 ("field data", "scan 1"), ("現場 A/测量 2", "北棟 [01] 点群")]
        reference = None
        for folder, stem in paths:
            with self.subTest(folder=folder):
                target = self.root / folder
                target.mkdir(parents=True)
                files = [target / f"{stem}.{ext}" for ext in data]
                for path, blob in zip(files, data.values()):
                    path.write_bytes(blob)
                outputs = []
                for name, path in zip(tools, files):
                    proc = subprocess.run([sys.executable, "-B", str(HERE / (name + ".py")), str(path)],
                                          capture_output=True, timeout=20)
                    self.assertEqual((proc.returncode, proc.stderr), (0, b""))
                    self.assertIsInstance(json.loads(proc.stdout), dict)
                    outputs.append(proc.stdout)
                for lang in ("zh_CN", "en_US", "ja_JP"):
                    proc = subprocess.run([sys.executable, "-B", str(HERE / "scan_preflight.py"),
                                           "--summary", lang, "--ptx-full", "--", *map(str, files)],
                                          capture_output=True, timeout=20)
                    self.assertEqual((proc.returncode, proc.stderr), (0, b""))
                    self.assertIn(b"9/68", proc.stdout)
                    outputs.append(proc.stdout)
                if reference is None:
                    reference = outputs
                self.assertEqual(outputs, reference)
                self.assertEqual(set(target.iterdir()), set(files))
                for path, blob in zip(files, data.values()):
                    self.assertEqual(hashlib.sha256(path.read_bytes()).digest(), hashlib.sha256(blob).digest())

    def test_quoted_names_and_bad_extension(self):
        bad = self.put("測量 01.ptx.txt", BOTH)
        good = self.put("-北棟 [02] 測量.ptx", BOTH)
        proc = subprocess.run([sys.executable, "-B", str(HERE / "scan_preflight.py"),
                               "--summary", "ja_JP", "--", bad.name, good.name], cwd=self.root,
                              capture_output=True, encoding="utf-8", timeout=20)
        self.assertEqual((proc.returncode, proc.stderr), (2, ""))
        self.assertIn("未対応の拡張子", proc.stdout)
        self.assertIn("[2] PTX", proc.stdout)
        self.assertIn("先頭のヘッダーのみ", proc.stdout)
        for path in (bad, good):
            self.assertNotIn(path.name, proc.stdout)
            self.assertEqual(path.read_bytes(), BOTH)

    def test_redirected_scan_text_is_utf8(self):
        ptx = self.put("private.ptx", BOTH)
        e57 = self.put("private.e57", sample())
        before = self.snapshot()
        # Use real CLI processes: -I would ignore the inherited stream encoding.
        cases = (
            ("scan_preflight", (ptx, e57), 0, "仅核对首站头"),
            ("scan_preflight", ("--summary", "ja_JP", e57), 0, "点データは未復号"),
            ("scan_preflight", ("--summary", "en_US", ptx), 0, "2×1 · 2 cells expected"),
            ("ptx_station_preflight", (ptx, "--summary", "zh_CN", "--full"), 0, "有效 1 · 缺测 1"),
            ("e57_station_preflight", (e57, "--summary", "ja_JP"), 0, "スキャン数 2、宣言レコード数 3234"),
            ("scan_preflight", ("--help",), 0, "只读预检"),
            ("ptx_station_preflight", ("--help",), 0, "默认只读首站头"),
            ("e57_station_preflight", ("--help",), 0, "只读核对 E57"),
            ("scan_preflight", ("--ptx-full", e57), 2, "未指定 PTX。"),
            ("ptx_station_preflight", (ptx, "--confirm-cyclone-metres"), 2, "--full が必要です"),
        )
        for name, args, code, expected in cases:
            with self.subTest(tool=name, expected=expected):
                command = [sys.executable, "-SB", str(HERE / (name + ".py")), *args]
                pipe = subprocess.run(command, capture_output=True, timeout=20,
                                      env=dict(os.environ, PYTHONIOENCODING="cp1252", PYTHONPATH=""))
                self.assertEqual(pipe.returncode, code, pipe.stderr)
                self.assertEqual(pipe.stdout if code else pipe.stderr, b"")
                text = (pipe.stderr if code else pipe.stdout).decode("utf-8")
                self.assertIn(expected, text)
                self.assertNotIn("private", text)
                with tempfile.TemporaryFile(dir=self.root) as target:
                    saved = subprocess.run(command, stdout=target, stderr=subprocess.PIPE, timeout=20,
                                           env=dict(os.environ, PYTHONIOENCODING="cp932", PYTHONPATH=""))
                    target.seek(0)
                    self.assertEqual((saved.returncode, target.read(), saved.stderr),
                                     (code, pipe.stdout, pipe.stderr))
        self.assertEqual(self.snapshot(), before)

    def test_keyboard_interrupt_stops_dispatch(self):
        first = self.put("a.ptx", BOTH)
        second = self.put("b.las", fixture())
        before, out = self.snapshot(), StringIO()
        with patch.object(batch.ptx, "review", side_effect=KeyboardInterrupt), redirect_stdout(out):
            self.assertEqual(batch.main([str(first), str(second)]), 130)
        self.assertNotIn("[2]", out.getvalue())
        self.assertIn("已取消", out.getvalue())
        self.assertEqual(self.snapshot(), before)


if __name__ == "__main__":
    unittest.main()
