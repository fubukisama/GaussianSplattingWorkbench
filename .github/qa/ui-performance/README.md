# Paired UI performance: one-shot host admission

Before `run_native_ui_performance.ps1`, build both arms and the standalone
probe, run its controls, then let this one Windows allocation settle for 30 s.
Do not sample the product during admission. The probe has no access to A/B
timings. It observes eight consecutive one-second windows, not a rolling
search for a quiet interval. Every window matters.

* Use [system CPU counters](https://learn.microsoft.com/windows/win32/api/processthreadsapi/nf-processthreadsapi-getsystemtimes)
  for a quiet host: mean busy at most 15%, no window above 30%.
* Require 950–1250 ms elapsed per requested second. Use a non-activating
  24 px marker and [desktop timing counters](https://learn.microsoft.com/windows/win32/api/dwmapi/nf-dwmapi-dwmgetcompositiontiminginfo)
  to make sure the compositor advances. The probe requests marker moves
  throughout each window (a private 4 ms timer), not just at the endpoints:
  on an idle desktop, one move per second yielded just one composition
  per window in [the first probe](https://github.com/fubukisama/GaussianSplattingWorkbench/actions/runs/50523885491).
  The recorded request count never substitutes for the actual refresh
  count. This timer does not run alongside the A/B benchmark.
  Require a constant refresh period
  (within 1 microsecond) and measured refresh count within 3 of the expected
  count over each elapsed interval. This checks the desktop clock, not Qt
  presentation latency or physical scan-out.
* A missing signal, out-of-bounds trace or failed control prevents collection.
  Retain the reason and available windows in `host-preflight.json` for a probe
  decision. Do not retry a busy host, discard a round, or merge runs.
* The probe exits before measurement. No changes to display mode, scheduling,
  process priority, swap interval or observer. The existing frozen A/B rules
  still apply independently, including INCONCLUSIVE for excessive A spread.
  Passing admission cannot rule out later contention or alternating frame times.
