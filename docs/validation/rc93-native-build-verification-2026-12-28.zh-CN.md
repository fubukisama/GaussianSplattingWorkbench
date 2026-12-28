# RC93 验证记录 · RC91 原生程序在 Linux 上的构建与无窗口测试

2026-12-28。**从正式 CMake 入口链接了主程序，13 项定向 CTest 在补齐解释器依赖后均通过。** 主程序的无窗口裁剪也通过了写出、拒绝覆盖和换名重试。产品源码、构建规则及测试阈值均未修改。

| 核对项 | 实际值 |
|---|---|
| [RC91 源码](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/8bf840a36af430b3d19acd60b797dbdc6f274437) | `8bf840a36af430b3d19acd60b797dbdc6f274437` |
| Git tree | `c365dab37e522393853b3cdd9d227f7c5661916d` |
| 原生子树 | `c390b4a00ec11bd4bd24131fa9ad72f15c37bb81`，1,046 个文件逐项核对 Git blob 与大小 |
| Linux 产物 | `Gaussian Scene Workbench`，x86-64 ELF，31,498,656 字节 |
| 本次二进制 SHA-256 | `de9b14cc4469bdaaf493ff58c82be91fe08d8c4cb1a2a22b2c033a613963788a` |
| 证据 | [命令、依赖摘要、退出记录及选测明细](rc93-native-build-verification-2026-12-28.json) · [合成裁剪复跑脚本](rc93-native-build-verification-2026-12-28.py) |

## 构建条件与范围

在 Debian 13.7 x86-64 上使用 GCC 14.2.0、CMake 3.31.6、Ninja 1.12.1、Qt 6.8.2、Xerces-C 3.2.4、zlib 1.3.1 和 zstd 1.5.7。使用项目默认的 Linux 单配置构建，`CMAKE_BUILD_TYPE` 为空，`BUILD_TESTING=ON`。未指定额外优化参数。时间为该次云端执行记录，不用于推断桌面性能。

- 用 Debian archive keyring 和 `sqv` 验证 trixie 13.8 的 InRelease。三份签名通过。核对其中 main/binary-amd64/Packages.xz 的 SHA-256 和长度，再逐包核对 24 个 deb。复用 14 个，新取 10 个共 3,106,276 字节。仅用 `dpkg-deb -x` 提取到隔离目录。
- 补齐 `qt6-svg-dev` 6.8.2-3、Qt SVG 运行库、Test、LinguistTools 与 `lprodump`、XKB、Vulkan 头文件及 Ninja。通过隔离目录中的链接使用已有 Qt 6.8.2 运行库和两份 Qt 基础翻译。SVG 两个库与同版已核验包逐字节匹配。CMake 实际找到了 XKB 1.7.0 和 Vulkan 头文件。
- 复用 [RC86 的 libE57Format 3.5.0](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8bf840a36af430b3d19acd60b797dbdc6f274437/docs/validation/rc86-e57-compatibility-2026-12-28.zh-CN.md)。复查原始归档 SHA-512、静态库 SHA-256、头文件及 CMake 导出配置。未更改系统环境。
- 首次提前探测时，LASzip 与部分 Qt 源文件尚未取齐，CMake 生成退出 1。补齐编译输入后使用新的构建目录，配置、生成均成功。其余非编译文件到齐后再次独立生成，归一化构建目录后 570 条编译命令和 190 个 CTest 名称完全一致。测试结束重核全部 1,046 个原生文件及另外 11 个构建脚本、说明等文件。未获取完整发布载荷。

下列命令使用隔离目录的 `source/native`、`sdk/usr` 和 `codec`。`SDK` 指向 `sdk/usr` 的绝对路径，`X` 指向其 `lib/x86_64-linux-gnu`。`PATH`、`LD_LIBRARY_PATH` 和项目临时目录见 JSON。把本页脚本按原字节保存为 `smoke.py`。

