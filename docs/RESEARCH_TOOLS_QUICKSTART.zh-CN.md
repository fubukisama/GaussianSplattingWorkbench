# RC26 科研 CLI 源码包快速开始

请在独立的新目录解压后，从解压根目录运行。仅提供命令行源码、说明、许可和合成样例，无需安装桌面程序。使用已有的 Python 3.10 或更新版本。本轮在 Linux CPU 上验证，未验证 Windows、物理 GPU 或实景。运行工具前请核对来源及发布者另行提供的 ZIP 摘要。

## 第一步　核对文件和依赖

```sh
python3 -B scripts/package_research_tools.py check
```

读取包内固定清单及 `SOURCE.json`，逐项核对 `SHA256SUMS`，并试导入依赖。程序不安装依赖、不扫描其他目录、不启动工作台。若有从可信渠道单独取得的完整 Git 提交和树，可在 `check` 后加 `--commit COMMIT --tree TREE`。把两个占位符替换为各 40 位小写十六进制值。内部摘要可以发现缺件或字节变化，不能独立证明来源真实。

- 返回 0 表示已列文件和必需模块通过这里的检查。实际功能请再跑合成例子。
- 返回 2 表示包内文件、版本或调用有问题。请保留原包并重新核对。`check` 只在带完整清单的解压包中使用。
- 返回 3 会列出缺失或无法导入的包以及受影响的功能。请改用已备好相应依赖的 Python，仍可运行下面的标准库工具。

| 用途 | 额外 Python 依赖 |
| --- | --- |
| LAS / LAZ 文件头、PTX、E57 声明、定尺度记录、BIM 字段、资源与快照核对 | 无 |
| PLY 存储间距 | NumPy、plyfile |
| 图像配对和测量 | NumPy、Pillow |
| 多报告几何比较 | NumPy。生成点云评价样例还需要 plyfile，SciPy 可选 |

本轮环境为 Python 3.12.16、NumPy 2.3.5、Pillow 13.0.0、plyfile 1.0.3 和 SciPy 1.17.0。请保留实际版本与距离算法记录。

## 第二步　先试合成数据

只用标准库即可执行以下三条。第一条在临时目录校验独立合成 E57 声明，第二条核对定尺度报告，第三条只核对源模型中的指定字段。

```sh
python3 -B scripts/test_e57_station_preflight.py -v
python3 -B scripts/measurement_record_preflight.py docs/examples/camera-scale-p1/record-preflight/solution.json docs/examples/camera-scale-p1/record-preflight/observations.csv
python3 -B scripts/audit_bim_identity.py docs/bim-identity/mapping.json docs/bim-identity/source.gltf
```

合成 E57 由独立的 pye57 写入。预检只读文件头及 XML 相关页，声明 2 站共 3,234 条记录，核对 68 页中的 9 页。未解码点流、未执行 GUI，实际有效点数为空。定尺度样例两行匹配，1 个残差不可用。源端两条构件映射唯一，无法证明真实 IFC 对应。

若依赖齐备，运行组合复验。它在临时目录中调用实际脚本，不读取用户工程。输出 9 项通过。未提供独立 RC26 基准时，`baseline_status=not_run` 属正常结果。要核对原始字节，可在命令后加 `--rc26-root` 并指定验证包中的 `reference` 目录。

```sh
python3 -B scripts/test_rc26_research_tools.py -v
```

## 第三步　按需检查一批扫描文件

```sh
python3 -B scripts/scan_preflight.py --summary zh_CN --ptx-full -- "建筑 A/北棟 [01].ply" "测量 2/点云.las" "-外壁 スキャン.ptx" "東京 01.e57"
```

请把示例替换为自己的文件，可以少选。没有 PTX 时请去掉 `--ptx-full`。路径分别加引号，保留选项后的 `--`，以便传入以短横线开头的文件。摘要默认中文，可换成 `en_US` 或 `ja_JP`。仅在 Linux UTF-8 环境实测中日文与空格路径。先用 `python3 -B scripts/test_scan_preflight.py -v` 可复验合成文件。

