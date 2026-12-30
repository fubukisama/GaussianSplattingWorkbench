# Native model resource budgets

## 中文

在“视图 → 资源预算”中选择自动或手动模式。设置即时生效并保存，不需要重新导入模型。

- 默认“自动（激进）”按当前可用内存和显存计算预算，保留可用余量的 10%，且至少保留 512 MiB RAM / 256 MiB GPU 内存。预算是模型可以使用的目标，不是提前分配全部资源。
- 放得下完整网格的估计峰值和显示数据时，保留所有有效三角形并完整加载；否则使用磁盘分页。预算增加后可自动转为常驻，预算减少或系统压力增加时可退回分页，保留模型位置和观察视角。
- 网格显示数据、在途网格导入和分页缓存共用一份账本。工作线程的资源预留直到实际结束才释放；移除模型或使请求失效，并不等于强制终止正在读取文件的线程。
- CPU 峰值估计包括几何临时数组、UV 接缝、源坐标与拾取／点预览数据、纹理解码及转换。网格显存成本包括实际上传的顶点与索引缓冲区，以及 RGBA 纹理的全部 mip 层级，不为尚未上传的 CPU 点预览虚构 GPU 开销。系统和驱动余量会变化，估计不是操作系统级硬配额或绝对不溢出的保证。
- 几何分页不等于纹理分页。纹理及最小分页工作区本身放不下时明确报错，不默默超预算或修改原始纹理。提高预算后可重试；也可以自行准备较小的纹理。
- DXGI 数值是当前 OpenGL 设备上本进程的 Windows 显存预算余量；NVX 是近似可用显存。检测失败的自动模式使用 512 MiB 回退；检测失败的手动显存上限不是测量值，不能保证安全余量。
- 此设置管理桌面端网格加载及显示缓存，不更改 3DGS、2DGS 或其他训练进程的参数，也不取消已有的 SPZ 转换、SH 或点云编辑保护。其他进程对实际余量的影响会反映在新的资源检测中。
- 手动网格上限不是整个程序的资源硬配额。高斯打包属性、深度排序及 SH 等独立 GPU 缓冲区不计入该网格账本，其资源压力只能通过新的实际检测反映。

### 读懂高斯图层估算

“加载中”统计正在加载的各类模型。高斯分项统计已加载的 3DGS 和 2DGS 图层，包括隐藏和保留的预览。源点、采样预览、裁剪后预览和 CPU 端 SH 记录可各不相同。分页的 XYZ/RGB 点不带高斯属性。点数不代表屏幕上实际可见的片元。

- 共享账本已统计源坐标、预览顶点、待传顶点、SH 系数与源索引的 CPU 数组容量，以及实际记录的点缓冲显存。高斯分项中的这些数值请勿再加。工作线程预留与这部分也可能重叠。
- 账本外内存按顶点、SH 和排序数组保留的容量计，跳过共享副本。单次打包临时量取排队图层中的最大值。隐藏不等于释放，清理请求要等下一次上传才执行。
- 对保留的每个预览点，点缓冲为 60 B。纹理缓冲支持时另打包 64 B，索引路径再用 4 B。兼容路径仍可能打包，旧缓冲可保留。SH 以完整的已采样记录计，每条需要 12 × (阶数 + 1)² B，另有仅在 CPU 的 4 B 源索引。调低显示阶数不会缩小缓冲。
- 显存估算依据各缓冲最近一次请求及排队的替换，可能包含失败的请求。请同时看 SH 就绪数。只计已经准备的操作，未初始化的后端、读取中的数据、编辑历史、分配器和驱动开销、训练与 CUDA 互操作不在估算内。各项刷新时间可能不同。此处不判断能否加载、耗时或帧率。

## English

Use **View → Resource Budget**. Automatic mode is aggressive: it retains 10% of currently available headroom, with minimum reserves of 512 MiB RAM and 256 MiB GPU memory. Manual mesh ceilings apply immediately and persist; they do not preallocate memory.