```bash
cmake -S source/native -B build -G Ninja -DCMAKE_PREFIX_PATH="$SDK;$PWD/codec" -DXercesC_INCLUDE_DIR="$SDK/include" -DXercesC_LIBRARY="$X/libxerces-c.so" -DGSW_QTBASE_zh_CN="$SDK/share/qt6/translations/qtbase_zh_CN.qm" -DGSW_QTBASE_ja="$SDK/share/qt6/translations/qtbase_ja.qm" -DCMAKE_INSTALL_PREFIX="$PWD/unused" -DBUILD_TESTING=ON -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
ctest --test-dir build --show-only=json-v1
timeout 310 cmake --build build --parallel 5 --target gsw_text_point_tests gsw_ptx_tests gsw_e57_field_tests gsw_project_package_tests gsw_smoke_settings_tests -- -k 3
ctest --test-dir build --output-on-failure --no-tests=error -R '^(text_point_fields|ptx_cyclone_scans|e57_station_fields|native_portable_project|native_translation_catalog|smoke_test_settings)$'
timeout 960 cmake --build build --parallel 5 --target GaussianSceneWorkbench -- -k 3
python3 -B smoke.py "build/Gaussian Scene Workbench" smoke-evidence
```

首次成功配置用时约 3 秒，首组测试目标编译 21 秒，主程序目标在已有公共依赖的基础上另用 222 秒，第二组测试目标 70 秒，均退出 0。三种语言的 `lrelease` 各生成 3,112 条完成项。主程序构建日志有 245 条编译警告，包括 193 条字段初始化缺省和 38 条缩进歧义。两组测试目标构建各有 1 条弃用警告。没有关闭组件或抑制诊断。

## 选测与失败复核

| 执行 | 结果 | 耗时 |
|---|---|---:|
| 首组翻译目录、E57、PTX、文本点、测试设置、可移植工程 | 6/6 通过 | 2.44 秒 |
| 扩展工程文档、生成历史、模型导出、Full Mip PLY、资源账本、场景格式、CPU 深度排序 | 6/7 通过，`model_export` 失败，CTest 退出 8 | 12.06 秒 |
| 只复测 `model_export` | 1/1 通过，退出 0 | 6.25 秒 |

