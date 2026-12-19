"""Same-allocation entry conditions for paired UI timing (no GUI in these controls)."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from check_admission import verify


def receipt(offset=0):
    # Exactly eight seconds at 64 Hz, with a QPC frequency of 10 MHz.
    stamps = [[i + 1, t, t, t // 10000, t - 150000]
              for i in range(513) for t in (10000000 + offset + i * 156250,)]
    return dict(schema="gsw.ui_performance_host/2", qualified=True, exitCode=0,
                sourceCommit="c" * 40, runId="17", attempt="1", job="paired-ui",
                runner="test-vm", probeSha256="a" * 64, windowsBuild="26100",
                generator="Visual Studio 17 2022", logicalProcessors=4,
                trace=dict(clock="dxgi-marker-vblank/1", qpcHz=10000000, reason="",
                           cooldownSeconds=30, completions=stamps,
                           windows=[dict(elapsedMs=1000, periodMs=15.625, refreshes=64,
                                         busyPercent=4) for _ in range(8)]))


class Admission(unittest.TestCase):
    def test_initial_rejection_blocks_build(self):
        before = receipt()
        before["qualified"] = False
        before["exitCode"] = 3
        before["trace"]["reason"] = "display_cadence"
        with self.assertRaises(ValueError):
            verify(before)

    def test_qualified_flag_cannot_hide_a_missed_interval(self):
        before = receipt()
        del before["trace"]["completions"][70]
        with self.assertRaises(ValueError):
            verify(before)

    def test_raw_clock_must_match_windows(self):
        before = receipt()
        before["trace"]["completions"][128][1] += 100000
        with self.assertRaises(ValueError):
            verify(before)

    def test_valid_initial_record(self):
        verify(receipt())

    def test_second_rejection_blocks_sampling(self):
        after = receipt(200000000)
        after["qualified"] = False
        with self.assertRaises(ValueError):
            verify(after, receipt())

    def test_no_other_machine_or_replayed_trace(self):
        before = receipt()
        with self.assertRaises(ValueError):
            verify(receipt(), before)
        for field in ("runner", "job", "runId", "attempt", "sourceCommit", "probeSha256", "generator"):
            with self.subTest(field=field), self.assertRaises(ValueError):
                verify(dict(receipt(200000000), **{field: "changed"}), before)

    def test_fresh_pair(self):
        verify(receipt(200000000), receipt())


if __name__ == "__main__":
    unittest.main()
