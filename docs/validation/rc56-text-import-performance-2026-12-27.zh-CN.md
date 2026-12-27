# RC56 文本点云导入到工作 PLY 的 CPU 对照

**保留 RC56 实现。** 在新进程中，复用读行缓冲区的导入总耗时在 48 对计时中均较短。但同进程连续导入 512 行 CSV 时，第一轮中位耗时减少 7.90%，第二轮反而增加 7.39%。12,288 行 CSV 的第二轮只减少 1.18%。采样堆占用也上升。现有证据不足以认定连续导入有稳定收益。下面的实验差异仅供复核，未应用到产品。

基线为 [RC56 的 TextPointImport.cpp](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/33973a649fc09af959c3d87b0f1b551335f23db1/native/src/TextPointImport.cpp)。[文本映射](rc49-text-cloud-2026-12-27.zh-CN.md)、[编码](rc52-text-encoding-2026-12-27.zh-CN.md)、[数字](rc53-text-numeric-2026-12-27.zh-CN.md)、[路径](rc55-unicode-path-2026-12-27.zh-CN.md)和 [PLY 回读](rc55-text-roundtrip-2026-12-27.zh-CN.md)已有正确性记录。本次单独测量从读入至工作文件提交的耗时和分配情况。

## 实际调用与控制变量

- `inspect` 取至多 21 行样例，检查建议映射后进入 `convert`。转换再次校验映射及预览前缀，第一遍逐行解析、计数和求强度范围，第二遍解析并写入。两遍核对源摘要，最后由 `QSaveFile` 提交。重复读入承担校验和确定输出内容的作用，本次全部保留。
- 原版每行调用返回 `QByteArray` 的 `QFile::readLine`。实验版在预览、转换各分配一个 256 KiB + 2 字节的缓冲区，转换两遍共用一个，按实际读取长度哈希并解析。只改变取行方式。没有测量分配调用次数，也无法由这组时间推断具体分配器或磁盘开销。
- 合成 XYZ 无表头、单位未知，含 RGB。CSV 含 UTF-8 BOM、CRLF、毫米列名、带符号及引号的数字、RGB 和强度（0、NA、12.5）。两版逐次核对输入原字节、源 SHA-256、预览前缀长度、完整转换元数据和整份工作 PLY。另以 Python `struct.pack` 独立核对正文、检查单位和缺测标记。四组均一致。另有不计时的 25 点 XYZ，预览内外各含一条恰好 256 KiB 的注释，末行无换行，也一致。
- 两版均通过 `native/tests/TextPointImportTests.cpp`（含取消和预览后源变更拒绝）、RC52 编码 8/8、RC53 数字 5/5（3 接受、2 按预期拒绝）及 RC55 路径 14/14，分别对照标准输出一致。未复跑 RC55 独立 PLY 读取套件。

## 时间

Linux Debian 13、QtCore 6.8.2、G++ 14.2.0、Python 3.12.16。两版使用相同的 `-std=c++20 -O2 -pipe -fPIC` 和同一探针对象。表内为每轮 6 次中位数，单位 ms，顺序为原版 → 复用。总耗时从预览开始直到转换返回，包括映射检查和工作文件提交，排除进程启动、事后读回及清理。各列分别取中位数。降幅按未舍入总中位数计算，负值表示变慢。

| 输入 / 轮 | 新进程转换 | 新进程总计 | 总降幅 | 连续转换 | 连续总计 | 总降幅 |
|---|---:|---:|---:|---:|---:|---:|
| 512.xyz / 1 | 9.689 → 2.313 | 10.049 → 2.522 | 74.90% | 2.465 → 2.257 | 2.565 → 2.386 | 6.98% |
| 512.xyz / 2 | 9.110 → 2.341 | 9.467 → 2.582 | 72.73% | 2.237 → 2.112 | 2.327 → 2.189 | 5.93% |
| 512.csv / 1 | 9.736 → 3.147 | 11.035 → 3.382 | 69.35% | 2.355 → 2.180 | 2.468 → 2.273 | 7.90% |
| 512.csv / 2 | 8.624 → 2.841 | 9.173 → 3.105 | 66.15% | 2.348 → 2.546 | 2.459 → 2.640 | -7.39% |
| 12288.xyz / 1 | 178.248 → 28.486 | 178.647 → 28.723 | 83.92% | 32.625 → 28.988 | 32.716 → 29.074 | 11.13% |
| 12288.xyz / 2 | 172.232 → 29.110 | 172.813 → 29.383 | 83.00% | 31.757 → 28.552 | 31.845 → 28.637 | 10.08% |
| 12288.csv / 1 | 164.628 → 38.449 | 165.089 → 38.729 | 76.54% | 36.530 → 34.695 | 36.648 → 34.792 | 5.06% |
| 12288.csv / 2 | 154.862 → 37.207 | 155.221 → 37.513 | 75.83% | 37.492 → 37.080 | 37.619 → 37.176 | 1.18% |