初次 13 项中 12 通过、1 失败。[模型导出子进程](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8bf840a36af430b3d19acd60b797dbdc6f274437/native/src/ModelExport.cpp#L580) 将 `PYTHONPATH` 设为项目根目录。仅靠外部 `PYTHONPATH` 提供 `plyfile` 时，记录相机坐标、点场景编辑、共享导出这三项均报告 `ModuleNotFoundError`。使用 Python 3.12.16 的无 pip 隔离环境，将已有 `plyfile` 1.0.3 及对应元数据链接到该环境的 `site-packages`，保持 NumPy 2.3.5、Pillow 13.0.0 及原生二进制不变。没有改变产品设置环境变量的逻辑。复测三项均通过，导出组从 57 通过、3 失败、3 跳过变为 60 通过、0 失败、3 跳过。

最终按每个 CTest 的最后一次执行计，13 项通过，177 项未选。9 个有 QtTest 汇总的套件内含初始化与清理行，复测替换首次导出结果后共 262 行通过、0 失败、6 跳过。跳过的是指定真实网格、坐标、Gaussian 烘焙、SPZ、GPU 训练模型及 Full Mip 训练产物。这些行不与 CTest 项数相加。`workspace_document` 实际包含混合 E57 站点往返、定尺度纹理及单位重载、网格分页和工作流路径检查。历史环境的失败记录仍保留。

## 已链接程序的实际入口

[命令说明](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8bf840a36af430b3d19acd60b797dbdc6f274437/docs/SOURCE_CLOUD_CROP.md) · [入口分流](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8bf840a36af430b3d19acd60b797dbdc6f274437/native/src/main.cpp#L160)。`--crop-point-cloud` 与内部裁剪进程在创建 QApplication 之前走 QCoreApplication。用带中日文和空格的新路径写入 6 行 ASCII PLY。按 `--bounds 0,0,0,2,1,1 --grid 2,1,1` 保留 4 行，两块各 2 行。核对上下界、共享面、行号、单位注释、RGB、强度、有效位、有效零值和无效占位的逐字节输出，文件回执等于命令行 JSON。源摘要保持不变。

首次输出退出 0，同目录再写退出 2 且旧结果未变，换新目录退出 0。两次成功的 `crop.json` 与两份 PLY 的 SHA-256 分别相同。命令只能证明该无窗口路径。未执行其余图形测试、完整所有目标构建、安装打包、Windows 启动、OpenGL 渲染、硬件 GPU、实测扫描或训练。

## Windows 验收步骤（尚未执行）

在授权的隔离 Windows 测试机上准备干净的 RC91 工作树，使用 MSVC 2022 x64 开发者 PowerShell、Python 3.12、CMake ≥ 3.24、Ninja、匹配的 Qt 6.8.3 开发环境及项目要求的 x64 编解码依赖。先依照 [原生依赖说明](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/8bf840a36af430b3d19acd60b797dbdc6f274437/docs/NATIVE_SOURCE_DISTRIBUTION.md) 设置好编译与运行库路径。下例假定 `GSW_QT_PREFIX` 和 `GSW_NATIVE_CODEC_PREFIX` 已指向对应的 CMake 前缀。将本报告旁的 [复跑脚本](rc93-native-build-verification-2026-12-28.py) 单独保存，在源码目录外用 `RC93_SMOKE` 指定脚本完整路径。命令从 RC91 仓库根目录运行，输出使用新的临时目录。

```powershell
$ErrorActionPreference = 'Stop'
if ((git rev-parse HEAD) -ne '8bf840a36af430b3d19acd60b797dbdc6f274437' -or
    (git rev-parse 'HEAD^{tree}') -ne 'c365dab37e522393853b3cdd9d227f7c5661916d' -or (git status --porcelain)) { throw 'Check clean RC91' }
if (!$env:GSW_QT_PREFIX -or !$env:GSW_NATIVE_CODEC_PREFIX -or !$env:RC93_SMOKE) { throw 'Missing paths' }
if ((Get-FileHash -Algorithm SHA256 -LiteralPath $env:RC93_SMOKE).Hash -ne '3a80edf47d44b00e95a93e2e14af6e29865a17cbb3982644e791ec4b9b1bd5af') { throw 'Check smoke script' }
$b = Join-Path $env:TEMP ('gsw-rc93-' + [guid]::NewGuid())
$date = (Get-Content native/build_manifest.json -Raw | ConvertFrom-Json).releaseDate
cmake -S native -B $b -G Ninja -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release `
  "-DGSW_RELEASE_DATE=$date" "-DCMAKE_PREFIX_PATH=$env:GSW_QT_PREFIX;$env:GSW_NATIVE_CODEC_PREFIX"
if ($LASTEXITCODE) { throw 'Configure failed' }
cmake --build $b --target GaussianSceneWorkbench gsw_e57_field_tests gsw_ptx_tests gsw_text_point_tests gsw_project_package_tests gsw_smoke_settings_tests
if ($LASTEXITCODE) { throw 'Build failed' }
ctest --test-dir $b --no-tests=error --output-on-failure -R '^(text_point_fields|ptx_cyclone_scans|e57_station_fields|native_portable_project|native_translation_catalog|smoke_test_settings)$'
if ($LASTEXITCODE) { throw 'CTest failed' }
$exe = Join-Path $b 'Gaussian Scene Workbench.exe'
Get-FileHash -Algorithm SHA256 -LiteralPath $exe
python -B $env:RC93_SMOKE $exe (Join-Path $b 'crop-check')
if ($LASTEXITCODE) { throw 'CLI smoke failed' }
```

应核对六项均有执行、裁剪回执为 `[0,2,0]`、每块 2 行、换名输出一致，并单独保存该机的构建记录。不同平台的程序哈希不要求一致。部署须另行授权与备份。部署后仍需分别核验常用快捷方式的目标、实际启动进程的路径及对应已批准程序的 SHA-256，另做窗口操作、GPU 和回滚验收。不得以旧版号、历史安装器或本报告判定已更新。
