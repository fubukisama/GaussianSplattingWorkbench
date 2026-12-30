# SPDX-License-Identifier: MIT
"""Check a new scale batch without running it. 只读核对新定尺度批次。新規の尺度設定済みバッチを読み取り専用で照合します。"""
import argparse
import json
import os
from pathlib import Path
import sys

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from native.backend.camera_dataset import CameraDatasetError
from native.backend.scale_constraints import solution_sha256
from native.worker import training_batch as batch


def require(condition, code):
    if not condition:
        raise batch.TrainingBatchError(code)


def check(plan_path, preview_path, solutions):
    # Use the actual loader and this installation's source set. Never select an
    # old repository from plan metadata, reconstruct a pin or resume a worker.
    loaded = batch.load_training_batch_plan(plan_path)
    root, state, plan = loaded["root"], loaded["state"], loaded["plan"]
    require(state.get("status") == "ready" and "active_run_id" in state
            and state["active_run_id"] is None, "batch_not_fresh")
    for row in state["runs"].values():
        require(row.get("status") == "pending" and type(row.get("attempts")) is int
                and row["attempts"] == 0 and row.get("artifacts") == []
                and "checkpoint" not in row, "batch_not_fresh")

    # A fresh preview is the unpersisted plan, before storage anchors are added.
    preview = batch._read_json(preview_path)
    require(batch._json_bytes(preview) == batch._json_bytes(plan), "batch_preview_mismatch")
    reports = dict(solutions)
    require(len(reports) == len(solutions) and set(reports) == {d["id"] for d in plan["datasets"]},
            "batch_solution_set_mismatch")
    matched = []
    for dataset in plan["datasets"]:
        # Camera admission above has already replayed the scale derivation.
        # Also bind the separately reviewed solve report to that exact version.
        manifest = Path(dataset["manifest_path"])
        data = batch._read_json(manifest)
        require(batch.file_digest(manifest) == dataset["manifest_sha256"]
                and data.get("data_identity") == dataset["data_identity"], "batch_dataset_identity_changed")
        derivation = data["scale"].get("derivation")
        require(isinstance(derivation, dict) and "initialization_derivation" not in data,
                "direct_scale_version_required")
        solution = derivation["solution"]
        require(solution["independent_checks"]["status"] == "pass"
                and data["scale"]["status"] == "independently_checked", "scale_checks_not_passed")
        approved = batch._read_json(reports[dataset["id"]])
        require(solution_sha256(approved) == solution["solution_sha256"]
                and batch._json_bytes(approved) == batch._json_bytes(solution), "batch_solution_mismatch")
        matched.append({"data_identity": dataset["data_identity"],
                        "solution_sha256": solution["solution_sha256"]})

    # Read-only snapshot. Do not take a scheduler lock or claim later readiness.
    require(not any(os.path.lexists(root / name) for name in
                    (".run-lock.json", ".coordinator.json", "outputs", "jobs", "logs", "executions")),
            "batch_not_fresh")
    require(batch._json_bytes(batch._read_json(root / "state.json")) == batch._json_bytes(state)
            and batch.file_digest(plan_path) == state["plan_file_sha256"], "batch_changed_during_check")
    return {"status": "matched", "batch_id": root.name, "plan_sha256": plan["plan_sha256"],
            "plan_file_sha256": state["plan_file_sha256"], "datasets": matched,
            "source_count": len(plan["source_fingerprints"]),
            "scale_solver_sha256": plan["source_fingerprints"]["native/backend/scale_constraints.py"],
            "pending_runs": len(plan["runs"])}


def main():
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument("--plan", type=Path, required=True, help="Absolute plan.json / 计划绝对路径 / 計画の絶対パス")
    parser.add_argument("--preview", type=Path, required=True, help="Pinned preview / 固定身份的预览 / ID 固定後のプレビュー")
    parser.add_argument("--solution", nargs=2, action="append", required=True, metavar=("ID", "JSON"),
                        help="One solve report per dataset / 每个数据集一份解报告 / 各データセットの計算結果")
    args = parser.parse_args()
    try:
        result = check(args.plan, args.preview, args.solution)
    except (batch.TrainingBatchError, CameraDatasetError) as error:
        result = {"status": "refused", "code": error.code}
        if error.code == "batch_dataset_invalid" and str(error.detail).startswith("camera_scale_derivation_replay_failed:"):
            result["cause"] = "camera_scale_derivation_replay_failed"
    except (OSError, ValueError, TypeError, KeyError, AttributeError, OverflowError, RecursionError):
        result = {"status": "refused", "code": "invalid_or_unreadable_batch_input"}
    print(json.dumps(dict(result, training_started=False, resume_authorized=False), sort_keys=True))
    return 0 if result["status"] == "matched" else 2


if __name__ == "__main__":
    sys.exit(main())