每组先让两版各试跑一次。新进程每对交替先后顺序，每次启动一个进程导入一次，未清空系统缓存。连续模式每版每轮在一个进程内先预热一次，保留首份 PLY 对照，再计时 6 次，第二轮反转两版顺序。连续模式按批运行，时序噪声和分配器状态可能影响结果。没有测桌面应用、磁盘冷启动、大型扫描、Windows 或 GPU。

## 分配观测

与计时分开，每组每版独立运行 3 次，取中位数。堆增量为 glibc `mallinfo2().uordblks + hblkhd` 的采样最大值减预览前值。采样覆盖预览后、两遍转换的进度回调（每 256 行及阶段边界）和返回后，可能漏掉取行函数内部的短时分配。进程 RSS 高水位取自输出回读前的 `getrusage`，可能受进程初始状态影响。两者都不能给出转换独占的瞬时内存峰值。

| 输入 | 源 / PLY 字节 | 堆增量（字节） | 进程 RSS 高水位（KiB） |
|---|---:|---:|---:|
| 512.xyz | 17530 / 26914 | 583760 → 846064 | 14208 → 14208 |
| 512.csv | 21842 / 32147 | 588224 → 851984 | 14208 → 14208 |
| 12288.xyz | 420830 / 639268 | 583760 → 846064 | 17416 → 17416 |
| 12288.csv | 523277 / 762261 | 588224 → 870384 | 18432 → 18432 |

[完整纳秒样本、内存观测与 SHA-256](./rc56-text-import-performance-2026-12-27.json) 中的数组按原版、复用版排列，时间依次为预览含映射检查、转换、总计。

## 复跑

从本证据分支仓库根目录运行，需现有 Linux/glibc、Qt6Core 开发环境、G++、Python 3 和 GNU patch。以下示例通过 pkg-config 定位 Qt，实验环境使用同一套 Qt 头文件与动态库。仅在新建临时目录生成副本和探针，输入由[驱动](./rc56-text-import-performance-2026-12-27.py)生成，[探针](./rc56-text-import-performance-2026-12-27.cpp)不依赖 GUI。

```bash
set -eu
probe=docs/validation/rc56-text-import-performance-2026-12-27
OUT=$(mktemp -d)
export TMPDIR="$OUT"
cp native/src/TextPointImport.cpp "$OUT/base.cpp"
test "$(git hash-object "$OUT/base.cpp")" = 51f18bdc800701e1978767f1400d9173580a4a8f
awk '/^```diff$/{p=1;next} p&&/^```$/{exit} p' "$probe.zh-CN.md" > "$OUT/trial.diff"
patch --batch -s -o "$OUT/reuse.cpp" "$OUT/base.cpp" "$OUT/trial.diff"
test "$(git hash-object "$OUT/reuse.cpp")" = 68615485d9ccb2f7e5bf8104fe0529a2eb04efe5
flags="-std=c++20 -O2 -pipe -fPIC -Inative/src $(pkg-config --cflags Qt6Core)"
g++ $flags -c "$probe.cpp" -o "$OUT/probe.o"
for variant in base reuse; do
    g++ $flags -c "$OUT/$variant.cpp" -o "$OUT/$variant.o"
    g++ -s "$OUT/probe.o" "$OUT/$variant.o" $(pkg-config --libs Qt6Core) -o "$OUT/$variant"
done
python3 -B "$probe.py" "$OUT/base" "$OUT/reuse"
```

<details><summary>仅供实验的读行差异（不合入）</summary>

