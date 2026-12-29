"""Run the real CPU checkpoints and both evaluation adapters; skipped cases are not passes."""
import json
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[3]))
suite = unittest.TestSuite()
counts = {}
for module, minimum in (
    ("test_training_checkpoint_paths", 4),
    ("test_training_checkpoint", 1),
    ("test_two_dgs_adapter", 1),
    ("test_training_evaluation", 8),
    ("test_quality_training_lifecycle", 1),
):
    tests = unittest.defaultTestLoader.loadTestsFromName("native.worker." + module)
    counts[module] = tests.countTestCases()
    if counts[module] < minimum:
        raise RuntimeError("Missing tests for " + module)
    suite.addTests(tests)
result = unittest.TextTestRunner(verbosity=2).run(suite)
passed = result.wasSuccessful() and not result.skipped and result.testsRun == sum(counts.values())
report = {"modules": counts, "executed": result.testsRun, "skips": len(result.skipped),
          "passed": passed, "gpuTraining": False, "python": sys.version}
Path("checkpoint-path-evidence/cpu.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
if not passed:
    sys.exit(1)
