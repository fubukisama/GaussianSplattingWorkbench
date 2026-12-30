# Visible layer bounds in Reset View and wheel zoom

This Linux CPU candidate is based on RC19 commit `4703c9b1aabfce691993e098d3571dece0e783f3`.
Home and wheel zoom need a center and a radius even when the active layer
is hidden. They now compute both from the same transformed corners in that
operation. Projection computes the eye once and only evaluates the active
model's distance if it is visible. No cache survives a change of visibility,
transform, crop or selection. Quality settings and project formats are unchanged.

## Synthetic comparison

The table shows RC19 → candidate in microseconds per warm Qt handler,
with the median taken across 16 paired process medians at each size.
Each process ran 128 warm events per action and visibility state. The final
column shows median peak process RSS in MiB, including fixture setup and
boundary checks.

| Layers | Visible with active hidden | Home, hidden | Wheel, hidden | Home, visible | Wheel, visible | Peak RSS |
|---:|---:|---:|---:|---:|---:|---:|
| 8 | 6 | 7.06 → 2.81 | 10.20 → 4.88 | 0.266 → 0.285 | 3.79 → 2.94 | 66.41 → 66.33 |
| 96 | 82 | 60.76 → 22.73 | 108.47 → 39.34 | 0.281 → 0.285 | 29.20 → 17.05 | 73.58 → 73.46 |
| 512 | 438 | 324.12 → 119.83 | 586.41 → 205.91 | 0.415 → 0.426 | 144.73 → 84.48 | 105.03 → 104.96 |

At 512 layers, the hidden-active Home and wheel handlers improved in
16/16 and 16/16 pairs. The 95th percentile to the next queued Qt callback
across warm events was 507.8 → 206.7 µs for Home and 892.7 → 334.6 µs for the wheel.
Peak RSS and visible-active Home showed no reliable improvement. Single
visible-active Home medians were 4–19 ns higher across the three sizes.
For cold events there were only four process-first comparisons per case.
All four hidden-active pairs improved for both actions at 512 layers.
The 8-layer first wheel event reached 329 µs in one candidate process,
versus a 90 µs baseline maximum. This data does not support a blanket
cold-start speedup claim.
Two preliminary implementations slowed repeated visible-active Home by
5–7% and were discarded. Keeping the original visible-model corner path
brought the median paired burst difference below 0.2% at all three sizes.

The offscreen harness used Qt 6.8.2 and GCC 14.2 at `-O2`, alternating
baseline and candidate order. It used the project PLY loader with generated
point clouds, 3DGS, 2DGS and meshes, then populated CPU scene state at the
viewport test seam. A QAction used the same connection as Home in the main
window. QWheelEvent went through the real viewport. All 48 process pairs
matched camera, projection and scene-state digests, including checks after
hiding layers, changing transforms, trimming, multi-selection, empty
visibility and orthographic navigation.

The Qt regression `hiddenActiveCameraTracksVisibleLayersBeforeUpload`
also checks the public pending-upload path with four visible layers arranged
in a cross. It catches substituting the combined box's diagonal for the
radius to an actual corner. This environment could not start a display
server. Physical key routing, the full desktop, Windows, GPU upload, rendered
pixels and frame times remain unverified. The timings measure event handling
and callback latency only. No release or local installation was made.
