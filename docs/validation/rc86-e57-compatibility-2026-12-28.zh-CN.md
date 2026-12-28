# RC86 · 原生 E57 多站导入复核

[RC82 固定源码](https://github.com/fubukisama/GaussianSplattingWorkbench/commit/00fb0fd7ba75110b622913657c4006be38418716) · [官方格式写入与 QtCore 驱动](rc86-e57-compatibility-2026-12-28.cpp) · [独立逐点核对](rc86-e57-compatibility-2026-12-28.py) · [依赖版本、摘要及两轮结果](rc86-e57-compatibility-2026-12-28.json)

在 Linux 上实际调用[导入窗口](../../native/src/E57Window.cpp)交给后台的 [gsw::readE57Stations](../../native/src/E57Import.cpp)。三个合成 E57 文件共六站，36,017 条记录中有 4 条坐标无效。**36,013 个输出点逐条核对通过**。另有两种拒绝和十次取消，均无残留并可在同一工作目录重试。没有复现需改动产品的兼容问题。本分支只增加复核材料。

## 实测数据

|来源|站序与记录|核对结果|
|---|---|---|
|[仓库双站样本](../../native/tests/e57/README.md)|West、東站，各 1,617 → 1,617|大坐标平移，第二站绕 +Z 旋转 90°，8 位 RGB，强度 12.125 至 36.125|
|官方写入器，第一站|測站 A，6 → 4|原点有效，未声明姿态，两种无效坐标被剔除。16 位有效黑色、缺色原通道、显示灰、有效零与缺测零强度可区分|
|同文件第二站|測站 A，4 → 3|同名不同 GUID，球坐标按弧度展开，再旋转平移一次。强度以缩放整数写入，范围与前站共用 0 至 100|
|同文件第三站|C，2 → 2|缩放整数 XYZ，单独平移，无强度和颜色字段，未生成虚假通道|
|官方写入器，跨块|Boundary，32,771 → 32,770|首块末尾无效坐标剔除，次块首条缺测保留原强度 200。其余 32,769 个有效零强度点的范围为 [0, 0]，显示码为 128|

- 仓库样本由 [pye57 生成器](../../.github/qa/e57/make_fixture.py)预先写入，本次只解压并核对固定 SHA-256。新样本通过官方 Writer 生成。两条路径都运行相同的原生读取器。pye57 是另一个写入入口，未把它计作完全独立的底层编解码实现。
- 逐站核对 PLY 标头、米单位、属性类型与顺序、嵌入的站记录和返回元数据。独立计算每个点的 XYZ、强度、颜色与有效标志，核对原始记录顺序。球坐标换算容差为每轴 10⁻¹² m，四元数分量容差为 10⁻¹⁴，其余已知量直接比较。容差只用于数值检查，不能推断测量精度。
- 运行[仓库原有测试](../../native/tests/E57FieldTests.cpp)通过。新增脚本拒绝末站没有有效三维点的整批文件及缺最后 1,024 字节的副本。另在三个合法文件的不同阶段取消 10 次，含第一遍、跨块、前站写入后和 100% 回调。每次检查取消和错误状态、暂存目录及图层。12/12 次在原临时目录重新读取合法文件，返回结果与完整 PLY 字节均等于基准。
- 外层测试对每份输入在运行前后计算 SHA-256。五份输入均未改变。原生产核心在结束时检查源文件大小和修改时间。这里的独立摘要核验没有改变它的行为。两轮分别重建合成样本并执行全套脚本，报告 SHA-256 都是 `fd78b62a3fd6481db0895793d2ab414e90b64c8822e8ffca0973ec9a05700ef5`。表中数量只计一轮。

## 核实的版本

[工程 CMake](../../native/CMakeLists.txt) 要求 CMake 3.24 及以上，并调用 `find_package(E57Format 3.2 CONFIG REQUIRED)`。[E57 工作流](../../.github/workflows/native-e57.yml)和 [Windows 工作流](../../.github/workflows/native-windows.yml)通过 vcpkg 安装 libe57format，在核对的调用中没有指定精确版本快照。3.2 是兼容性要求。本次固定 [vcpkg 版本清单](https://github.com/microsoft/vcpkg/blob/d7d5eee2611cd25a114e65ac4d148738f206be81/ports/libe57format/vcpkg.json)和[归档 SHA-512](https://github.com/microsoft/vcpkg/blob/d7d5eee2611cd25a114e65ac4d148738f206be81/ports/libe57format/portfile.cmake)，采用[官方 libE57Format 3.5.0](https://github.com/asmaloney/libE57Format/tree/8d55d5d8f11b778e4e8f5d176857ad96bd488a3e)。实际执行上游生成的版本判据，3.2 请求通过，同主版本且不精确相等。未测试 3.2.0 二进制或其他发行版。

Debian 13 x86-64，GCC 14.2.0，QtCore 6.8.2，Python 3.12.16。通过 Debian 归档密钥验证 trixie 13.8 签名清单，再校验软件包索引及六个包的 SHA-256。仅在独立目录解包 CMake 3.31.6、Xerces-C 3.2.4 及必要依赖。构建上游静态库，使用随附 CRCpp、默认验证级别 1 和默认全部校验和检查，未安装系统依赖。Windows vcpkg 使用外部 CRCpp，本次未复现其完整工具链。

只验收 [E57 合约](../E57_STATIONS.md)中从文件到暂存图层的部分。未验证工程接纳、保存重开、渲染、真实扫描仪、GUI、Windows、GPU、全应用构建、发布或安装。

## 复跑

在含本分支和 RC82 文件的仓库根目录使用 Bash。需要已有的 Linux Qt 6.8.2 头文件、QtCore 运行库、GCC、Make、dpkg-deb、Git 和 Python 3.12。设置 `QT_HEADERS` 指向含 QtCore 的头文件目录，`PACKAGES` 指向已核验的归档目录。机器清单提供官方源路径和摘要，各 Debian 包以包名加 `.deb` 保存，官方源码包命名为 `libE57Format-3.5.0.tar.gz`。命令仅向临时目录解包与构建。换工具链时 E57 写入器版本标识可能改变文件摘要，仍需逐字段核对。

```bash
set -eu
: "${PACKAGES:?directory containing the six verified deb files and libE57Format-3.5.0.tar.gz}"
: "${QT_HEADERS:?directory containing QtCore}"
s=docs/validation/rc86-e57-compatibility-2026-12-28
d=$(mktemp -d)
export TMPDIR="$d"
python3 -B - "$s.json" "$PACKAGES" "$d" <<'PY'
import hashlib, json, subprocess, sys, tarfile
from pathlib import Path
data = json.loads(Path(sys.argv[1]).read_text())
env = data["environment"]
src, dst = Path(sys.argv[2]), Path(sys.argv[3])
for path, blob in data["verified_git_blobs"].items():
    actual = subprocess.check_output(["git","hash-object",path], text=True).strip()
    if actual != blob:
        raise SystemExit("wrong source " + path)
for name, entry in env["debian"]["packages"].items():
    package = src / (name + ".deb")
    if hashlib.sha256(package.read_bytes()).hexdigest() != entry["SHA256"]:
        raise SystemExit("wrong package " + name)
    subprocess.run(["dpkg-deb","-x",package,dst/"debian"], check=True)
archive = src / "libE57Format-3.5.0.tar.gz"
if hashlib.sha512(archive.read_bytes()).hexdigest() != env["codec"]["archive_SHA512"]:
    raise SystemExit("wrong E57 archive")
with tarfile.open(archive) as f:
    if not all(m.isdir() or m.isfile() for m in f):
        raise SystemExit("unexpected archive entry")
    f.extractall(dst,filter="data")
PY
D="$d/debian/usr"
X="$D/lib/x86_64-linux-gnu"
E="$d/libE57Format-3.5.0"
B="$d/codec"
export LD_LIBRARY_PATH="$X${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
"$D/bin/cmake" -S "$E" -B "$B" -DE57_BUILD_SHARED=OFF -DE57_BUILD_TEST=OFF -DE57_RELEASE_LTO=OFF -DCMAKE_BUILD_TYPE=Release -DXercesC_INCLUDE_DIR="$D/include" -DXercesC_LIBRARY="$X/libxerces-c.so"
"$D/bin/cmake" --build "$B" --target E57Format --parallel 2
flags=(-std=c++20 -O2 -fPIC -DNDEBUG -Inative/src -I"$QT_HEADERS" -I"$QT_HEADERS/QtCore" -I"$E/include" -I"$B" -I"$D/include")
links=("$B/libE57Format.a" -L"$X" -lxerces-c -l:libQt6Core.so.6 -pthread)
g++ "${flags[@]}" -c native/src/E57Import.cpp -o "$d/reader.o"
g++ "${flags[@]}" native/tests/E57FieldTests.cpp "$d/reader.o" "${links[@]}" -o "$d/fields"
g++ "${flags[@]}" "$s.cpp" "$d/reader.o" "${links[@]}" -o "$d/probe"
"$d/fields"
python3 -B "$s.py" "$d/probe" > "$d/result.json"
sha256sum "$d/result.json"
printf 'Results in %s\n' "$d"
```
