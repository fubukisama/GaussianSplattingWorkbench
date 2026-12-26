# RC26 Linux 复验步骤

这些命令只构建桌面端及指定测试。先在独立目录准备原始输入和依赖，避免复用旧对象。以下用 `$QA` 表示本目录的绝对路径，用 `$REPO` 表示已包含原始 RC26 的仓库。工作目录应位于仓库外。原始程序与两个可选测试程序各有自己的路径。

## 编译环境

[原生程序构建说明](../../NATIVE_SOURCE_DISTRIBUTION.md)列出 C++20、Python 3.12、Qt、压缩库及 E57Format。本文使用[扫描测试说明](../../SCAN_IMPORT_RESPONSIVENESS.zh-CN.md)中 Linux Qt 6.8.2 的 `-O0 -DNDEBUG` 配置。Windows 打包所用 Qt 版本和本次 Linux 检查不同。

本次系统已有 GCC、Python、部分 Qt 6.8.2 运行库、Qt 翻译、Mesa、X11、Xauthority 工具、Xerces-C 3.2.4 运行库及 zlib、Zstandard 开发包。[Debian 包清单](debian-amd64.tsv)仅列本轮补齐的 28 份文件，不能单独替代完整系统依赖。

- 普通账户无 sudo。使用 Debian 官方 trixie/main amd64，发行索引日期为 2026-11-21，版本 13.8。用系统 Debian archive keyring 和 `sqv --cleartext` 验证签名，三份签名验证通过。以认证后的 Release 中的 SHA-256 校验 Packages.xz，以 Packages 中的长度和 SHA-256 校验每个 .deb，合计 29,083,632 字节。
- InRelease 的 SHA-256 为 `bfacad4ca61899ce20d4a0d439f29339f66541561b67506364efb88e27dee870`。Packages.xz 的 SHA-256 为 `be3d7d96a040eda0505c1808cccc67f183bbc05dff0842c50f88e6c396557412`。稳定发行索引会更新，此清单记录当时的输入。使用新索引时需重新验证包与版本。
- 用 `dpkg-deb --extract` 逐包解到工作目录下的 `sdk`，没有执行包维护脚本。在该私有前缀内补齐指向系统已有的同版本动态库的符号链接。Xerces-C 的实际共享对象名是 `libxerces-c-3.2.so`，需让 `libxerces-c.so` 正确指向它。第一次 E57Format 链接误选非 PIC 静态库，显式选择共享库后成功。
- [E57Format 上游](https://github.com/asmaloney/libE57Format/tree/4e4b58f8a742ebf1b6b6f2eba2fdf7ace380d18f)由主仓库 [第三方声明](../../../THIRD_PARTY_LICENSES.md)指定。核对 v3.4.1 的提交，关闭上游子模块更新和额外测试。主程序未使用预编译的 Workbench 组件。
- CPU 回归检查复用已配置的 Python 3.12，NumPy 2.3.5、Pillow 12.3.0 和现有项目虚拟环境中的 plyfile 1.1.5。核对 [回归依赖](../../../scripts/requirements-native-checks.txt) 及 plyfile 的 RECORD 哈希后，只将该模块加入测试 PYTHONPATH。
- LAS 独立读取器遵照 [项目专用依赖](../../../native/tests/las/requirements.txt) 和 [隔离安装方法](../../../native/tests/las/prepare_qa.py)，只用 PyPI 上这两个固定版本的 wheel。laspy 2.6.1 对应 SHA-256 `44c4d3c38fcef81cdb9201a0b98e5e4f09831c98d2ec1335b9ee59da16a37349`，lazrs 0.7.0 CPython 3.12 Linux x86_64 对应 `051503a48d2db393230adc5442b484edcc1c8d089d8cc82dbb079faf6b2477c8`。比对官方元数据后在独立目录离线安装，只在验证时使用。

## 独立目录与构建

以下示例使用 Bash 和已备好的私有 SDK。常规系统开发环境可用自己的 Qt、编解码库及工具前缀。将 Qt 基础翻译路径指向对应的已安装目录。

```bash
set -eu
export TOP="$PWD" PREFIX="$PWD/sdk/usr" MULTI=x86_64-linux-gnu
export PATH="$PREFIX/bin:$PREFIX/lib/qt6/bin:$PATH"
export LD_LIBRARY_PATH="$PREFIX/lib/$MULTI:$TOP/e57/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export CMAKE_PREFIX_PATH="$PREFIX:$TOP/e57"
export PKG_CONFIG_PATH="$PREFIX/lib/$MULTI/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
export QT_PLUGIN_PATH="$PREFIX/lib/$MULTI/qt6/plugins:/usr/lib/$MULTI/qt6/plugins"
export CCACHE_DISABLE=1 PYTHONDONTWRITEBYTECODE=1
git -C "$REPO" worktree add --detach "$TOP/rc26" a31f9bbcc05b48abb639d8768d6861ca0ab2be2f
test "$(git -C rc26 rev-parse 'HEAD^{tree}')" = f174a35d047768472ec3904de62644315e132967
test -z "$(git -C rc26 status --porcelain)"
test ! -e build
git clone --depth 1 --branch v3.4.1 https://github.com/asmaloney/libE57Format.git e57-source
test "$(git -C e57-source rev-parse HEAD)" = 4e4b58f8a742ebf1b6b6f2eba2fdf7ace380d18f
cmake -S e57-source -B e57-build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DE57_RELEASE_LTO=OFF -DE57_BUILD_TEST=OFF -DE57_GIT_SUBMODULE_UPDATE=OFF \
  -DCMAKE_INSTALL_PREFIX="$TOP/e57" -DE57_BUILD_SHARED=ON \
  -DXercesC_LIBRARY_RELEASE="$PREFIX/lib/$MULTI/libxerces-c.so"
cmake --build e57-build --target install --parallel 3
cmake -S "$TOP/rc26/native" -B "$TOP/build" -GNinja -DBUILD_TESTING=ON \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS_RELEASE="-O0 -DNDEBUG" \
  -DCMAKE_C_FLAGS_RELEASE="-O0 -DNDEBUG" -DCMAKE_AUTOGEN_PARALLEL=1 \
  -DGSW_RELEASE_DATE="$(python3 -c 'import json; print(json.load(open("rc26/native/build_manifest.json"))["releaseDate"])')" \
  -DGSW_QTBASE_zh_CN=/usr/share/qt6/translations/qtbase_zh_CN.qm -DGSW_QTBASE_ja=/usr/share/qt6/translations/qtbase_ja.qm \
  -DPython3_EXECUTABLE="$(command -v python3)" \
  -DCMAKE_PREFIX_PATH="$PREFIX;$TOP/e57"
cmake --build build --target GaussianSceneWorkbench --parallel 4
sha256sum "build/Gaussian Scene Workbench" > binary.sha256
```

## 测试入口

每个输出目录都须是新路径。测试脚本在独立 Xvfb 窗口中运行，强制 Mesa llvmpipe。保留日志供本地查看，原始日志可能带有临时文件路径。部分 CTest 图形用例写死了 Windows QPA，Linux 直接执行相同的内置测试参数。仅运行下列有限集合。

```bash
cmake --build build --parallel 3 --target \
  gsw_generation_history_tests gsw_model_scale_coordinate_tests gsw_e57_field_tests \
  gsw_ptx_tests gsw_text_point_tests gsw_geometry_product_tests \
  gsw_scale_constraint_report_tests gsw_scene_display_mapping_tests gsw_model_export_tests
QT_QPA_PLATFORM=offscreen ctest --test-dir build -V --timeout 90 --no-tests=error \
  -R '^(generation_history|native_model_scale_coordinates|e57_station_fields|ptx_cyclone_scans|text_point_fields|native_geometry_product|scale_constraint_coordinate_report|native_scene_display_mapping)$'
QT_QPA_PLATFORM=offscreen ./build/gsw_model_export_tests \
  reportsConflictingPlyUnitsWithoutRescaling refreshesProjectionUnitNoticeOnPagedLoads \
  exportsSceneUnitsAndPreservesSourceCoordinates sceneUnitsCoverMeshFormatsAndMetadata \
  exportsCoordinatesAndBakesDoublePrecisionTransform arbitraryCameraScaleDoesNotInventMetres \
  unknownScaleCannotBeExportedAsImplicitMetreGlb
python3 -B "$QA/smoke.py" rc26 build core-run core
python3 -B "$QA/shortcut.py" "build/Gaussian Scene Workbench" key-run
```

在 LAS 测试前准备上述两个经核验的 wheel，放入 `las-wheels`。以下 CTest 与第一组有三项重叠。LAS GUI 测试可能卡在损坏输入的错误提示。若进度框和错误框同时存在，需单独记录交互经过，不能把有干预的结果当作无人值守通过。

```bash
python3 -I -B -m pip install --no-index --find-links=las-wheels --only-binary=:all: --no-deps \
  --no-compile --target "$TOP/las-site" -r rc26/native/tests/las/requirements.txt
export GSW_LAS_QA_SITE="$TOP/las-site" GSW_LAS_QA_TMP="$TOP/las-temp"
mkdir "$GSW_LAS_QA_TMP"
cmake --build build --target gsw_las_codec_probe --parallel 2
QT_QPA_PLATFORM=offscreen ctest --test-dir build -V --timeout 90 --no-tests=error \
  -R '^(e57_station_fields|las_point_exchange|ptx_cyclone_scans|text_point_fields)$'
python3 -B "$QA/smoke.py" rc26 build las-run las
export RC26_SYNTHETIC_LAS="$TOP/las-run/exchange/resident/originals/points-3.las"
python3 -B "$QA/shortcut.py" "build/Gaussian Scene Workbench" bad-las-entry
RC26_WAIT_ON_ALERT=1 python3 -B "$QA/shortcut.py" "build/Gaussian Scene Workbench" bad-las-delay
unset RC26_SYNTHETIC_LAS
```

[键盘驱动](shortcut.py) 仅在新建的私有 Xvfb 中发送按键，需可用的 xdotool 和 xprop。它用英文菜单项顺序和窗口标题定位，菜单、窗口管理器和语言变化会影响定位。默认测试导入合成 PLY 并按 Ctrl+E 确认导出。设置 `RC26_SYNTHETIC_LAS` 时只传入测试驱动生成的 format-3 样本，按仓库的构造方式去掉末尾五字节。测试通过菜单导入，等待错误提示后按回车，延时模式多等六秒。若两个窗口同时保持打开，驱动会试用 Esc 关闭进度框，返回 3 记录干预。最后只结束它自己启动的测试实例。

## 单独的扫描驱动与照片对照

[重链接脚本](relink_probe.py)仅用于可信的原始 GCC/Ninja 构建。它读取原目标生成的编译和链接参数，在新目录编译替换的一个对象并重链接，主程序和原对象均保留。扫描驱动采用仓库 [ScanImportUiTests.cpp](../../../native/tests/ScanImportUiTests.cpp) 替代 main，增加 E57 头文件路径。照片对照只替换测试源文件，先核对父提交与 native 差异。两者都是专用测试程序，不能用于交付。原程序照片检查单独运行，非零退出码应保留。Linux 上 `BackendLocator` 在指定前缀寻找 `python.exe`，照片测试在各自的输出目录创建一个指向所用 Linux 解释器的同名符号链接，并传给 `GSW_PREFLIGHT_TEST_PYTHON`。

```bash
python3 -B "$QA/relink_probe.py" scan rc26 build scan-probe --e57-include "$TOP/e57/include/E57Format"
python3 -B "$QA/smoke.py" rc26 build scan-run scan --probe scan-probe/probe
photo_rc=0
python3 -B "$QA/smoke.py" rc26 build photo-run photo || photo_rc=$?
printf 'RC26 photo suite exit = %s\n' "$photo_rc"
git -C rc26 fetch --no-tags origin 98760b703c7c58805d5b7328331f48f34a392405
python3 -B "$QA/relink_probe.py" photo rc26 build photo-probe
python3 -B "$QA/smoke.py" rc26 build photo-revised-run photo-revised --probe photo-probe/probe
sha256sum -c binary.sha256
test -z "$(git -C rc26 status --porcelain)"
```