```diff
--- a/native/src/TextPointImport.cpp
+++ b/native/src/TextPointImport.cpp
@@ -22,11 +22,12 @@
 QString cannotWrite(){return QCoreApplication::translate("Workbench","无法完整写入点云工作文件，请检查可用空间。");}
 QString invalidLine(qint64 n){return QCoreApplication::translate("Workbench","第 %1 行的引号不完整或列数超过 256。").arg(n);}
 QString widthError(qint64 n,int got,int expected){return QCoreApplication::translate("Workbench","第 %1 行有 %2 列，预期 %3 列；未导入点云。").arg(n).arg(got).arg(expected);}
-QString readLine(QFile &file,qint64 n,QCryptographicHash &hash){
-  const QByteArray bytes=file.readLine(lineLimit+2);
-  if(bytes.isEmpty()&&file.error()!=QFileDevice::NoError)throw Failure{cannotRead()};
-  if(bytes.size()>lineLimit)throw Failure{QCoreApplication::translate("Workbench","第 %1 行超过 256 KiB 的单行上限。").arg(n)};
-  hash.addData(bytes);QByteArrayView view(bytes);
+// The caller reuses storage. Allow one byte beyond the line limit plus readLine's terminator.
+QString readLine(QFile &file,qint64 n,QCryptographicHash &hash,QByteArray &storage){
+  const auto length=file.readLine(storage.data(),storage.size());
+  if(length<0||(length==0&&file.error()!=QFileDevice::NoError))throw Failure{cannotRead()};
+  if(length>lineLimit)throw Failure{QCoreApplication::translate("Workbench","第 %1 行超过 256 KiB 的单行上限。").arg(n)};
+  QByteArrayView view(storage.constData(),length);hash.addData(view);
   if(n==1&&view.startsWith("\xEF\xBB\xBF"))view=view.sliced(3);
   if(!view.isValidUtf8()||view.contains('\0'))throw Failure{QCoreApplication::translate("Workbench","第 %1 行不是有效的 UTF-8 文本。").arg(n)};
   while(!view.empty()&&(view.back()=='\n'||view.back()=='\r'))view.chop(1);
@@ -99,8 +100,9 @@
     const QFileInfo info(file);p.size=info.size();p.mtime=info.lastModified().toMSecsSinceEpoch();
     if(options.skip<0||options.skip>4096)throw Failure{QCoreApplication::translate("Workbench","可跳过的前置行数为 0–4096。")};
     QStringList lines,comments;QList<qint64> nums;QCryptographicHash hash(QCryptographicHash::Sha256);qint64 n=0;
+    QByteArray lineStorage(lineLimit+2,Qt::Uninitialized);
     while(!file.atEnd()&&lines.size()<samples+1&&file.pos()<prefixLimit&&n<options.skip+8192){
-      QString line=readLine(file,++n,hash);if(n<=options.skip)continue;
+      QString line=readLine(file,++n,hash,lineStorage);if(n<=options.skip)continue;
       const auto t=line.trimmed();if(t.isEmpty())continue;
       if(comment(t)){if(lines.isEmpty()){if(comments.size()==8)comments.removeFirst();comments<<t.sliced(t.startsWith(u'#')?1:2).trimmed();}continue;}
       lines<<line;nums<<n;
@@ -161,10 +163,11 @@
     if(!unchanged()||QCryptographicHash::hash(f.read(p.prefixBytes),QCryptographicHash::Sha256)!=p.prefixSha)throw Failure{changed()};
     qint64 count=0,valid=0,validColors=0;double lo=std::numeric_limits<double>::infinity(),hi=-lo;
     const bool rgb=m.col[Red]>=0,hasI=m.col[Intensity]>=0;
+    QByteArray lineStorage(lineLimit+2,Qt::Uninitialized);
     const auto pass=[&](int phase,auto consume){
       if(!f.seek(0))throw Failure{cannotRead()};QCryptographicHash hash(QCryptographicHash::Sha256);qint64 line=0,records=0;
       while(!f.atEnd()){
-        auto data=readLine(f,++line,hash);
+        auto data=readLine(f,++line,hash,lineStorage);
         if((line&255)==1)check(phase*50+int(49.*double(f.pos())/std::max<qint64>(1,p.size)));
         if(line<=p.options.skip||line==p.headerLine)continue;
         const auto t=data.trimmed();if(t.isEmpty()||comment(t))continue;
```

</details>
