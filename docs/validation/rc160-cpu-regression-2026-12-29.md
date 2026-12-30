# RC160 · Linux CPU · 2026-12-29

[RC158 · 4605794325670bba73d2e65ae07fc1d333db7e10](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/4605794325670bba73d2e65ae07fc1d333db7e10) · [190 registrations, commands for the 18 selected entries and results](rc160-cpu-regression-2026-12-29.json) · [RC156](rc156-cumulative-clean-linux-2026-12-29.md) · [RC158](rc158-las-independent-and-paired-geometry-2026-12-29.md)

**中文**　18 个新增 CTest 入口全部通过，用时 14.97 秒。覆盖相机去畸变和取消、同名目录导入、带坐标记录的 PLY 导出、合成 Full Mip 文件及附件、工程恢复与另存、备份恢复和资源预算等。没有提供真实训练产物，Full Mip 内部一项按原规则跳过。未发现需要修复的产品缺陷。仅增加证据，未改运行逻辑、评价器、可选默认设置或 18 项训练来源。未验证 Windows、图形界面、GPU、训练或现场精度。

**日本語**　新たに選んだ CTest 18 件は 14.97 秒で全件合格しました。写真の歪み補正とキャンセル、同名フォルダーの取り込み、座標記録付き PLY の出力、合成 Full Mip と付属ファイル、プロジェクトの復元と別名保存、バックアップ復元、リソース予算などを確認しました。実際の学習結果を使う Full Mip の内部テスト 1 件は既定の条件でスキップしました。製品の変更はありません。Windows、画面操作、GPU、実学習、実測精度は未確認です。

**English**　All 18 additional CTest entries passed in 14.97 s. Checks covered camera undistortion and cancellation, import from same-named folders, recorded PLY export, synthetic Full Mip pairs, workspace recovery, Save As, backup restoration and resource accounting. One nested Full Mip check required a real training artifact and skipped. No product changes. Windows, interactive UI, GPU, training and field accuracy remain unverified.

## CTest

| Scope | Result |
|---|---|
| Inventory | All 190 names, command arguments and properties matched RC156 after normalizing the source and build locations. No labels were set. Excluded all 17 entries previously run across RC156 and RC158. This run left 172 entries unrun, including those 17. |
| Fresh build | Reused the isolated SDK. Verified 1,108 input blobs against RC158, including all 1,051 native files. Input digests matched after CTest. Built 13 test targets only. One Qt date/time deprecation warning in `PortableProject.cpp` at line 839. |
| Serial run | Exit 0 on the first run. 18 passed, 0 failed, 0 skipped at CTest level. Synthetic inputs and temporary files only. |
| Inside the entries | Python 98/98. Qt 128 body rows passed, 0 failed, 1 skipped. Qt's 152 passes include 24 setup and cleanup calls across 12 executables. One additional C++ executable checked pinhole math on CPU. |
| Skip | `native_quality_mip_ply` passed four synthetic test bodies. `actualTrainingArtifactLoadsAndReexportsWithoutSourceMutation` skipped because `GSW_QUALITY_MIP_REAL_FUSED_PLY` was unset. |
| Boundaries | The texture test checks array masks. The navigation and budget tests check math and state. No framebuffer, FPS, graphics device or real scan was measured. RC153 evaluation, optional tool defaults and the 18 training source identities are unchanged. |

## Replay · Linux Bash

Use the linked source, the RC156 SDK and the Python dependencies listed in the receipt. Set `S` to the Qt SDK prefix, `B` to the E57 prefix and `W` to the verified plyfile module directory. Start from the repository root with no external test fixtures configured. This example uses a fresh private directory.

```bash
(
  set -eu
  umask 077
  P=$(mktemp -d)
  N="$PWD/native"
  L="$S/lib/x86_64-linux-gnu"
  mkdir -p "$P/home" "$P/tmp/mip" "$P/tmp/workspace" "$P/logs"
  export PATH="$S/bin:$PATH" LD_LIBRARY_PATH="$L" PKG_CONFIG_PATH="$L/pkgconfig"
  export HOME="$P/home" TMPDIR="$P/tmp" PYTHONPATH="$W" PYTHONDONTWRITEBYTECODE=1 PYTHONNOUSERSITE=1
  export XDG_CONFIG_HOME="$HOME/config" XDG_CACHE_HOME="$HOME/cache" XDG_DATA_HOME="$HOME/data"
  export OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 GSW_UNTITLED_ROOT="$P/tmp/workspace"
  export GSW_QUALITY_MIP_TEST_ROOT="$P/tmp/mip" GSW_RECORDED_PLY_TEST_ROOT="$P/tmp/ply"
  unset DISPLAY WAYLAND_DISPLAY GSW_REAL_COORDINATE_PLY GSW_REAL_MESH_FIXTURE
  unset GSW_QUALITY_MIP_REAL_FUSED_PLY GSW_QUALITY_MIP_PREVIEW_FIXTURE GSW_CAMERA_BUNDLE_SAMPLE
  unset GSW_DIAGNOSTICS_EVIDENCE GSW_REVIEW_JOB GSW_GEOMETRY_TEST_ROOT
  cd "$P"
  cmake -G Ninja -S "$N" -B focused -DBUILD_TESTING=ON "-DCMAKE_INSTALL_PREFIX=$P/unused" "-DGSW_QTBASE_zh_CN:FILEPATH=$S/share/qt6/translations/qtbase_zh_CN.qm" "-DGSW_QTBASE_ja:FILEPATH=$S/share/qt6/translations/qtbase_ja.qm" "-DCMAKE_PREFIX_PATH=$S;$B" "-DXercesC_LIBRARY=$L/libxerces-c.so" "-DPython3_EXECUTABLE=$(command -v python3)" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
  cmake --build focused --parallel 4 --target gsw_rasterizer_pinhole_oracle gsw_native_tests gsw_quality_mip_ply_tests gsw_resource_budget_tests gsw_durable_artifact_store_tests gsw_external_backup_store_tests gsw_dataset_import_plan_tests gsw_smoke_settings_tests gsw_frame_rate_counter_tests gsw_upload_drain_budget_tests gsw_blender_view_navigation_tests gsw_transform_overlay_key_tests gsw_navigation_gizmo_tests
  ctest --test-dir focused -V -j 1 --no-tests=error -R '^(native_translation_validator_tests|native_texture_text_masks|native_camera_undistort|native_recorded_ply_export_contracts|rasterizer_pinhole_bounds|native_reconstruction_review_contracts|native_general_version_adoption|native_quality_mip_ply|resource_budget_ledger|durable_artifact_store|external_backup_store|dataset_import_plan|smoke_test_settings|frame_rate_counter|upload_drain_budget|blender_view_navigation|transform_overlay_key|navigation_gizmo)$' --output-junit "$P/logs/cohort.xml"
)
```

JSON SHA-256 `fa297c9689dda171b96df5127a1500a783a11753a805334e83ac4d3b1f5ece2e`
