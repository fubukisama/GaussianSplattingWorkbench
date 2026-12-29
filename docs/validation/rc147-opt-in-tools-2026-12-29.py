# SPDX-License-Identifier: MIT
"""Repeat the RC144 synthetic handoff with the actual 2DGS diagnostic CLI."""
import json
from pathlib import Path
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from scripts.test_training_diagnostic_handoff import DiagnosticHandoff, inputs, sha, snapshot


def main():
    if not __debug__:
        raise SystemExit("Assertions required")
    check = DiagnosticHandoff()
    results = []
    for case, rc, status in (("control", 0, "geometry_pass_only"),
                             ("mask_swap", 0, "geometry_pass_only"),
                             ("missing_bounds", 2, "needs_input"),
                             ("stale_identity", 3, "not_checked"),
                             ("outside", 2, "rejected")):
        with tempfile.TemporaryDirectory() as work:
            root = Path(work).resolve()
            dataset, receipt, current, identity = inputs(root, case)
            files = snapshot(root)
            opts = ["--dataset", dataset, "--expected-identity", identity,
                    "--backend", "2dgs", "--resolution", "1"]
            script = "check_training_initialization.py"
            full = check.invoke(root, script, opts, rc)
            fast = check.invoke(root, script, [*opts, "--fast-diagnostic"], rc)
            extra = fast.pop("fast_diagnostic", None)
            assert fast == full and full["status"] == status
            if rc == 3:
                assert full["error"] == "camera_data_identity_mismatch"
            else:
                assert full["backend"] == "2dgs" and full["geometry_only"] is True
                assert full["training_verified"] is False
            if status in ("geometry_pass_only", "rejected"):
                assert full["masks"] == "not_used_by_visibility_check"
                assert extra["full_reference_views"] + extra["witness_reference_views"] == 2
            else:
                assert extra is None and "any_training_view" not in full
            if case == "outside":
                assert [(v["view_id"], v["reason"]) for v in full["rejected_views"]] == [("B", "outside")]
            if case == "missing_bounds":
                assert full["errors"] == ["initialization_bounds_required"]
            mask_rc = 2 if case == "mask_swap" else 3
            mask = check.invoke(root, "check_supervision_mask_bindings.py", [
                "--dataset", dataset, "--supervision", current, "--receipt", receipt,
                "--expected-receipt-sha256", sha(receipt)], mask_rc)
            for key in ("training_admitted", "fair_scoring_admitted", "masks_applied", "provenance_verified"):
                assert mask[key] is False
            if case == "mask_swap":
                assert (mask["status"], mask["code"]) == ("rejected", "binding_mismatch")
                assert mask["differences"] == [dict(view_id=k, fields=["mask_sha256"]) for k in "AB"]
            else:
                assert mask["status"] == "hold" and mask["bindings_match"] is True
                if rc != 3:
                    assert full["data_identity"] == mask["dataset_identity"]
            assert snapshot(root) == files
            results.append(dict(case=case, geometry=status, full_exit=rc, fast_exit=rc,
                                mask_status=mask["status"], mask_exit=mask_rc, files=len(files)))
    print(json.dumps(results, sort_keys=True))


if __name__ == "__main__":
    main()
