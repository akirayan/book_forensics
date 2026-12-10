# jl_decode — Windows JumpList の自作デコーダ

Windows の **JumpList**（`AutomaticDestinations`）を、ライブラリに頼らず **C で一から**デコードする
学習・調査用ツール。`*.automaticDestinations-ms` は **OLE Compound File Binary (CFB)** コンテナであり、
その中の `DestList` ストリーム（アクセス履歴インデックス）と `1`,`2`,… という番号ストリーム
（各エントリが**完全な LNK**）を、仕様 `[MS-CFB]` と MS-SHLLINK に基づいてバイト単位で解く。

目的は「ツールの出力を信じる」ことではなく、**JumpList の構造を自分の手で解いて理解する**ことにある
（`~/src/wheel_reinvention/` の方針＝車輪の再発明）。外部ライブラリ非依存の単一 `.c`。
LNK 解析ロジックは `lnk_decode.c` と同一のものを内蔵している。

## できること

- CFB ヘッダ検証（Magic `D0 CF 11 E0 A1 B1 1A E1`）、FAT/MiniFAT チェーン、Directory エントリの走査
- Mini Stream（既定 4096 バイト未満のストリーム）の読み出しと通常ストリームへのフォールバック
- `DestList` のバージョン自動判定と解釈
  - **V1/3/4**（Windows 7〜10 初期）：可変長エントリ、Stream 名＝`Checksum` の16進
  - **V6**（Windows 10 20H2 以降 / 11）：**可変長 0x82 + PathSize×2 + 4 バイト**、Stream 名＝`EntryID` の10進
- 各エントリの `AccessCount`（アクセス回数）・`NetBIOSName`（コンピュータ名）・`LastModified` の取り出し
- 番号ストリーム＝内蔵 LNK の解析（ターゲットパス・タイムスタンプ・ドライブ情報）
- `knownfolder:{GUID}` 形式の Destin パスはそのまま保持（実パスは内蔵 LNK 側が優先）
- 詳細表示では、既知の AppID に**参考アプリ名**を併記（例 `a61657a5e5dfbdc (Notepad, Windows 11)`）。小さな組み込みリストで引くだけなので、未知の AppID には付かない。裏取り・計算は `jl_appid` で行う
- 出力：既定の詳細表示 / CSV（`lnk_decode` と揃え、第2列は `jumplist_file`、末尾に `access_count`）

## 処理の流れ

```
main           ── CLI 解釈、ファイルを開く
  └ cfb_open       ── CFB ヘッダ検証 → FAT/MiniFAT 構築 → Directory 読み込み
      └ destlist_parse ── DestList バージョン判定 → エントリ列挙(V1/3/4 と V6 いずれも可変長)
          └ cfb_get_stream ── エントリの Stream 名で番号ストリームを取得
              └ lnk_parse_buf  ── 内蔵 LNK パーサでメモリ上の LNK を解析
                  └ 出力       ── 詳細 / CSV
```

## ビルド

```bash
make            # gcc -std=gnu11、jl_decode を生成
make install    # ~/bin へ配備(DESTDIR で変更可)
make clean
```

## 使い方

```bash
jl_decode file.automaticDestinations-ms        # 詳細表示
jl_decode -c  file.automaticDestinations-ms    # CSV出力(ヘッダなし)
jl_decode -ch file.automaticDestinations-ms    # CSV出力(ヘッダあり)
```

CSV 列：`lnk_decode` と同一の11列＋`access_count`。`timestamp` は `DestList.LastModified`（実アクセス時刻）を
優先し、N/A のときは内蔵 LNK の `target_mtime` にフォールバックする。
