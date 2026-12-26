# Conflicting length units in the model inspector

2026-12-26 · Tested against [the measurement candidate](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/9b170d2b2dd2527e421dfd9153fcc66f413df31e) on synthetic desktop projects.

Open **File → Import Model** and inspect **Properties → Units**. If declarations differ, the field shows the recognized symbols and the unit in use. **Scene Coordinate Relationship** also warns when another visible layer has a conflict. Its tooltip can name an affected background layer. Existing loading and different-CRS messages retain their priority.

Check the source before using a physical distance. The first recognized PLY unit still takes precedence over the projection file. A valid calibration record is still checked against the effective coordinate scale. A conflicting scale contract still fails the original import check. The log keeps the diagnostic code and explains which files to check. After correcting only a sidecar, use the model metadata reload action. Reimport a changed PLY.

The check covers the existing metre, centimetre and millimetre names, subsequent PLY declarations starting with a unit key, and recognized outer `UNIT` or `LENGTHUNIT` entries in a matching `.prj`. Lengths nested inside ellipsoids or conversion parameters do not count as competing axis declarations. This is a focused check with no general WKT interpretation or CRS reprojection. Unsupported units and missing declarations receive no new conversion.

The coordinate and dimension report adds an optional top-level `unitConflict` object in JSON or a `unit_conflict_json` row in coordinate CSV. It records `plyUnits` in first-seen order, `prjUnit` when available, and `retainedUnit` for advisory conflicts. A failed scale check on reload records `validationError`. These diagnostics remain separate from verified transform provenance. The scale observation table, control points, scene transforms, model payloads and project format are unchanged.

## Reproduction and checks

Use four vertices at (0,0,0), (100,0,0), (0,200,0) and (0,0,300). Save a portable project, reopen it without the original files and export the coordinate and dimension report from the scene menu.

| Synthetic declarations | Prior display | Candidate display and report |
| --- | --- | --- |
| `comment units cm`, then `obj_info units m`, same local CRS | Units unified | Conflict. Retains cm and 100 × 200 × 300 cm |
| Reversed order | m | Conflict. Retains m |
| PLY cm and a metre `.prj` | Units unified | Conflict. Retains cm. Reloading a matching `.prj` clears the warning |
| PLY cm and a hash-matched metre training contract | Load check refused the mismatch | Same diagnostic code with localized guidance |
| Matching aliases, one declared source, or no declared unit | Existing unit or raw u | Unchanged, without additional report fields |

The Linux desktop ran with Qt 6.8.2, offscreen widgets and Mesa llvmpipe. The test driver selected actual menus and file dialogs. Both builds covered points, a mesh, 2DGS, 3DGS, a legacy manifest and a three-layer project with four fitted controls. The controls, solution, source model, fitted model and per-layer transforms survived Save As. Project revision and history metadata can change on save.

- 36 application runs included 12 portable project reopens, six across versions.
- 66 JSON and 28 coordinate CSV exports formed 47 comparisons after normalizing temporary source paths. Only the optional diagnostic differed in 28 pairs. The other 19 pairs were identical.
- The two new Qt tests reproduced the missing notices on the baseline. Both passed with the change, together with five existing coordinate and model export tests.
- The Chinese, English and Japanese inspectors updated live. Windows, physical GPU rendering, real scans and survey accuracy remain unverified. No release or installation.