Complete mesh admission estimates CPU peaks for geometry scratch arrays, UV seams, source-coordinate and picking/point-preview data, and texture decoding/conversion. Mesh GPU costs cover the vertex and index buffers actually uploaded, plus every RGBA texture mip level; CPU point-preview data is not counted as fictional GPU storage. Mesh display data, in-flight mesh imports and page caches share a reservation ledger. Higher budgets can promote an existing paged model, while lower budgets or resource pressure can demote residency without changing the model transform or camera. The normal fixed five-million-face / 1 GiB thresholds are removed; buffer-index, integer, record-size and format protections remain.

These are estimates and application-level targets, not OS hard quotas. A worker retains its lease until its actual work ends; abandoning a request does not stop a running file read. Geometry paging does not page texture atlases: if the texture and minimum working set cannot fit, loading reports insufficient resources rather than silently exceeding the target or rewriting the source image.

DXGI reports this process's budget headroom on the identified OpenGL adapter; NVX reports approximate available memory. Unknown automatic GPU measurements use a 512 MiB fallback. An unknown manual GPU ceiling is explicitly unmeasured and cannot guarantee a safety reserve. Training-worker parameters and existing SPZ/SH/point-editing limits are unchanged.

The manual mesh ceiling is not a hard whole-application quota. Independent packed-Gaussian, depth-order and SH GPU buffers are not included in this mesh ledger; their resource pressure is reflected only through fresh real resource probes.

### Reading the Gaussian estimate

Loading covers all model types. Gaussian figures cover loaded 3DGS and 2DGS layers including hidden layers and retained previews. Source, sampled, post-crop and CPU SH counts can differ. XYZ/RGB pages carry no splat attributes. Counts do not predict visible fragments.

- The ledger already covers CPU capacities of source positions, preview and queued vertices, SH floats and source indices, plus reported point buffer storage. Do not add that subset again. Worker reservations can overlap it.
- Additional RAM counts retained vertex, SH and sorter capacities once per backing array. Temporary packing uses the largest queued layer. Hiding keeps storage. A deferred clear takes effect on upload.
- Each retained preview point uses 60 B in the point buffer. Texture-buffer support adds 64 B of packed data and the indexed path adds 4 B. Compatibility can still pack attributes and keep old stores. SH uses 12 × (degree + 1)² B per sampled record plus a CPU-only 4 B source index. A lower display degree does not resize storage.
- Recent requests and queued replacements can include unsuccessful requests. Check SH readiness too. Only prepared work is projected. Exclusions include uninitialized backends, active file reads, edit history, allocator and driver overhead, training and CUDA interop. Counters can refresh at different times. These estimates cannot predict admission, timing or frame rate.

## 日本語

「ビュー → リソース予算」で自動または手動モードを選択します。変更は即時に反映され、保存されます。自動モードは現在の空き容量を積極的に利用し、余量の 10%、かつ RAM は最低 512 MiB、GPU メモリは最低 256 MiB を残します。予算を事前に全量確保するわけではありません。

完全なメッシュの CPU 最大使用量と GPU メモリ使用量を推定し、収まる場合は全有効三角形を読み込みます。収まらない場合はディスク経由のページングを使用します。予算変更で常駐・ページングを切り替えますが、モデルの変換と視点は保持します。メッシュ表示データ、読み込み中のメッシュ処理とページキャッシュは同じ予約台帳を共有します。失効した要求でも、実行中の読み込みが終了するまでは予約を保持します。

CPU 最大使用量には幾何処理用の一時配列、UV シーム、ソース座標・ピッキング／点群プレビュー用データ、テクスチャのデコード・変換を含めます。メッシュの GPU メモリ使用量は、実際に転送する頂点・索引バッファと RGBA テクスチャの全 mip レベルで推定し、未転送の CPU 点群プレビューは GPU メモリ使用量に加えません。ただし OS の強制的な割り当て上限や、メモリ不足が絶対に起きない保証ではありません。ジオメトリのページングはテクスチャのページングではないため、テクスチャと最小作業領域が収まらない場合は明示的にエラーを表示します。原画像ファイルを変更しません。

