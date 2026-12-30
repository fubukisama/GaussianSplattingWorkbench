"""Real FFmpeg import and COLMAP input preparation, without running a solver."""
import contextlib
import hashlib
import io
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from unittest import mock

from PIL import Image

from native.backend import compute
from native.worker import gsw_worker


def snapshot(folder):
    return {p.relative_to(folder).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest()
            for p in folder.rglob("*") if p.is_file()}


@unittest.skipUnless(shutil.which("ffmpeg"), "requires a local FFmpeg with lavfi and MPEG-4")
class VideoImportTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name).resolve()
        self.source = self.root / "media"
        self.source.mkdir()
        self.dataset = self.root / "project/datasets/scene"
        self.dataset.mkdir(parents=True)
        (self.dataset / "original.txt").write_bytes(b"previous")
        self.env = mock.patch.dict(os.environ, {"FFMPEG_PATH": shutil.which("ffmpeg")})
        self.env.start()
        self.addCleanup(self.env.stop)

    def video(self, name, size="96x64", quality=4):
        path = self.source / name
        path.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run([shutil.which("ffmpeg"), "-nostdin", "-v", "error", "-f", "lavfi",
                        "-i", "testsrc2=s={}:r=8:d=2".format(size), "-threads", "1",
                        "-c:v", "mpeg4", "-g", "1", "-q:v", str(quality),
                        "-movflags", "+faststart", str(path)], check=True, timeout=15)
        return path

    def run_import(self, sources, expected=0, fps=2):
        config = dict(task="import", repositoryRoot=str(compute.ROOT), scene="scene",
                      projectRoot=str(self.dataset.parent.parent), datasetRoot=str(self.dataset.parent),
                      overwrite=True, fps=fps, files=[dict(path=str(p), name=p.name, size=p.stat().st_size)
                                                     for p in sources])
        before = snapshot(self.source)
        previous = snapshot(self.dataset)
        with contextlib.redirect_stdout(io.StringIO()) as log:
            result = gsw_worker.run_import(config)
        self.assertEqual(snapshot(self.source), before)
        self.assertEqual(result, expected, log.getvalue())
        self.assertEqual('"progressPercent":100' in log.getvalue(), expected == 0)
        self.assertFalse(list(self.dataset.parent.glob("gsw-import-*")))
        if expected:
            self.assertEqual(snapshot(self.dataset), previous)
            return
        manifest = self.dataset / "source/metadata_manifest.json"
        return json.loads(manifest.read_text(encoding="utf-8"))["files"]

    def test_photo_and_parallel_videos_have_disjoint_repeatable_frames(self):
        clips = [self.video("clip.mp4"), self.video("clip.mov", "64x48"),
                 self.video("folder/clip.mp4", "80x48"), self.video("clip_b.mp4", "72x48")]
        photos = [self.source / "clip_000000.jpg", self.source / "clip_trip.jpg"]
        for photo in photos:
            Image.new("RGB", (20, 10), "green").save(photo)
        expected = None
        for workers in ("1", "3"):
            with mock.patch.dict(os.environ, {"GS_VIDEO_EXTRACT_WORKERS": workers}):
                records = self.run_import(clips + photos)
            images = self.dataset / "images"
            actual = snapshot(images)
            self.assertEqual(len(actual), 18)
            for photo in photos:
                self.assertEqual((images / photo.name).read_bytes(), photo.read_bytes())
            for record, size in zip(records, [(96, 64), (64, 48), (80, 48), (72, 48)]):
                self.assertEqual(record["extractedFrames"], 4)
                self.assertEqual(record["extractionFps"], 2)
                stem = Path(record["archivePath"]).stem
                for i in range(4):
                    with Image.open(images / "{}_{:06d}.jpg".format(stem, i)) as frame:
                        frame.load()
                        self.assertEqual(frame.size, size)
            self.assertEqual(snapshot(compute.preserve_colmap_source_images(self.dataset)), actual)
            self.assertTrue(compute.dataset_has_mixed_image_dimensions(self.dataset))
            if expected is not None:
                self.assertEqual(actual, expected)
            expected = actual

    def test_truncated_after_valid_packets_rejects_whole_batch_and_can_retry(self):
        first, second = self.video("a.mp4"), self.video("b.mp4")
        original = second.read_bytes()
        second.write_bytes(original[:len(original) * 3 // 4])
        self.run_import([first, second], expected=1)
        second.write_bytes(original)
        self.run_import([first, second])
        self.assertEqual(len(snapshot(self.dataset / "images")), 8)

    def test_preservation_checks_archive_and_existing_input_before_use(self):
        clip, other = self.video("a.mp4"), self.video("b.mp4", quality=6)
        record, = self.run_import([clip])
        archive = self.dataset / record["archivePath"]
        original = clip.read_bytes()
        self.assertFalse(os.path.samefile(clip, archive))
        clip.write_bytes(b"edited later")
        self.assertEqual(archive.read_bytes(), original)
        archive.write_bytes(other.read_bytes().ljust(len(original), b"\0"))
        with self.assertRaisesRegex(RuntimeError, "source_frames_missing"):
            compute.preserve_colmap_source_images(self.dataset)
        self.assertFalse((self.dataset / "input").exists())
        archive.write_bytes(original)
        folder = compute.preserve_colmap_source_images(self.dataset)
        manifest = self.dataset / "source/metadata_manifest.json"
        metadata = json.loads(manifest.read_text(encoding="utf-8"))
        metadata["files"][0]["extractionFps"] = 2.5
        manifest.write_text(json.dumps(metadata), encoding="utf-8")
        with self.assertRaisesRegex(RuntimeError, "source_frames_missing"):
            compute.preserve_colmap_source_images(self.dataset)
        metadata["files"][0]["extractionFps"] = 2
        manifest.write_text(json.dumps(metadata), encoding="utf-8")
        shutil.copyfile(folder / "a_000001.jpg", folder / "a_000000.jpg")
        old = snapshot(self.dataset)
        with self.assertRaisesRegex(RuntimeError, "source_frames_missing"):
            compute.preserve_colmap_source_images(self.dataset)
        self.assertEqual(snapshot(self.dataset), old)

    def test_cancelled_source_preparation_cannot_publish_or_reset_cache(self):
        clip = self.video("a.mp4")
        self.run_import([clip])
        (self.dataset / "database.db").write_bytes(b"old cache")
        before = snapshot(self.dataset)
        job = {"cancel_requested": True, "log": []}
        with self.assertRaises(InterruptedError):
            compute.preserve_colmap_source_images(self.dataset, job)
        self.assertEqual(snapshot(self.dataset), before)
        self.assertFalse((self.dataset / "input").exists())
        self.assertFalse(list(self.dataset.glob(".colmap-source-*")))

    def test_recovery_cannot_silently_replace_a_selected_video(self):
        clip = self.video("clip.mp4")
        selected = self.dataset / clip.name
        shutil.copyfile(clip, selected)
        previous = snapshot(self.dataset)
        with self.assertRaisesRegex(ValueError, "overwrite a selected source"):
            self.run_import([selected])
        self.assertEqual(snapshot(self.dataset), previous)

    def test_invalid_rates_do_not_launch_extraction_or_replace_the_scene(self):
        clip = self.video("clip.mp4")
        for rate in (False, 0, -1, 0.19, 11, float("nan"), float("inf")):
            with self.subTest(rate=rate):
                self.run_import([clip], expected=1, fps=rate)

    def test_no_frames_is_failure_even_with_a_matching_photo(self):
        photo = self.source / "clip_trip.jpg"
        Image.new("RGB", (16, 16)).save(photo)
        self.run_import([photo, self.video("clip.mp4")], expected=1, fps=0.2)


class VideoOutputTests(unittest.TestCase):
    def test_incomplete_decoder_output_is_never_accepted_or_mixed_with_a_retry(self):
        for mode in ("gap", "zero", "partial", "empty", "corrupt", "unexpected", "mismatch"):
            with self.subTest(mode=mode), tempfile.TemporaryDirectory() as tmp:
                folder = Path(tmp)
                (folder / "clip_old.jpg").write_bytes(b"previous")
                before = snapshot(folder)

                def decoder(source, stage, fps):
                    if mode == "zero":
                        return 0
                    target = stage / ("clip_000001.jpg" if mode == "gap" else "clip_000000.jpg")
                    Image.new("RGB", (12, 10)).save(target)
                    if mode == "partial":
                        raise RuntimeError("decoder interrupted")
                    if mode == "empty":
                        target.write_bytes(b"")
                    if mode == "corrupt":
                        target.write_bytes(target.read_bytes()[:-16])
                    if mode == "unexpected":
                        (stage / "unexpected.jpg").write_bytes(b"extra")
                    return 2 if mode == "mismatch" else 1

                with mock.patch.object(compute, "extract_video_frames_with_ffmpeg", side_effect=decoder), \
                        mock.patch.object(compute, "extract_video_frames_with_cv2") as fallback, \
                        self.assertRaises((OSError, RuntimeError)):
                    compute.extract_video_frames(Path("clip.mp4"), folder, 2)
                fallback.assert_not_called()
                self.assertEqual(snapshot(folder), before)
                self.assertEqual(list(folder.iterdir()), [folder / "clip_old.jpg"])
