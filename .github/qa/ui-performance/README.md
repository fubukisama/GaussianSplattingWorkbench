# Paired UI performance: one Windows Server 2025 allocation

Dispatch `native-ui-performance.yml` once. In a single job, build the
probe, check its controls and qualify the display **before** building the
applications. Only then build A and B with one resolved Visual Studio
generator. Recheck the display with the identical probe before sampling.
Each check has its own fixed 30 s settling period. The raw receipts are
`before-build/host-preflight.json` and `host-preflight.json`. Require a
fresh second trace, matching run, job, attempt, runner, source, probe
digest, toolchain, OS build, processor count, nominal period and clock
frequency. Neither result can substitute for the other.

Do not sample the product during admission. The probe has no access to A/B
timings. It observes eight consecutive one-second windows, not a rolling
search for a quiet interval. Every window matters.

* Use [system CPU counters](https://learn.microsoft.com/windows/win32/api/processthreadsapi/nf-processthreadsapi-getsystemtimes)
  for a quiet host: mean busy at most 15%, no window above 30%.
* Require 950–1250 ms per window, nominal period stable within 1 microsecond
  and actual completion count within 3 of elapsed time / period. The two
  failed hosts ([one move](https://github.com/fubukisama/GaussianSplattingWorkbench/actions/runs/50523885491),
  [continuous moves](https://github.com/fubukisama/GaussianSplattingWorkbench/actions/runs/50526381851))
  each reported just one DWM counter increment per window. Do not score
  that counter, timer ticks or requests as frames.
* `native-ui-clock.yml` remains available for diagnostics only. Another
  workflow's result cannot qualify the benchmark VM. No automatic fallback.
  A 24 px non-activating window alternates colors on a WARP swap chain.
  In [the first timing run](https://github.com/fubukisama/GaussianSplattingWorkbench/actions/runs/50528411232),
  a synchronous DwmFlush after every present took up to 46.895 ms between
  completions. Keep that rejection. Time the output signal instead: resolve
  the window's attached monitor (not the WARP adapter) and call
  [WaitForVBlank](https://learn.microsoft.com/windows/win32/api/dxgi/nf-dxgi-idxgioutput-waitforvblank)
  once after each successful marker present. No alternate screen or
  synthesized ticks when unavailable. This is the virtual output cadence,
  not proof of which pixels were scanned out or their physical latency.
  Each entry records [DXGI call number, QPC ticks, unbiased interrupt time
  in 100 ns units, uptime in ms, QPC before waiting]. The first anchors
  the contiguous windows. The sequence checks continuity, not presentation.
  A measured wait under 0.05 ms is unreliable even if drawing was slow.
  Reject missing sequences, nonmonotonic high-resolution clocks, disagreement
  above 2 ms (32 ms for coarse uptime), intervals shorter than 1/20 period
  and stalls exceeding 3 periods. No sleeps, polling or time interpolation
  manufacture frames. Raw samples are serialized only after the probe.
* A missing signal, out-of-bounds trace or failed control prevents collection.
  Retain the reason and available windows in `host-preflight.json` for a probe
  decision. Do not retry a busy host, discard a round, or merge runs.
* The probe exits before measurement. No changes to display mode, scheduling,
  process priority, swap interval or observer. The existing frozen A/B rules
  still apply independently, including INCONCLUSIVE for excessive A spread.
  Passing admission cannot rule out later contention or alternating frame times.
