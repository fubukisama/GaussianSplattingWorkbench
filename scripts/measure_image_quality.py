# SPDX-FileCopyrightText: 2026 Gaussian Scene Workbench Contributors
# SPDX-License-Identifier: MIT
"""Measure explicit RGB8 reference/render pairs on CPU into a fresh JSON report.

No rendering, training, registration, resizing, model access or automatic
held-out claim. Progress is JSONL on stderr; stdout mirrors the new JSON file. Send
``cancel`` on stdin or Ctrl+C to cancel this owned helper. Exit 0=success,
2=invalid input/output/dependency, 3=cancelled. Existing files are never replaced.
"""
import argparse
import json
import os
from pathlib import Path
import signal
import sys
import threading

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from native.worker.image_quality_measurement import (
    MAX_REPORT_BYTES, _hash, _validate_manifest, measure_image_quality,
)


def _object(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError("Duplicate JSON key: " + key)
        result[key] = value
    return result


def _constant(value):
    raise ValueError("Nonstandard JSON number: " + value)


def _read(path):
    with Path(path).open("rb") as handle:
        contents = handle.read(MAX_REPORT_BYTES + 1)
    if len(contents) > MAX_REPORT_BYTES:
        raise ValueError("Measurement manifest exceeds 16 MiB")
    return json.loads(contents.decode("utf-8-sig"), object_pairs_hook=_object, parse_constant=_constant)


class _StdinCancellation:
    """Poll the owned input pipe without blocking computation or process exit."""
    def __init__(self, cancellation):
        self._cancellation = cancellation
        self._descriptor = None
        self._pending = b""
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
                if kernel.GetFileType(handle) != 3:  # FILE_TYPE_PIPE; console uses Ctrl+C instead.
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
            self._available = available
            self._descriptor = descriptor
        except (OSError, ValueError, AttributeError):
            pass  # No usable stdin; SIGINT and the desktop's owned-process cancel still work.

    def is_set(self):
        if self._cancellation.is_set():
            return True
        if self._descriptor is not None:
            try:
                # Bound each poll, including malformed/unterminated input. There
                # is no other stdin reader and no pending synchronous pipe I/O.
                for _ in range(16):
                    count = self._available()
                    if not count:
                        break
                    block = os.read(self._descriptor, min(count, 256))
                    if not block:
                        self._descriptor = None
                        break
                    self._pending += block
                    while b"\n" in self._pending:
                        line, self._pending = self._pending.split(b"\n", 1)
                        if line.strip().lower() == b"cancel":
                            self._cancellation.set()
                            return True
                    if len(self._pending) > 4096:
                        self._descriptor = None
                        break
            except (OSError, ValueError):
                self._descriptor = None
        return self._cancellation.is_set()


def _prepare_manifest(draft, base, output_dir, cancelled):
    """Fill only omitted digests on a validated copy. Never infer a camera or a split."""
    result = _validate_manifest(draft)
    result.setdefault("split", "unverified")
    base = Path(base).resolve()
    if not base.is_dir():
        raise ValueError("Measurement base directory is unavailable")
    # Relative paths cannot cross Windows drives or UNC shares. Rebase the
    # directory once; keep the user-supplied suffix (including symlink/..).
    prefix = None
    if base != output_dir:
        prefix = (base if base.drive.casefold() != output_dir.drive.casefold()
                  else Path(os.path.relpath(base, output_dir)))
    for view in result["views"]:
        pairing = view.get("pairing")
        if not isinstance(pairing, dict) or not all(isinstance(pairing.get(role), dict)
                                                    for role in ("reference", "render")):
            raise ValueError(f"View {view['id']!a} needs both camera records for preparation. "
                             "For unknown cameras omit pairing throughout and measure without --prepare-manifest.")
        for role in ("reference", "render", "mask"):
            if role not in view:
                continue
            record, key = (pairing, "mask_sha256") if role == "mask" else (pairing[role], "sha256")
            path = Path(view[role])
            if key not in record:
                source = (base / path).resolve()
                if not source.is_file():
                    raise ValueError(f"View {view['id']!a} requires a regular {role} file")
                record[key] = _hash(source, cancelled)
            if prefix is not None and not path.is_absolute():
                view[role] = str(prefix / path)
    return result


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--manifest", required=True)
    parser.add_argument("--output", required=True, help="New JSON file; existing destinations are refused")
    parser.add_argument("--base-dir", help="Original manifest directory for relative image paths")
    parser.add_argument("--prepare-manifest", action="store_true",
                        help="Fill missing SHA-256 fields on explicit paired views, run the full CPU check "
                             "and write a new v1 manifest instead of a report")
    args = parser.parse_args(argv)
    cancellation = threading.Event()
    input_cancellation = _StdinCancellation(cancellation)
    previous_signal = signal.getsignal(signal.SIGINT)
    signal.signal(signal.SIGINT, lambda signum, frame: cancellation.set())
    try:
        destination = Path(args.output)
        if destination.exists() or destination.is_symlink():
            raise ValueError("Measurement output must be a new file")
        manifest = _read(args.manifest)
        def progress(value):
            sys.stderr.write(json.dumps(value, separators=(",", ":"), ensure_ascii=True) + "\n")
            sys.stderr.flush()
        base = args.base_dir or Path(args.manifest).resolve().parent
        if args.prepare_manifest:
            output_dir = destination.resolve().parent
            manifest = _prepare_manifest(manifest, base, output_dir, input_cancellation.is_set)
            base = output_dir
        # The ordinary evaluator checks all digests (including supplied ones), both declarations
        # and the actual decoded snapshots before a prepared manifest can be published.
        report = measure_image_quality(manifest, base, progress=progress, cancelled=input_cancellation.is_set)
        result = manifest if args.prepare_manifest else report
        contents = json.dumps(result, sort_keys=True, separators=(",", ":"), ensure_ascii=True,
                              allow_nan=False) + "\n"
        if args.prepare_manifest and len(contents) > MAX_REPORT_BYTES:
            raise ValueError("Prepared manifest exceeds 16 MiB")
        if input_cancellation.is_set():
            raise InterruptedError("image_quality_measurement_cancelled")
        with destination.open("x", encoding="utf-8", newline="\n") as handle:
            handle.write(contents)
            handle.flush()
            os.fsync(handle.fileno())
        # stdout is an integrity-checked machine channel, not console text:
        # Windows TextIOWrapper would otherwise rewrite LF to CRLF, making
        # the actual pipe bytes differ from the newly written report file.
        sys.stdout.buffer.write(contents.encode("utf-8"))
        sys.stdout.buffer.flush()
        return 0
    except (InterruptedError, KeyboardInterrupt):
        sys.stderr.write('{"event":"cancelled"}\n')
        return 3
    except (OSError, ValueError, TypeError, RecursionError, ImportError) as error:
        sys.stderr.write("Image quality measurement failed: " + str(error) + "\n")
        return 2
    finally:
        signal.signal(signal.SIGINT, previous_signal)


if __name__ == "__main__":
    raise SystemExit(main())