- PLY 读取全部源顶点检查存储间距。LAS / LAZ 只查头部与选定 VLR，E57 只核对头部、XML 涉及页和声明，均未验证压缩点流。PTX 去掉 `--ptx-full` 时只查首站 10 行。核对全部行也不自动确认米制。
- 文本编号对应输入顺序。退出码 0 只表示完成所选范围，未知仍为未知。文件出错时继续下一项并返回 2，参数错误则直接返回 2。Ctrl+C 返回 130，只保留中止前已有输出。分享前注意 LAS 偏移可能含坐标。
- 需要 JSON 时请用单格式工具，详见包根目录下的 `docs/SCAN_PREFLIGHT.zh-CN.md`。预检不更改输入，不证明实际导入可行或测量精度。

其余入口、参数和结果边界见中文工具索引 `docs/RC26_RESEARCH_TOOLS.zh-CN.md`。图像和几何结果会写入新文件或目录。请勿覆盖原件，分享输出前检查是否包含路径及坐标。其他文档可能引用本精简包未附的桌面或开发文件，可按 `SOURCE.json` 的提交在[源码库](https://github.com/fubukisama/GaussianSplattingWorkbench)查阅。

## 第四步　只读核对资源记录和快照

以下两条只使用标准库。合成例子会在临时目录生成，运行时不会启动训练、探测硬件或恢复工程。

```sh
python3 -IBS scripts/test_preflight_resource_records.py -v
python3 -IBS scripts/test_audit_snapshot_identity.py -v
```

已有独立记录时可换成实际文件名。下列命令均向标准输出写 JSON，只处理明确指定的文件。

```sh
python3 -IBS scripts/preflight_resource_records.py training-performance.json report.json --memory memory-observations.jsonl
python3 -IBS scripts/audit_snapshot_identity.py --snapshot sample.snapshot.json --layer layer-a --ply cloud.ply --trusted-receipt receipt.json
```

- 资源记录可单独提供。包内含 3 个 RC26 字段校验模块。全步时长、增长预算及进程采样分别解释。返回 1 表示记录不完整或未知，2 表示读入错误或矛盾。不会自动配对或给出性能排名。详见 `docs/RESOURCE_RECORD_PREFLIGHT.zh-CN.md`。
- 快照核对只覆盖所选工作 PLY。首次可靠备份时可将 `--trusted-receipt receipt.json` 换为 `--record`，将完整输出独立保存到新文件。此时返回 0 只表示生成记录。日后核对用原来的可信记录，拒绝匹配返回 1，输入问题返回 2，缺少基准或仅有尺度摘要相符返回 3。不能用事后生成的记录证明历史身份。详见 `docs/SNAPSHOT_IDENTITY_AUDIT.zh-CN.md`。

## 重新生成源码包

仅在已有的、可信的完整 Git 源码库中使用，需本地 Git 及指定提交的对象。以下示例取当前已提交版本，也可明确给出已核实的提交和对应树。建议用与该版本一致的打包脚本。生成时从 Git 对象读取固定路径，不会加入本地未提交修改、未跟踪文件或用户提供的模型。目标文件须不存在。相同 Git 内容、相同打包脚本及相同 Python / zlib 环境应产生相同字节。

```sh
python3 -B scripts/package_research_tools.py pack --commit "$(git rev-parse HEAD)" --tree "$(git rev-parse 'HEAD^{tree}')" --output research-cli.zip
```

**许可**　见 `LICENSE`、`native/LICENSE.md`、`COPYING` 和 `THIRD_PARTY_LICENSES.md`。保留各文件许可声明和合成数据出处。包内无 Python 解释器、第三方库实现、桌面二进制、用户数据或安装器。第三方依赖应在已有环境中按各自许可使用。
