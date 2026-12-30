# RC112｜先确认所选 Python 能独立导入依赖

[只读预检脚本](../../scripts/check_isolated_python.py) · [测试](../../scripts/test_check_isolated_python.py) · [实测结果及 SHA-256](rc112-isolated-python-preflight-2026-12-28.json) · [RC108 文件检查](rc108-windows-handoff-2026-12-28.zh-CN.md)

**两台 Windows 电脑分别检查。** 在每台电脑上指定已经核实来源的验收解释器和脚本的绝对路径。虚拟环境请选它自己的 `python.exe`。仅在解释器、已有安装包、启动钩子及本地环境都可信时使用。脚本不搜索其他解释器，也不接受任意包名。导入会执行已安装包的代码，不能用来鉴定未知安装是否安全。

```powershell
& $QaPython -I -B -S $Tool
$LASTEXITCODE
```

逐台保留 JSON 和退出码。启动器关闭环境注入、用户包目录、脚本目录搜索和字节码写入。每项用同一解释器的独立 `-I -B` 子进程，允许其正常环境包目录，移除传入的 Python 环境变量。脚本不加载工程、不修改配置、不安装包，结果不含路径、原始异常或环境值。

| 退出码 | 如何处理 |
|---|---|
| 0 | `core_imports_ok=true`。NumPy、Pillow 的 `PIL.Image` 和 plyfile 均可导入。继续对照[验收版本要求](../../scripts/requirements-native-checks.txt)，并检查 `additional_qa`。 |
| 1 | 核心项至少一项未能确认。核对选中的解释器，换到已批准且具备依赖的环境再查。不要把外层搜索路径追加给子进程。 |
| 2 | 启动参数不符合要求。核对命令和解释器。无完整 JSON 也应暂停。 |

`missing` 表示找不到顶层模块。若安装记录无法对应到实际入口，列为 `unrecorded` 并停止该项。导入异常为 `import_failed`，隔离、超时或子进程失败分别报告。版本取自安装元数据，仅显示普通数字版本，其他值留空。扩展验收另列 trimesh、moderngl、glcontext。缺件仍会影响依赖它们的验收，不影响核心三项退出码。只尝试导入，不创建图形上下文。脚本不判定版本约束、二进制接口、视频、LAS 专用包或训练环境。

## 各入口的实际差异

- [桌面照片入口](../../native/src/MainWindow.cpp#L3791-L3799)把[进程环境](../../native/src/PythonProcessEnvironment.h)交给[原有预检](../../native/src/ImportEnvironmentProbe.cpp#L32-L45)。它使用 `-B` 和后端根目录，未统一清空外层搜索路径。[既有 Python 预检](../../native/worker/import_preflight.py#L95-L119)加载 compute、NumPy 和 plyfile，可按需另查视频。本工具独立检查 Pillow，隔离更严格。桌面的后端选择、组件环境和 Windows DLL 搜索仍需实机复核。
- [正式导入测试](../../native/worker/test_native_compute_package.py#L106-L116)对子进程清空 `PYTHONPATH`。[坐标恢复导出](../../native/src/ModelExport.cpp#L568-L582)禁用用户包目录并指定恢复仓库根，[SuGaR 与 GS2Mesh 环境](../../native/backend/compute.py#L3565-L3606)移除外层搜索路径。本工具不加载这些后端，也不更改任何锁定计划或来源指纹。

## Linux 合成对照

固定 [RC109](https://github.com/fubukisama/GaussianSplattingWorkbench/tree/a6a75210f92b138842f68e52e3862947af82ed94)，Python 3.12.16，两组解释器二进制 SHA-256 相同。实验仅将已核验的隔离环境依赖目录作为外层可见性对照。已有照片预检在基础 Python 继承该路径时返回 ready，改为 `-I` 后报告缺少 plyfile，虚拟环境在 `-I` 下返回 ready。两组均实际调用原照片预检，无视频参数。

| 对照 | 新预检 | 原有导入与任务观察模块 | 工具测试 |
|---|---|---|---|
| 基础 Python | 退出 1，缺 plyfile | 1/2，照片导入首次退出 1 | 5/5 |
| 已有虚拟环境 | 退出 0，plyfile 1.0.3 | 2/2，重复导入被拒且原件与既有目标摘要保持 | 5/5 |

两组均导入 NumPy 2.3.5 和 Pillow 13.0.0，三项扩展包均缺失。测试用例相同，分环境报告。结果与 [RC111 首轮失败及单独复测](https://github.com/fubukisama/GaussianSplattingWorkbench/blob/e216f01161d73b903e34f35b997890e537fc1d92/docs/validation/rc111-pure-cpu-regression-2026-12-28.zh-CN.md)一致。此次直接执行原 unittest 模块，未重跑 CTest 或启动桌面程序。

在可信隔离的 RC109 源码根目录，使用选定的验收 Python 和独立临时工作区。下列复核只需已核验的源码与包，无需设置外部模块路径。原有命令的原始输出可能含本地路径，只在本地查看。

```powershell
& $QaPython -I -B -S $ToolTests -v
& $QaPython -I -B native/worker/import_preflight.py --backend-root .
& $QaPython -B -m unittest native.worker.test_native_compute_package
```

未验证 Windows、真实设备、GUI、GPU、实景或训练。未更改运行时、安装或发布。
