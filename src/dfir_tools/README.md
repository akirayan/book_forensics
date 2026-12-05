# dfir_tools — DFIR 整理・タイムライン化スクリプト群

保全済みアーティファクトから痕跡を取り出し、CSV や時系列に整えるスクリプト置き場。
コンパイル不要(シェル / Python)。`make install` で `~/fileserver/scripts`(PATH 内)へ配備する。

| ツール | 種別 | 役割 |
|---|---|---|
| `pt_timeline` | Python | `evtx_decode -t -e 1006` の出力から、ディスクごとのパーティションテーブル変化(接続/切断/追加/削除/リサイズ)を時系列で可視化 |
| `dfir_service_added.sh` | shell | Event 7045(サービスインストール)の抽出・整形 |
| `dfir_service_list.sh` / `.cmd` | shell / bat | サービス一覧(Unix 側解析 / Windows 側採取) |
| `dfir_outbound_logon.sh` | shell | Event 4648(明示的資格情報ログオン)の整形 |
| `dfir_session_list.sh` / `dfir_session_timeline.sh` | shell | ログオンセッションの一覧 / 時系列化 |
| `e2c.sh` | shell | evtx → CSV の補助 |

## pt_timeline の使い方

`evtx_decode -t -e 1006` のテキスト出力を入力に取る。ファイル引数を省略すると
標準入力から読むため、パイプでもファイル指定でも動く。

```sh
evtx_decode -t -e 1006 Microsoft-Windows-Partition%4Diagnostic.evtx > evtx1006.txt

pt_timeline evtx1006.txt              # 全ディスクのタイムライン + サマリ
pt_timeline evtx1006.txt --disk 1     # 特定ディスクのみ
pt_timeline evtx1006.txt --summary    # 変化イベントだけ
pt_timeline evtx1006.txt --csv        # CSV 出力(1 レコード・1 パーティション毎に 1 行)
```

`--csv` の列は
`RecordID,Timestamp,DiskNumber,DiskModel,DiskSerial,DiskGUID,PartitionCount,EntryIndex,PartNumber,TypeName,Name,StartLBA,EndLBA,SizeGB,TypeGUID,UniqueGUID,Change`。
差分検出は**パーティション固有 GUID(UniqueGUID)をキー**として前後レコードを比較し、
`[NEW]`/`[DELETED]`/`[RESIZED]`/`[DISK APPEARED]`/`[DISK DISAPPEARED]` を判定する。

> SYSTEM レジストリ側の `PartitionTableCache`(最終接続のスナップショット)は
> [`../reg_decode/reg_ptcache`](../reg_decode/) で解く。pt_timeline は evtx の
> Event 1006(全接続履歴)を担い、両者で「面」を突き合わせる。

詳細は本書『デジタル・フォレンジックの原理』第6部「外部記憶媒体の接続履歴調査」を参照。
