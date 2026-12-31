"""Review explicitly named RC26 resource records offline. Never run the workload."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import runpy


# These pure Python contracts define no training entry point and start no probes.
WORKER = Path(__file__).resolve().parents[1] / "native" / "worker"
profile = runpy.run_path(str(WORKER / "training_step_profile.py"))
policy = runpy.run_path(str(WORKER / "training_resource_policy.py"))
config = runpy.run_path(str(WORKER / "training_configuration.py"))


class Invalid(ValueError):
    """Only fixed diagnostic codes may be included in output."""


def require(condition, code):
    if not condition:
        raise Invalid(code)


def count(value):
    return type(value) is int and 0 <= value <= 2**53 - 1


def unique(pairs):
    result = {}
    for k, v in pairs:
        require(k not in result, "duplicate_key")
        result[k] = v
    return result


def decode(text):
    def reject(_):
        raise Invalid("nonfinite_number")
    item = json.loads(text, object_pairs_hook=unique, parse_constant=reject)
    require(isinstance(item, dict), "expected_object")
    return item


def unknown(reason):
    return {"status": "unknown", "reason": reason}


def guard(report, backend):
    if report is None:
        return None
    require(isinstance(report, dict) and report.get("backend", backend) == backend, "runtime_backend")
    effective = report.get("effective")
    if not effective:
        return None
    require(isinstance(effective, dict), "runtime_shape")
    if type(effective.get("version")) is not int or effective.get("version") != 2 or "resourceGuard" not in effective:
        return None
    try:
        verified = config["normalize_runtime_options"](effective)["requested"]
    except ValueError:
        raise Invalid("runtime_fields") from None
    # Never fill gaps with runtime defaults.
    return verified["resourceGuard"] if verified == effective else None


def event(kind, raw, backend):
    require(isinstance(raw, dict), "event_shape")
    require(raw.get("backend", backend) == backend, "backend_mismatch")
    fields = ("version", "backend", "iteration")
    if kind == "performance":
        fields += ("wall_step_ms",)
        normalize = profile["normalize_performance"]
    else:
        fields += ("state", "reason") + policy["GROWTH_INTEGER_FIELDS"]
        normalize = policy["normalize_growth"]
    if any(raw.get(k) is None for k in fields):
        return None
    if type(raw["version"]) is int and raw["version"] != 1:
        return None
    row = normalize(raw)
    require(row is not None, "invalid_" + kind)
    if kind == "performance":
        allocated = row.get("torch_allocated_bytes")
        peak = row.get("torch_peak_allocated_bytes")
        require(peak is None or allocated is None or peak >= allocated, "peak_below_current")
        return row
    # Zero placeholders from bypassed or unavailable probes are not observations.
    info = {k: row[k] for k in ("version", "iteration", "state", "reason")}
    info.update(estimated_additional_peak_bytes=None, observed_device_free_bytes=None,
                available_for_growth_bytes=None, spare_bytes=None, cache_credit_bytes=None)
    if row.get("observation_valid") is True:
        require(row["reason"] not in ("invalid_observation", "probe_unavailable"), "probe_conflict")
        available = max(0, row["free_bytes"] + row["cache_credit_bytes"] - row["spare_bytes"])
        require(available == row["available_bytes"], "growth_headroom")
        info.update(observed_device_free_bytes=row["free_bytes"], available_for_growth_bytes=available,
                    spare_bytes=row["spare_bytes"], cache_credit_bytes=row["cache_credit_bytes"])
        if row["reason"] in ("admitted", "vram_pressure"):
            estimate = row["additional_peak_bytes"]
            require(row["state"] != "admitted" or estimate <= available, "admission_over_budget")
            info["estimated_additional_peak_bytes"] = estimate
    return info


def review(doc):
    schema = doc.get("schema")
    if schema == "gsw.reconstruction_diagnostics_export/1":
        return unknown("reconstruction_only")
    if schema in ("gsw.quality_benchmark_baseline/1", "gsw.quality_benchmark_inspection/1"):
        return unknown("benchmark_preparation_only")
    if schema is not None or doc.get("kind") == "mesh":
        return unknown("unsupported_schema")
    if doc.get("training_started") is False or doc.get("status") in ("skipped", "not_run"):
        return unknown("not_executed")
    if type(doc.get("version")) is not int or doc["version"] != 2:
        return unknown("missing_or_unsupported_version")
    backend = doc.get("backend")
    if backend not in ("3dgs", "2dgs"):
        return unknown("missing_or_unsupported_backend")
    stress = "training_started" in doc or "events" in doc
    snapshot = "lastSample" in doc or "lastGrowth" in doc
    require(not (stress and snapshot), "ambiguous_v2")
    if not (stress or snapshot):
        return unknown("unrecognized_v2")

    out = dict(backend=backend, version=2, harness_duration_seconds=None, run_outcome="unknown",
               host_model=None, gpu_model=None, dataset_identity=None, quality_match="unknown")
    if stress:
        if doc.get("training_started") is not True:
            return unknown("start_unconfirmed")
        code, elapsed = doc.get("returncode"), doc.get("duration_seconds")
        require(code is None or type(code) is int, "returncode")
        require(elapsed is None or (type(elapsed) in (int, float) and math.isfinite(elapsed)
                                    and elapsed >= 0), "duration_seconds")
        photos = doc.get("photos")
        require(photos is None or count(photos), "photos")
        method = doc.get("case")
        require(method in (None, "automatic", "pressure", "legacy", "growth"), "case")
        cap = doc.get("allocator_fraction_cap")
        require(cap is None or (type(cap) in (int, float) and 0 < cap <= 1), "allocator_fraction")
        for flag in ("warm_start_only", "optimizer_resume", "source_unchanged", "timeout_pause_requested"):
            require(doc.get(flag) is None or type(doc[flag]) is bool, "stress_flag")
            out[flag] = doc.get(flag)
        plan = doc.get("runtime_plan") or {}
        require(isinstance(plan, dict), "plan_shape")
        out.update(source="stress_report", case=method, harness_duration_seconds=elapsed,
                   photos=photos, allocator_fraction_cap=cap,
                   run_outcome={0: "exit_zero", 75: "paused", None: "unknown"}.get(code, "nonzero"),
                   planned_guard=guard(plan.get("runtime"), backend))
        events = doc.get("events", [])
        require(isinstance(events, list), "events_shape")
    else:
        constrained = doc.get("qualityMayBeConstrained")
        require(constrained is None or type(constrained) is bool, "quality_flag")
        out.update(source="training_performance", quality_may_be_constrained=constrained,
                   reported_guard=guard(doc.get("runtimeConfiguration"), backend))
        events = [{"type": k, "payload": doc[field]}
                  for k, field in (("performance", "lastSample"), ("growth", "lastGrowth"))
                  if doc.get(field) is not None]

    latest = {"performance": None, "growth": None}
    counts = dict.fromkeys(latest, 0)
    for item in events:
        require(isinstance(item, dict) and isinstance(item.get("type"), str), "event_type")
        kind = item["type"]
        if kind not in latest:
            continue
        row = event(kind, item.get("payload"), backend)
        if row is None:
            return unknown("incomplete_or_unsupported_" + kind)
        require(not latest[kind] or row["iteration"] >= latest[kind]["iteration"], "iteration_order")
        latest[kind] = row
        counts[kind] += 1
    sample = latest["performance"]
    if sample:
        sample["host_intervals_ms"] = sample.pop("stages_ms") or None
        sample["cuda_event_intervals_ms"] = sample.pop("gpu_stages_ms") or None
        sample["torch_peak_at_iteration"] = None  # Only the reading iteration is recorded.
        for k in profile["MEMORY_FIELDS"]:
            sample.setdefault(k, None)
    if not stress and latest["growth"]:
        growth = latest["growth"]
        if constrained is not None:
            require(constrained == (growth["state"] == "deferred"), "quality_flag_conflict")
        # A cache credit increases headroom but cannot replace the driver's
        # actual-free floor. Only use this growth event's final observation
        # and the trainer's complete effective settings, never a stress plan.
        reported = out["reported_guard"]
        free = growth["observed_device_free_bytes"]
        if growth["state"] == "admitted" and free is not None and reported and reported["enabled"]:
            require(free >= reported["minimum_spare_mib"] * 1024**2, "admission_below_minimum_spare")
    status = "observed" if sample else "unknown"
    if stress and sample and (code != 0 or elapsed is None or out["source_unchanged"] is not True
                              or out["timeout_pause_requested"] is True):
        status = "partial"
    out.update(status=status, event_counts=counts,
               last_step=sample, last_growth=latest["growth"])
    return out


def memory(text):
    """One optional Windows process-memory stream, never joined by filename."""
    keys = ("workingSetBytes", "privateBytes", "observedDedicatedBytes", "observedSharedBytes")
    peaks = dict.fromkeys(keys)
    pid = first = end = None
    seen = missing = 0
    for line in text.splitlines():
        if not line.strip():
            continue
        item = decode(line)
        t, owner = item.get("timestamp"), item.get("pid")
        if t is None or owner is None:
            return unknown("missing_timestamp_or_pid")
        require(count(t) and count(owner) and owner > 0, "timestamp_or_pid")
        require(pid is None or pid == owner, "mixed_process")
        require(end is None or t >= end, "time_order")
        if first is None:
            first, pid = t, owner
        end = t
        require(type(item.get("memoryProbeUnavailable", False)) is bool, "probe_status")
        if item.get("memoryProbeUnavailable") is True:
            missing += 1
            continue
        if all(item.get(k) is None for k in keys):
            missing += 1
            continue
        seen += 1
        for k in keys:
            v = item.get(k)
            if v is None:
                continue
            require(count(v), "memory_bytes")
            # The monitor also writes zero when no matching GPU counter exists.
            if k.startswith("observed") and not v:
                continue
            if peaks[k] is None or v > peaks[k]["bytes"]:
                peaks[k] = {"bytes": v, "sample_unix_ms": t}
    return dict(source="windows_process_jsonl_unversioned", status="observed" if any(peaks.values())
                else "unknown", samples=seen, probe_unavailable=missing, first_unix_ms=first,
                last_unix_ms=end, sampled_maxima=peaks, run_link="unknown")


def inspect_file(path, is_memory):
    try:
        require(path.is_file(), "expected_file")
        data = path.read_bytes()
        text = data.decode("utf-8-sig")
        result = memory(text) if is_memory else review(decode(text))
        return dict(result, sha256=hashlib.sha256(data).hexdigest())
    except Invalid as error:
        return {"status": "invalid", "reason": str(error)}
    except (OSError, ValueError, OverflowError, RecursionError):
        return {"status": "invalid", "reason": "unreadable_or_malformed"}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reports", nargs="*", type=Path, help="training-performance.json or stress report.json")
    parser.add_argument("--memory", action="append", type=Path, default=[], help="separate memory-observations.jsonl")
    args = parser.parse_args()
    if not args.reports and not args.memory:
        parser.error("name at least one existing record")
    records = [inspect_file(p, False) for p in args.reports]
    streams = [inspect_file(p, True) for p in args.memory]
    sources = dict(host_intervals_ms="perf_counter_including_waits",
                   cuda_event_intervals_ms="CUDA_stream_events",
                   torch_peak_allocated_bytes="Torch_max_since_profiler_reset_at_reading",
                   sampled_maxima="Windows_process_and_GPU_counters_if_supplied")
    print(json.dumps(dict(reports=records, memory_streams=streams, field_sources=sources,
                          performance_ranking="unknown", missing_evidence="unknown",
                          automatic_pairing=False), indent=2, allow_nan=False))
    return max({"observed": 0, "partial": 1, "unknown": 1, "invalid": 2}[r["status"]] for r in records + streams)


if __name__ == "__main__":
    raise SystemExit(main())
