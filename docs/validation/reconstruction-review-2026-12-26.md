# Reconstruction photo checks on Linux, 2026-12-26

Base commit `a31f9bbcc05b48abb639d8768d6861ca0ab2be2f` (RC26). This change affects the built-in smoke test only. Scene loading, photo lookup, camera calibration, rendering and application settings are unchanged.

## Reproduction

Run the native executable with `--smoke-test-reconstruction-review --language zh_CN --theme light` and a fresh temporary `GSW_RECONSTRUCTION_REVIEW_ROOT`. For frame capture, point `GSW_SMOKE_OUTPUT_DIR` to a separate empty writable directory. Use the project's Python review environment. Keep the layout-only and diagnostics-only options unset to run all twelve stages.

Both RC25 and RC26 returned 2 with 8 of 12 stages passing on Linux Qt 6.8.2 and Mesa 25.0.7 llvmpipe. Targeted diagnostics retained the original failing checks and recorded the following results.

| Stage | What failed | Revised test |
|---|---|---|
| 3dgs-whole and 2dgs-whole | Popup visible, intended item enabled and under the test coordinates, zero action signals | Deliver pointer input through the owning Qt windows. Require exactly one action signal per selection. |
| 3dgs-depth | Far green core sampled 3 pixels wide after pan and zoom | 11 pixels |
| 2dgs-depth | Far green core sampled 1 pixel wide after orbit | 17 pixels |

Direct widget input did not establish the window input state needed to open and select from the popup on this Qt platform. A separate Qt split-button experiment reproduced this in fresh processes. Waiting longer or adding a widget move was insufficient. Sending the opening click through the Qt window-system path enabled the menu selection. The test uses the same QtGui entry points as QtTest window input.

The old far point had the same lateral scale at twice the depth. The oblique view and the two-pixel sampling grid left too few saturated pixels for the original width check. The near and far controls now have matching nominal horizontal angular size, with a smaller projected occlusion control. The source and view positions, camera intrinsics, colors, 880 by 494 canvas, mouse motion, sampling stride, required width above four pixels, eight-pixel alignment limit and occlusion tests are unchanged.

## Result

The complete executable returned 0 twice, with 12 of 12 stages and 317 passing checks per run. The Chinese run captured frames and the English run used no capture directory. Each backend exercised the menu, Ctrl+Shift+I, navigation and three UI languages. Maximum observed near or far center offset was 2 pixels. Original file and checkpoint comparisons, ambiguous ownership, replacement rejection and review helper cancellation passed. A separate Japanese main-window run retained all 14 synthetic inputs and the prior geometry report through cancellation and hash mismatch.

Only the test translation unit was rebuilt against the verified RC26 object set. These are results for synthetic data and software OpenGL. Windows, physical GPUs, field imagery and surveying accuracy remain unverified.
