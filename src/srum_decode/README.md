# srum_decode — Windows SRUM(SRUDB.dat / ESE)の自作デコーダ【WIP】

`C:\Windows\System32\sru\SRUDB.dat`（**ESE / JET Blue** データベース）を、ライブラリに頼らず
**C で一から**読む学習・調査用ツール。SRUM は「どのアプリが・いつ・どれだけ（CPU/IO/
ネットワーク送受信）」を1時間刻みで約30〜60日ぶん記録する。中でも **Network Data Usage**
（アプリ別の送受信バイト）はデータ持ち出し（exfiltration）の決定打になる。

目的は「ツールの出力を信じる」ことではなく、**ESE の構造を自分の手で解いて理解する**こと
（`~/src/wheel_reinvention/` の方針＝車輪の再発明）。フォレンジック本の SRUM 章（第6部）で使う。

## 進捗

- [x] **第1段：DB ヘッダの解析と表示**
  - 署名 `0x89ABCDEF`・Format Version `0x620`・File Type・**Page Size 4096**・
    Database State（3=Clean shutdown）等を表示。
  - **XOR-ECC チェックサムを実装し、ヘッダページの格納値と一致を確認**（ページ検証の基礎）。
- [x] **第2段：ページ構造（ページヘッダ + 末尾のタグ配列）の走査**（`-p`）
  - ページヘッダ40B（0x18=FDP／0x1C=avail_size／0x20=avail_offset／0x22=tag数／0x24=flags）を解き、
    全論理ページのマップ（FDP・種別 root/leaf/branch/index/longvalue・タグ数・prev/next）を出す。
  - タグ数フィールドは上位ビットがフラグ（root/index で bit12 等）なので `page_size/4` 幅でマスク。
- [x] **第3段：カタログ `MSysObjects`（FDP=2）からテーブル/列定義を引く** ← 現状ここ（`-c`）
  - リーフタグ＝`[common_key_size:2][local_key_size:2][local_key][record]`、record＝
    `[last_fixed:1][last_var:1][var_off:2][固定データ][null bitmap][可変offset配列][可変データ]`。
    固定列は ObjidTable(1)/Type(2)/Id(3)/Coltyp(4)、Name は可変列128。
  - 全テーブル（名前・FDP）と各列（名前・JET型）を出す。自己記述カタログで裏取り。
  - 実機で主要 SRUM テーブルを特定＝**Network Data Usage `{973F5D5C-…}`(FDP=30)**（列：TimeStamp・AppId・
    **BytesSent/BytesRecvd**＝exfil）、Application Resource Usage `{D10CA2FE-…FA89}`(21)、
    Network Connectivity `{DD6636C4-…}`(24)、`SruDbIdMapTable`(8)。
- [x] **第4段：`SruDbIdMapTable`（FDP=8）の解決** ← 現状ここ（`-m`）
  - 列 IdType(UByte)@rec+4／IdIndex(Long)@rec+5／IdBlob(タグ付き列256)。タグ付きデータは
    offset の 0x4000 ビットが立つと先頭1バイトがフラグ（スキップする）。
  - IdType==3 は **SID**（`rev・authority(6B big-endian)・subauth×4B` を整形）、それ以外は **アプリ名**
    （UTF-16LE。SRUM 形式 `!!<exe>!<時刻>!<hash>![サービス]`）。
  - 実機で app=1814/sid=231 を解決。S-1-5-18/19/20 等も正しく出る。これで AppId/UserId を実体に引ける。
- [x] **第5段：Network Data Usage `{973F5D5C-…}`（FDP=30）のレコード抽出 → CSV** ← 完成（`-n`）
  - 固定列 TimeStamp@+8（DateTime=OLE日付 double → ISO8601）／AppId@+16／UserId@+20／
    BytesSent@+40（LongLong）／BytesRecvd@+48（LongLong）を取り、AppId/UserId を第4段の IdMap で解決。
  - 出力：`timestamp,app,user,bytes_sent,bytes_recvd` の CSV（標準出力）。既定はアプリ別行のみ 2817 行。
  - 送信量でソートすると、ネットワーク保全（`ewfacquire.exe` 25.9GB）やメモリ採取（`DumpIt.exe` 4.3GB）など
    **大量送信したアプリが時系列で浮かぶ＝持ち出し（exfiltration）調査の決定打**。
  - SRUM は各スナップショットに**総量(集計)行**(`AppId=1`/`UserId=2`、IdMap に実体なし＝採番は3始まりで1・2は欠番)を1本書く。その時間帯の通信総量(全アプリ合計以上)で、`-n` 既定では**除外**し本数のみ stderr 表示。`--full` で含める(その参照は `#1`/`#2` と出す)。TimeStamp はスナップショット実時刻(分精度・秒00、毎時00分ではない)・**UTC**(出力の `Z`。現地時間は時差を足す。JST=+9h)。

## ビルド / 使い方

```bash
make
./srum_decode SRUDB.dat     # 現状: DB ヘッダを表示
```

## 検証データ

実機 `win11ja114`（Windows 11）の `SRUDB.dat` を `~/fileserver/cases/case_srum/` に採取済み
（ESE version 0x620 / page size 4096 / clean shutdown）。
