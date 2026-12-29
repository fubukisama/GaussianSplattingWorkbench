"""Original CPU suites only, with the two undeclared optional plyfile users excluded."""
import sys
import unittest
sys.path.insert(0, ".")
suites = ["scripts.test_check_training_initialization", "scripts.test_initialization_view_report",
          "native.backend.tests.test_initialization", "native.worker.test_initialization",
          "native.worker.test_canonical_training"]
excluded = {"test_external_prior_outside_source_directory_survives_random_replacement_rescale_and_real_reimport",
            "test_explicit_point_cloud_is_hash_bound_and_remains_a_declared_geometry_prior"}


def cases(suite):
    for test in suite:
        if isinstance(test, unittest.TestSuite):
            yield from cases(test)
        elif test.id().split(".")[-1] in excluded:
            print("not selected (plyfile):", test.id())
        else:
            yield test


if __name__ == "__main__":
    group = unittest.TestSuite(cases(unittest.defaultTestLoader.loadTestsFromNames(suites)))
    result = unittest.TextTestRunner(verbosity=2).run(group)
    raise SystemExit(0 if result.wasSuccessful() else 1)
