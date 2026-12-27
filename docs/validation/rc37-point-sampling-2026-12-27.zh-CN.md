# RC37 普通标量 PLY 分块的有效颜色计数

基线为 `6ca68e016bcb9168ab1bb3419faaa094fe4be1e8`，树为 `21bf6caabf535b82ce8430026d5137bd1f94595b`。本候选只改动 [SourceCropPly.cpp](../../native/src/SourceCropPly.cpp) 中一次性的表头识别。没有改动文件格式、点的取舍、原始行、强度统计或已有成果。

## 从源文件到统计值

[原始点云分块裁剪](../SOURCE_CLOUD_CROP.md) 保留任意标量字段。[PLY 读取器](../../native/src/PlyPointCloudLoader.cpp) 的 `findProperty` 忽略大小写，并分别查找红、绿、蓝通道。原裁剪器只要见到小写的 `red`、`r` 或 `diffuse_red` 就认定有 RGB。两个重合点仅带 `red` 时，源行完整，颜色有效数却为 2。完整的 `Red Green Blue` 反而计为 0。

本改动要求三种通道齐全，每个通道沿用读取器已有的长名、单字母和 `diffuse_*` 别名。重复的同色别名只算一种通道。原有逐行有效标记照常生效。[Partition::append](../../native/src/SourceCropPartition.cpp) 累计 `Bucket::validColor`，[runWorker](../../native/src/SourceCloudCrop.cpp) 将其直接写入 `crop.json` 的 `validColorCount`。本次实测到分块计数及落盘的 PLY，清单映射核对到源码。

## 合成数据与结果

每份文件 11 行。三种编码为 ASCII、二进制小端、二进制大端。对照值直接按原始编号列出，未使用被测空间分块算法计算期望值。

| 控制 | 每版次数 | RC37 通过 | 候选通过 |
| --- | ---: | ---: | ---: |
| 三种编码 × m/cm × 正序/倒序 × 分块、框内、框外、重复分块 | 48 | 48 | 48 |
| 三种编码 × 10 组完整、缺失或混合别名的颜色字段 | 30 | 9 | 30 |
| 合计 | 78 | 57 | 78 |

每版 174 个非空输出块、618 行，逐块核对文件名、点数、原始行字节及顺序、强度有效数和范围。核对输入字节及 SHA-256。12 对重复分块的统计与文件字节一致。原版 15 次多计、6 次漏计，均为颜色统计。每次异常只涉及单个框内输出块。见[原始计数与差异](rc37-point-sampling-2026-12-27.json)。

- 各轴取 0 至 2 m 或 0 至 200 cm，坐标和边界同时缩放。内分界两侧分别放置相邻的可表示双精度数。两套输入验证相同成员关系，不推断单位或自动换算。
- 框内 9 行、框外 2 行。2×2×2 中只有 5 块非空。编号 3、4 同坐标、不同属性，均归入较高索引块。逆序输入按逆序保留，未要求输出顺序独立于输入。
- 每个原始编号与其位置、RGB、强度、有效标记及自定义字段按原字节对应。有效强度 0 与无效强度分开检查。原始编号由测试文件提供。
- 两种构建分别使用已核对源码的现成分块对象和直接编译的分块源码。每版两次测试的标准输出逐字节相同，表内不重复计数。

## 复跑

使用 Linux、GCC 14.2、QtCore 6.8.2 和 Python 3.12.16。以下命令在候选仓库根目录运行，需已有 Qt6Core 开发环境和可读取的基线提交。使用新的临时目录保存小型探针。基线测试应返回 1 并列出 21 处颜色差异，候选应返回 0。其余断言失败会中止脚本。

```sh
set -eu
p=docs/validation/rc37-point-sampling-2026-12-27
d=$(mktemp -d)
git show 6ca68e016bcb9168ab1bb3419faaa094fe4be1e8:native/src/SourceCropPly.cpp > "$d/base.cpp"
for v in base fixed
do
  reader=native/src/SourceCropPly.cpp
  if [ "$v" = base ]; then reader="$d/base.cpp"; fi
  g++ -std=c++20 -pipe -Os -fPIC -DNDEBUG -DQT_NO_DEBUG -Inative/src \
    $(pkg-config --cflags Qt6Core) "$p.cpp" "$reader" native/src/SourceCropPartition.cpp \
    $(pkg-config --libs Qt6Core) -s -o "$d/$v"
  rc=0
  python3 -B "$p.py" --buckets "$d/$v" > "$d/$v.json" || rc=$?
  python3 -B - "$p.json" "$d/$v.json" "$v" "$rc" <<'PY'
import hashlib, json, pathlib, sys
reference, actual, version, status = sys.argv[1:]
expected = json.loads(pathlib.Path(reference).read_bytes())[version]
assert int(status) == expected["exit"]
assert hashlib.sha256(pathlib.Path(actual).read_bytes()).hexdigest() == expected["stdoutSha256"]
print(version, "matched")
PY
done
```

[QtCore 探针](rc37-point-sampling-2026-12-27.cpp) 直接调用 `cropPly` 和 `Partition`，保留原有源文件复核。[Python 对照](rc37-point-sampling-2026-12-27.py) 另支持 `--cli` 加现成的 `source_crop_files` 路径，以检查完整文件命令与清单。完整静态链接的段地址已超过 1 MiB，本轮未生成或运行该程序，未实测子进程发布、清单序列化、桌面界面、Windows、LAS/LAZ、工程删除掩码、大点云或真实数据。未执行 GPU、训练、渲染或发布。
