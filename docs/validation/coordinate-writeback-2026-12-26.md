# RC26 perspective navigation center audit · 2026-12-26

At a nominal 100 m range the same synthetic green plane produced an axial
navigation center difference of **48.817698 mm** between metre and centimetre
files. Both picks reached the same pixel on the same layer. The difference was
already in the unprojected coordinates passed to `mTarget`. This audit changes
only a diagnostic script and this note. The discrepancy remains open.

Run `python3 -IB scripts/audit_pick_writeback.py` with Python 3.8 or newer.
The script checks saved numeric values and prints JSON. It does not run Qt.
All millimetre differences below use metre case minus centimetre case.

## Observations and controls

* Base `a31f9bbcc05b48abb639d8768d6861ca0ab2be2f`. Saved instrumented
  picking traces came from the earlier `d8c9f55f` change included in RC26.
  Repeated the two main cases in the unmodified RC26 app on Linux with
  Qt 6.8.2 and Mesa 25.0.7 llvmpipe. Imported rear and foreground PLY files,
  selected the rear layer, locked editing, set a perspective view from +Y,
  double-clicked (630, 279) in a 1022 × 640 viewport at DPR 1, orbited and
  discarded. Input digests held. Each before and centered frame matched its
  own earlier capture. The green mask matched across units before, after
  centering and after orbit. Full frames differed across units.
* Both files in each scene shared units. No independent fit or scale edit.
  The [loader](../../native/src/PlyPointCloudLoader.cpp#L878) and
  [tracker](../../native/src/SceneCoordinates.cpp#L816) use double coordinates
  before mapping to local floats. The main cases had zero shift, display
  scale 1 and identity model. At the replayed point, float X and Z differed
  by less than 0.0005 mm after unit conversion. Y was exactly zero in both
  source and local data. A large-origin pair with automatic shift reproduced
  the same Y result. At 0.125 m both Y results were zero with different
  projection limits. These controls do not cover all source encodings.
* The [layer ranking](../../native/src/NativeViewport.cpp#L3150) took the
  rear sample at the exact cursor over a nearer strip five pixels away.
  Replaying each rear layer with the original [pick shaders](../../native/src/NativeViewport.cpp#L4436),
  coordinate tracker and recorded matrices reproduced the saved depth, XYZ
  and final target in all six cases. A second instrumented pass identified
  zero-based vertex 1731 in all six replays. The old traces did not record
  vertex IDs. Its projected center was about (630.05, 280.70), within the
  1.5 px point radius of the sampled pixel center (630.5, 279.5). The target
  uses that pixel's ray, so its X and Z need not coincide with the vertex.
* For the main pair the effective near plane was about 10 mm and the far
  plane over 500 m. Both points survived. The initial eye Y difference was
  −0.007629 mm. The stored [perspective matrices](../../native/src/NativeViewport.cpp#L8995)
  differed in P[2,2] by −2⁻²³. Even holding both eyes at exactly 100 m
  in arithmetic with those recorded matrices leaves a depth gap of
  5.96117 × 10⁻⁸. The trace cannot separate pre-rounding far-plane inputs
  from rounding during projection construction.
* Replay used a 13 × 13 pick buffer, 24-bit normalized depth, no MSAA.
  Fragment depth in the ID pass equaled the [float depth readback](../../native/src/NativeViewport.cpp#L9550)
  in both passes. Observed values were 0.9999189376831055 and
  0.9999188780784607, one binary32 step apart here. A rounded reciprocal
  followed by multiplication reproduces both. Direct rounded division
  predicts equal depths. These controls do not identify the exact driver
  instructions or assign the gap solely to the depth attachment.

## Where the axial difference grows

For this camera, let E be eye Y, p and q be P[2,2] and P[2,3], B be the
stored (P × V)[2,3] and n = 2 × observed depth − 1. Hold each observed
depth fixed. Evaluate the first three rows with Python binary64 arithmetic.

| Y in mm at the chosen pixel | m | cm | difference |
| --- | ---: | ---: | ---: |
| Separate recorded P and V, E − q / (n + p) | 14.695514 | 14.696067 | −0.000553 |
| Stored VP, (B − nE) / (−n − p) | 38.134460 | 18.402861 | 19.731600 |
| Stored Qt inverse rows before rounded evaluation | 25.090795 | 19.875828 | 5.214968 |
| [Qt float evaluation and affine divide](../../native/src/NativeViewport.cpp#L9599) | 48.817698 | 0.000000 | 48.817698 |

These are conditional reconstructions, not additive error estimates. In
the final row, cancellation between terms near 5000 leaves homogeneous
Y numerators 0.00048828125 and 0. The small W values amplify the effect.
In a separate Qt control swapping **only** the depth produced 97.560972 mm
with the metre matrix and −48.849134 mm with the centimetre matrix. The
[center assignment](../../native/src/NativeViewport.cpp#L3191) preserved the
chosen XYZ exactly. The target difference vector was (0.755310, 48.817698,
−0.256271) mm. This write changes a navigation target in memory.

A follow-up should isolate the composed matrix and cancellation in
unprojection while keeping visible-sample ordering. Check absolute plane
residuals as well as unit agreement. Even the first row retains about
14.7 mm of plane offset. Require off-axis, occlusion, near-clip, transformed
layer and hardware checks before considering a change. No clip, scale,
geometry or product defaults changed. Windows, hardware GPUs, real survey
accuracy and other camera configurations remain unverified.
