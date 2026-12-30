# Multi-layer transforms and version history

This candidate is based on RC22 `c3af10bf4937fd6202948fb9790b6756ed7d27c5`.
Tests used small synthetic models on Linux, Qt 6.8.2 and Mesa llvmpipe.
A Qt driver opened the desktop application, selected menu actions, clicked
project tree rows and dialog controls, entered transforms and read the widgets.
It also compared saved project contents and model and observation CSV exports.
The comparison used 10 baseline and 30 candidate application sessions.

## Reproduce a dropped or uneven move

Create two ASCII PLY point clouds with double XYZ, `comment crs: bench` and
`comment units m`. Use (500000.123, 4200000.115, 2.2) as the first point.
Add three more points by offsetting this point by 2 m in X, 3 m in Y and 1 m
in Z, respectively. Add 120000 m in **each** of X and Y to all four points for
the second cloud. For the centimetre variant, multiply all three coordinates
of that cloud by 100 and change its unit declaration to `cm`.

Use File → Import Model for the first layer, append the second and Ctrl-select
both. Use Scene → Move Model, X, 0.001, Enter. Inspect Edit → Edit History.
Export each model in scene coordinates and compare with the input positions in
metres. Repeat from a fresh scene with X = 0.005.

| Input | RC22 movement in mm, first / second | Candidate movement in mm, first / second |
| --- | --- | --- |
| 1 mm, m + m | 0 / 0, no undo step | 1 / 1, one step |
| 5 mm, m + m | 0 / 3.90625 | 5 / 5 |
| 1 mm, m + cm, either active | 0 / 0 | 1 / 1 |

Values are rounded. All four exported XYZ triples per layer in these candidate
cases were within 1e-8 m of the expected values. For the mixed pair, the saved
translations were approximately 0.001 m and 0.1 cm. After switching the active
layer, Undo restored both origins and Redo reapplied both moves. Save As and
reopen preserved both placements. Controls covered a single layer, a nearby
pair, zero movement, unit scale, zero rotation and a point cloud paired with
a mesh or with a 2D or 3D Gaussian PLY. Gaussian checks cover positions only.

The previous calculation added the move to a distant group centre in float
precision, then transformed the result back. The candidate maps the displacement
as a vector into each layer and adds it to the starting translation. Nontrivial
rotations and scales still use the common pivot. Float precision still limits
an individual layer with a very large existing translation.

## Restore a version with the same active layer

1. Use four points at the origin and at 100 cm along X, 200 cm along Y and
   300 cm along Z. Keep a separate metre reference layer. Set translation to
   (50, −100, 50) cm, rotate 90° about Z and use scale (2, 1, 0.5).
2. Use Workflow → Set Current Model Scale to estimate a similarity from four
   source controls and create a separate version. The fitted points in metres
   are (10,20,30), (10,22,30), (6,20,30) and (10,20,36). One reference uses mm.
3. On the original layer move +1 m along X, rotate another 90° about Z, then
   double the scale. Save with the original layer active. Reopen and use File →
   Version History to restore the snapshot just after the move, staying on that layer.
4. Check the inspector before selecting another layer. RC22 still showed 180°
   and (4, 2, 1) even after export. The scene export already had the correct
   first point (3, −1, 1.25) m. Refreshing the inspector after viewport sync
   immediately shows 90° and (2, 1, 0.5) in English, Simplified Chinese and
   Japanese. The exported coordinates and restored project agree.

## Controls and limits

- Group translation, rotation and scale were also tested with two nearby
  selected layers and an unselected fitted version. Their scene coordinates
  matched the analytic result within 1e-6 m. The source export stayed in cm.
- With the scale dialog open, switching layers and using Undo or Redo kept the
  observation CSV tied to its original layer. Reloading the same stored controls
  and estimating again after reopen or restore gave byte-identical CSV for that
  project. Source conversion stayed at 0.01 m per unit and fitted conversion at
  0.02. The ten original data entries retained their digests, including the
  constraints, solution, original and fitted models. Four fit points alone
  provide no independent accuracy check.
- Save preserved the active undo timeline. Save As and reopen started fresh
  timelines. Stored version snapshots survived reopen. Hiding the target or
  locking edits disabled Undo until visibility or edit access was restored.
  Escape and a zero move preserved Redo. A new move after Undo cut the redo branch.
- `--smoke-test-scene-coordinates` adds a mixed-unit mesh pair separated by
  120 km in Z. On a 2460 × 1040 virtual screen the original suite passed on
  RC22. Adding just the regression produced six failed assertions across the
  two active-layer orders. The fixed build passed this suite and
  `--smoke-test-multi-scene`. At 1920 × 1080 both RC22 and the candidate failed
  the existing visibility assertion for known and undeclared coordinates
  after background loading. This remains open.
- No project format, scale estimation, CSV schema or history retention changes.
  No Windows, physical GPU, field survey or training verification. Reverting
  this change requires no project migration.