DXGI は対象 OpenGL デバイス上の本プロセスの予算余量、NVX は空き GPU メモリの概算です。検出できない自動モードは 512 MiB の代替予算を使用します。検出できない手動上限は測定値ではなく、安全余量を保証できません。学習プロセスの設定と既存 SPZ・SH・点群編集の保護は変更しません。

手動のメッシュ上限はアプリケーション全体の強制的なリソース上限ではありません。ガウシアンのパック済み属性、深度順、SH などの独立した GPU バッファはこのメッシュ台帳に含めず、新しい実リソース測定を通じてのみ、その影響が反映されます。

### ガウシアンの推定値の見方

読み込み中の件数は全種類のモデルが対象です。ガウシアンの集計には読み込み済みの 3DGS と 2DGS の非表示レイヤーや保持されたプレビューも含みます。元の点数、サンプリング後、切り取り後、CPU の SH レコード数は異なる場合があります。XYZ/RGB ページにはガウシアン属性がなく、点数は画面上の表示量を表しません。

- 元の座標、プレビューと転送待ちの頂点、SH 係数と元のインデックスの CPU 配列容量、および点バッファの記録容量は共有台帳に含まれます。二重に加算しないでください。処理中の予約と重なる場合もあります。
- 台帳外の RAM は頂点、SH、ソート用配列の保持容量から共有分を除いて集計します。一時領域はパック待ちの最大レイヤー分です。非表示でも保持し、解放要求は次の転送時に反映されます。
- 切り取り後のプレビュー 1 点につき点バッファは 60 B です。テクスチャバッファを利用できればパック済み属性に 64 B、インデックス描画ではさらに 4 B を使います。互換描画でもパックや既存バッファの保持があり得ます。SH はサンプリング後の各レコードにつき 12 × (次数 + 1)² B と CPU 専用の元のインデックス 4 B です。表示次数を下げても容量は変わりません。
- 直近の要求量と置き換え予定には失敗した要求も含まれ得ます。SH の準備状況も確認してください。準備済みの操作のみを見積もり、初期化前のバックエンド、読み込み中のデータ、編集履歴、アロケーターやドライバーの追加分、学習と CUDA 連携は対象外です。更新時刻は項目により異なります。読み込みの可否、所要時間、フレームレートは予測できません。

## Configuration references and boundaries

The design separates display acceleration, interaction quality, and memory-management policy, inspired by the independently documented controls in [CloudCompare display settings](https://cloudcompare.org/doc/wiki/index.php/Display%5CDisplay_settings), [Metashape settings](https://agisoft.freshdesk.com/support/solutions/articles/31000179306-metashape-settings), and [Blender system preferences](https://docs.blender.org/manual/en/3.0/editors/preferences/system.html). The 90% policy is GSW's policy, not a claim about those products' allocation algorithms.

Probe semantics follow [Microsoft MEMORYSTATUSEX](https://learn.microsoft.com/en-us/windows/win32/api/sysinfoapi/ns-sysinfoapi-memorystatusex), [DXGI video-memory information](https://learn.microsoft.com/en-us/windows/win32/api/dxgi1_4/ns-dxgi1_4-dxgi_query_video_memory_info), and [NVX GPU memory information](https://registry.khronos.org/OpenGL/extensions/NVX/NVX_gpu_memory_info.txt). A known zero headroom stays zero; it is never treated as an unknown probe and replaced with a larger fallback.

The shared renderer covers imported meshes and supported 2DGS TSDF/OpenMVS and 3DGS SuGaR/GS2Mesh mesh outputs. This change is not a new continuous-surface LOD algorithm, a training resource scheduler, optimizer-state resume, or a validation of dense GS2Mesh generation quality. Incomplete sampled previews can still remain when exact visible geometry cannot fit.
