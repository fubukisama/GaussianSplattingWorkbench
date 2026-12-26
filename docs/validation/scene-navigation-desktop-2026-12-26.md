# Desktop navigation acceptance, 2026-12-26

The original RC19 candidate reduces CPU time spent processing resets and wheel input in the larger hidden-active scenes. The complete Linux desktop test also revealed a pre-existing problem with the initial view. The active source could finish loading before visible layers, leaving the camera fitted to provisional bounds. This increment finishes the automatic fit once the visible layers are ready if the same hidden source is still active and the view remains untouched. It preserves a wheel zoom made in the interim.

## Tested builds

- A is RC19 `4703c9b1aabfce691993e098d3571dece0e783f3`.
- B is the original candidate `21c9cff457a9e61fc2e31e7eee49aac025b368c7`.
- C is the incremental fix and regression test in this revision. The only additional production change is in `NativeViewport::startSceneLoad`.

The cloud host used Qt 6.8.2 with a test-only virtual display adapter and Mesa 25.0.7 EGL 1.5 pbuffers. The renderer reported desktop OpenGL 4.5 core and llvmpipe (LLVM 19.1.7, 256 bits). The measured widget had 4 samples, matching the default request. The main window was 1360 × 864, with an 806 × 537 viewport and device pixel ratio 1. The adapter waited for software rendering to finish before each swap. The scene, display quality, zoom-to-cursor setting and project format were unchanged across versions.

GCC 14.2 compiled the viewport with `-O2`. Other desktop modules reused matching `-O0` build objects. These absolute times are specific to this test build. All three builds used the real main function, project loader and main window. A common observer delivered Qt window-system Home key press/release, clicks on the Scene menu and Reset View item, and wheel input at an offset from the viewport center. Each step verified exactly one corresponding command or wheel event and waited for a newly rendered frame serial and `frameSwapped`. External Qt observation also verified the Home shortcut in four executables without a linked driver, including the original RC19 build and the rebuilt and reverted candidates. Their 96-layer viewport PNG files matched byte for byte.

## Initial fit, navigation and persistence

The fixed synthetic projects combined ordinary point clouds, 3DGS, 2DGS and triangle meshes. Three sizes contained 8, 96 and 512 layers with 15,112, 48,608 and 198,784 vertices. They had 6, 82 and 438 visible layers respectively when the active layer was hidden, and one more when shown.

| Check | A | B | C |
|---|---:|---:|---:|
| Fresh hidden-active view matches Home after loading | 1/9 | 1/9 | 9/9 |
| Fresh visible-active view matches Home | 9/9 | 9/9 | 9/9 |
| Reopen after moving a layer and hiding the active layer, initial view matches the prior fit | 0/3 | 1/3 | 3/3 |
| Reopen after explicit reset, prior fit restored | 3/3 | 3/3 | 3/3 |

The regression control serialized the small test fixture loads. B finished at target (8, 0, 0) with distance 27.4343, while Home gave (9.5, 0, 0) with distance 21.8014. C passed both this check and the intervening-wheel case. The full scene visibility and multi-scene smoke suites passed. Other successful checks included 133 Qt results including lifecycle entries, 27 display mapping checks and 17 localization tests.

Of 216 paired actions per comparison, all 144 reset results matched for both A/B and A/C. All actions with identical incoming cameras had identical outgoing cameras (202/202 A/B and 200/200 A/C). In each comparison 8 wheel results differed when the incoming view differed on opening. The next reset converged. The saved projects do not specify an arbitrary live camera pose. Reopening was checked against the fitted view.

Nine save/reopen workflows clicked model rows, hid and showed the active layer, switched representation, moved a layer with G, X, 2, Enter and saved from the menu. Layer identity, visibility, transforms, selection and vertex counts were checked. The 15 corresponding viewport captures matched across all three versions, including every post-reset reopening. Each source project was copied to a fresh working directory.

## Timing observations

There were 54 new timing processes and 648 measured actions. Each size and visibility state had three runs per version, rotating which action came first. Each action block contained one first input followed by three further inputs, each with a distinct composed frame. A/B order alternated. C included additional independent runs. No outliers were discarded. The [measurement table](scene-navigation-desktop-2026-12-26.csv) includes all states, process-first timings, block-first maxima, warm medians and P95, and process peak RSS. A process-first value has one sample per specific combination. The operating system file cache was left intact.

The following warm medians use 9 events per cell in the 512-layer hidden-active case. Dispatch includes routing through the main window. Menu activation starts at the click on the item, with opening time recorded separately. Frame time includes dispatch and software composition.

| Operation | Dispatch A / B / C, µs | Frame A / B / C, ms |
|---|---:|---:|
| Home | 1787.97 / 657.11 / 671.29 | 165.36 / 168.82 / 168.30 |
| Menu reset | 1804.29 / 825.49 / 821.32 | 175.74 / 169.38 / 170.48 |
| Wheel | 2895.07 / 1260.91 / 1290.86 | 194.43 / 206.77 / 168.68 |

For A/C, restricting wheel timings to the six warm pairs with identical incoming cameras yielded 2889.98 vs 1275.01 µs for dispatch and 181.27 vs 176.18 ms through composition. C won all six dispatch comparisons. Home dispatch improved in all nine matched warm pairs, while its frame median increased by 2.94 ms. Peak RSS in MiB was 384.62 / 392.15 / 389.40. There is no demonstrated memory saving or uniform improvement in time to a composed frame.

Slow first inputs remain visible. A/B/C process-first Home dispatch for the 96-layer visible-active case was 86 / 93 / 195 µs. The slowest first Home in any 512-layer visible-active block reached 744 ms on C versus 678 ms on A. The visible-active warm Home median on C was 66.41 µs versus 64.67 µs on A. Results do not establish a visible-active Home improvement.

A separate clean checkout reproduced the candidate executable byte for byte. Reverse application restored the original candidate tree and executable bytes. These tests cover the Linux main window, synthetic data and software-composed viewports. Physical keyboard and mouse devices, a physical display, Windows, hardware GPU rendering, production frame rates, CUDA and private projects remain unverified.
