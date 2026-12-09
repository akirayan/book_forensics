# lnk_decode — Windows LNK(シェルリンク)の自作デコーダ

Windows の `.lnk`（ショートカット＝シェルリンク）を、ライブラリに頼らず **C で一から**デコードする
学習・調査用ツール。仕様 **MS-SHLLINK**（Microsoft Shell Link Binary File Format）に基づき、
固定ヘッダ（`ShellLinkHeader`、76 バイト）→ `LinkInfo`（ドライブ種別・シリアル・パス）→
`StringData`（作業フォルダ・相対パス・**コマンドライン引数**）をバイト単位で解き、
リンク先のフルパス・スナップショットタイムスタンプ・引数を出力する。

目的は「ツールの出力を信じる」ことではなく、**LNK の構造を自分の手で解いて理解する**ことにある
（`~/src/wheel_reinvention/` の方針＝車輪の再発明）。外部ライブラリ非依存の単一 `.c`。

## できること

- `ShellLinkHeader` の3タイムスタンプ（作成/アクセス/更新）＝**リンク先のスナップショット**の取り出し
- `LinkFlags` の展開（`HasArguments` / `HasIconLocation` / `IsUnicode` など）
- `LinkInfo` の `header_size`（`0x1C` 旧形式 / `0x24` 以上 新形式）判定、`VolumeID`（DriveType・シリアル・ラベル）の解釈
- `StringData`（名前・相対パス・作業フォルダ・**コマンドライン引数**・アイコン位置）の UTF-16LE → UTF-8 変換
- **ターゲットパスの堅牢な組み立て**：`WorkingDir`+`RelativePath`（UTF-16LE）を優先し、Windows 11 が多用する
  `header_size=0x1C` の `LocalBasePath`（ANSI/Shift-JIS）で日本語が化ける問題を回避する
- FILETIME → ISO8601 変換（1601→1970 エポック補正、2100年上限での誤読防止）
- 出力：既定の詳細表示 / CSV（タイムライン統合用、列構成は `jl_decode` と統一）

## なぜ「引数」を読むのか

LNK は通常「実行ファイルを指すだけのショートカット」と理解されがちだが、**ターゲットに
`cmd.exe` や `powershell.exe` を、`Arguments` にコマンド列を書けば、LNK 単体でコードが走る**。
`lnk_decode` が `Arguments` フィールドをそのまま見せるのは、この「LNK が何を実行するか」を
バイトから言えるようにするためである（本書 LNK 章のハンズオン参照）。

## ビルド

```bash
make            # gcc -std=gnu11、lnk_decode を生成
make install    # ~/bin へ配備(DESTDIR で変更可)
make clean
```

## 使い方

```bash
lnk_decode file.lnk        # 詳細表示
lnk_decode -c  file.lnk    # CSV出力(ヘッダなし)
lnk_decode -ch file.lnk    # CSV出力(ヘッダあり)
```

CSV 列：`timestamp,lnk_file,target_path,target_mtime,target_ctime,target_size,drive_type,drive_serial,volume_label,working_dir,arguments`
（`timestamp` は `target_mtime`。LNK ファイル自身の「いつ開いたか」は MFT(`mft_decode`)から取得して `lnk_file` 列で JOIN する）
