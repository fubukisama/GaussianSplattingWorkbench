# Scale dialog and coordinate test on smaller desktops

This change follows `08edf867c2a529e4ec5e92f4de865922c2526750`. The desktop issue and the
coordinate smoke failure had independent causes. Only the initial size of
the Scale and Align dialog changes in the product.

## Reproduce the desktop issue

1. Open the desktop app on a 1366 × 768 screen at 125% scaling. Import a
   valid PLY. Choose Workflow → Set Current Model Scale.
2. Switch to Control Points. Scroll down as far as possible. The form
   scrolls, but both rows of actions are outside the scrolling area.
3. On the baseline, the frame was 1184 × 784 logical pixels on a 1093 × 614
   work area. Even Tab could focus a button below the screen. The candidate
   keeps the preferred 1180 × 780 client size when space permits and limits
   its initial dimensions using the parent screen, title bar and the existing
   work-area allowance. No maximum size or new saved preference is imposed.

The following sizes include the frame. Measurements used Linux Qt 6.8.2
offscreen windows, the real desktop executable, synthetic PLY models and
Mesa llvmpipe. These are observed virtual desktop dimensions.

| Physical screen | Scale | Languages | Work area | Baseline frame | Candidate frame |
| --- | ---: | --- | --- | --- | --- |
| 1366 × 768 | 100% | EN, ZH, JA | 1366 × 768 | 1184 × 784 | 1184 × 732 |
| 1366 × 768 | 125% | EN, ZH, JA | 1093 × 614 | 1184 × 784 | 1081 × 578 |
| 1920 × 1080 | 100% | EN | 1920 × 1080 | 1184 × 784 | 1184 × 784 |
| 1920 × 1080 | 150% | EN, ZH, JA | 1280 × 720 | 1182 × 782 | 1182 × 682 |
| 2560 × 1080 | 100% | JA | 2560 × 1080 | 1184 × 784 | 1184 × 784 |

Nine of eleven baseline profiles lost at least part of the bottom row.
All eleven candidate profiles kept the frame and both action rows on screen.
The paired runs used the final dialog code. A subsequent test-only change
reframed the Z handle in the native coordinate smoke test. With the final
executable, real mouse clicks on visible controls loaded four synthetic
control points, estimated the transformation and exported the observations
in all three languages. All three exports matched the previous project CSV
byte for byte. The fixture provides no independent survey accuracy check.

## Why the 1920 × 1080 coordinate test failed

The test loads only the first 2 m cube, looks down the Z axis, zooms out
four wheel steps and appends the second cube 6 m away. The second model has
no declared unit or CRS. The active layer must stay unchanged while the
background warning appears. The fixed zoom left some of the second model
outside the viewport. Its visible pixels were also excluded by the test's
100-pixel left margin.

A diagnostic build recorded both the full framebuffer and the original
measurement area without changing camera operations or acceptance criteria.
In the 1022 × 694 framebuffer the cyan pixels occupied X = 0–90. There were
15,288 cyan pixels in the full frame and zero in the measured area. A slightly
shorter 1022 × 658 framebuffer previously passed with only 2,067 of 17,967
cyan pixels inside the area. At 1366 × 768 the same fixed margins truncated
the width comparison for the metre and centimetre fixtures.

The driver now uses the known physical fixture extents and the orthographic
projection to send wheel input before measuring. No pixel feedback selects
a passing frame. The background case still appends without switching the
active object. Both complete color bounds must now also be inside the same
measurement area. The movement test refocuses before a separate Z handle drag
after the numerical movement was undone. The greater-than-20-pixel hit
requirement and the original color, size, displacement and history checks remain.

| Screen and scale | Language | Framebuffer | Cyan pixels, full / measured, candidate |
| --- | --- | --- | ---: |
| 1366 × 768, 100% | ZH | 735 × 428 | 2686 / 2686 |
| 1366 × 768, 125% | JA | 603 × 414 | 1254 / 1254 |
| 1920 × 1080, 100% | EN | 1022 × 694 | 9900 / 9900 |
| 1920 × 1080, 150% | ZH | 984 × 578 | 6883 / 6883 |
| 2460 × 1040, 100% | EN | 1022 × 658 | 8995 / 8995 |

The normal File → Import Model workflow, Ctrl-selection, Frame Selected
toolbar action and F keyboard shortcut showed both models. Switching the
task dock tabs and scrolling the inspector exposed the unconfirmed-coordinate
warning. Ctrl+Tab switched to Control Points and Tab reached Close. In the
paired runs, the main window, dock and toolbar bounds and framed marker
coverage were unchanged. No product camera fitting or coordinate logic changed.

## Verification and limits

- `--smoke-test-scene-coordinates` passed all five rows, including the 1 mm
  movement of m/cm layers and undo/redo. The new scale checks alone on the
  baseline found five failures at 1366 × 768 and 125%. The corrected build
  passed all 82 checks in `--smoke-test-scale-constraints`.
  `--smoke-test-multi-scene` passed at 2460 × 1040.
- Nine desktop regression runs included the far 1 mm move, Undo and Redo,
  reopening saved projects and restoring the same active layer after a
  translation. The restored pose appeared immediately. All 33 coordinate and
  observation CSV files matched the recorded baseline exports byte for byte.
- No project migration, layout reset, model rescaling or training. The
  existing 660 × 420 minimum client size is unchanged. Moving an open dialog
  between screens, physical window managers, Windows, hardware GPUs and
  field measurements were outside this test.
