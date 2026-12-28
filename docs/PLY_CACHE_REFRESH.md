# PLY · 重建分页缓存 / Rebuild the page cache / ページキャッシュの再構築

[RC92 合成验证与限制](validation/rc92-ply-cache-refresh-2026-12-28.zh-CN.md)

```text
--rebuild-point-cache "Survey 01.ply"
--rebuild-point-cache "Survey 01.ply" --cancel-file "Survey 01.stop"
```

## 简体中文

以上为含此改动的原生应用程序的命令行参数，第一项必须紧跟程序名。尚未发布或安装，未验证 Windows 入口。

1. 使用场景为独立普通点云在原路径被替换，大小和修改时间刚好相同。普通重开可能复用旧点。先保存工作并关掉使用该文件的视图，等写入结束。若旧工程仍引用原路径，保留原件和旧工程，给新文件另取名字并作为新图层核对。不要尝试沿用旧删点记录。
2. 明确选定一个 PLY。文件夹需要能写入 `.gsw-cache` 并暂存新旧两份载荷。重建重新读点，额外在前后做完整内容核对。原件和工程不改，命令不载入工程，也不会更新已打开的视图。小点云正常打开仍可常驻内存。
3. 退出码 0 和 `rebuilt` 表示已重建。以相同路径拼写重新打开源，核对点数、单位、范围和颜色。退出码 1 表示读取或提交失败，2 表示参数或输入错误，3 表示已取消。失败后旧缓存可能仍在，请纠正原因后显式重试。
4. 可选取消文件应是一个尚不存在的独立路径。任务期间在该路径创建文件可请求取消。程序检查存在性，保留信号文件。重试时省略选项或更换路径。最终提交之后可能已经来不及取消。

## English

These arguments start immediately after the native application name in a build containing this change. The candidate has not been released or installed. Windows invocation is unverified.

1. Use this for a standalone point PLY replaced at the same path with the same size and timestamp. A normal reopen can reuse old points. Save your work, close views using the file and let writers finish. If a project still needs the old version, preserve it and use a distinct name and layer for the replacement. Do not reuse old deletion masks.
2. Select one PLY. Allow room beside it for both payloads and temporary files in `.gsw-cache`. The command rereads points and performs full content checks around the rebuild. It leaves sources and projects intact, opens no workspace and does not update live views. Small clouds still use the normal resident path when reopened.
3. Exit 0 and `rebuilt` indicate success. Reopen with the same path spelling and check count, units, bounds and colors. Exit 1 indicates failure, 2 invalid arguments or input and 3 cancellation. An older cache may remain on failure. Resolve the cause and retry explicitly.
4. For cancellation, choose an unused signal path. Create that file during the operation to request cancellation. The file stays in place. Omit the option or pick a new path for a retry. A signal after the last check may arrive too late.

## 日本語

上の引数を本変更を含むネイティブアプリの実行ファイル名の直後に指定します。未リリース・未インストールで、Windows での起動は未検証です。

1. 単独の点群 PLY を同じパスで置き換え、サイズと更新日時が同じ場合に使います。通常の再読み込みでは古い点群が表示されることがあります。作業を保存し、該当するビューを閉じて書き込みの完了を待ちます。旧プロジェクトが元のファイルを参照している場合は原本を保管し、新しいファイルを別名で新規レイヤーに読み込みます。以前の削除記録は流用しないでください。
2. PLY を一つだけ選びます。同じフォルダーの `.gsw-cache` に新旧データと一時ファイルを置ける空き容量が必要です。点を読み直し、再構築の前後でファイル全体を照合します。原本やプロジェクトを変更せず、プロジェクトの読み込みや表示中のビューの更新も行いません。小規模な点群を通常開く際は従来どおりメモリに読み込めます。
3. 終了コード 0 と `rebuilt` が成功を示します。同じパス表記で開き直し、点数・単位・範囲・色を確認します。1 は処理失敗、2 は引数または入力の誤り、3 はキャンセルです。失敗時に古いキャッシュが残る場合があるため、原因を解消して明示的に再実行します。
4. キャンセル用に未使用のパスを指定できます。処理中にそのファイルを作成すると中止を要求できます。ファイルは残るため、再実行時はオプションを省くか別のパスを指定します。最終確認後の要求は間に合わない場合があります。
