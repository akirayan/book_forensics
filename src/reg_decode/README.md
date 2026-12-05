# reg_decode — 2nd-layer registry/artifact decoders

Windows レジストリ解析の**2層目**のツール置き場。

- **1st layer**: [`regf_decode`](../regf_decode/) が regf ハイブ
  (SYSTEM / SOFTWARE / NTUSER.DAT …) を解析し、
  `/PATH|TYPE|VALUE` 形式のテキストに展開する。
- **2nd layer (ここ)**: その出力(または regedit.exe の `.reg` 出力)を
  入力に取り、特定のアーティファクトを人間が読める形に解く。

各ツールは独立した単機能ツール(1 ソース = 1 ツール)で、`sb_decode` のような
「複数ソースで 1 ツール」とは設計が異なる。

## 収録ツール

| ツール | 種別 | 解くもの |
|---|---|---|
| `reg_ptcache` | C | `PartitionTableCache`(partmgr) — 過去に接続した GPT/MBR ディスクの Disk GUID・パーティション GUID・LBA・名前 |
| `reg_poladtev` | C | `SECURITY\Policy\PolAdtEv`(REG_NONE) — 監査ポリシーのバイナリ。カテゴリ/サブカテゴリ毎に 監査なし/成功/失敗/両方 を解く。死活前(dead disk)で `auditpol /get` の代わりに「何が記録される設定だったか」を読む |

(reg_userassist / reg_amcache / reg_shimcache / reg_mounteddevices も順次追加予定)

> Event ID 1006(Partition/Diagnostic)の時系列解析ツール `pt_timeline` は、
> レジストリと無関係(evtx 由来)のため [`../dfir_tools/`](../dfir_tools/) へ移動した。

## ビルド / 実行

C ツールは `make`、Python ツールはそのまま実行する。

```sh
make                 # C ツール全部(reg_ptcache / reg_poladtev)
make reg_ptcache     # 個別
```

新しい C ツールは `Makefile` の `TOOLS` に名前を足す。

## reg_ptcache の使い方

`regf_decode -d "*PartitionTableCache"` で全デバイスのキャッシュ値を
`…|REG_BINARY|…` のフル hex で出し、パイプで渡す。

```sh
regf_decode -d "*PartitionTableCache" SYSTEM.hive | reg_ptcache
```

`-c`/`--csv` で CSV 出力。入力は regedit.exe の `.reg`(`"…"=hex:`) /
`regf_decode` のパイプ(`…|REG_BINARY|…`) の 2 形式(いずれも SYSTEM レジストリ由来)
に対応する。Event ID 1006 の `PartitionTable` の解析は `../dfir_tools/pt_timeline` を使う。

## reg_poladtev の使い方

`regf_decode` で `SECURITY` ハイブの PolAdtEv 値をフル hex で出し、パイプで渡す。
単一の値なので `-f -p`(その値だけを 2 行で出す)を使うのが素直。

```sh
regf_decode -f -p "/ROOT/Policy/PolAdtEv" SECURITY | reg_poladtev             # 英語(既定)
regf_decode -f -p "/ROOT/Policy/PolAdtEv" SECURITY | reg_poladtev --ja        # 日本語
regf_decode -f -p "/ROOT/Policy/PolAdtEv" SECURITY | reg_poladtev --csv       # CSV(英語)
regf_decode -f -p "/ROOT/Policy/PolAdtEv" SECURITY | reg_poladtev --csv --ja  # CSV(日本語)
```

**既定は英語**で、`auditpol /get /category:*` と同じ語彙(カテゴリ名・サブカテゴリ名・
Success/Failure)で出力する(ただし **PolAdtEv のバイト順**で並ぶ。auditpol の表示順
とは異なる)。`--ja` を付けると日本語になり、人間向け表示にも CSV にも効く
(`--en` も受け付けるが既定と同じ英語)。CSV の列は
`Category,CategoryGUID,ByteIndex,Subcategory,Setting,RawHex` で、文字列の列は言語
フラグに従い、`RawHex` は生の値(0〜3)。入力は `regf_decode` のパイプ
(`…|REG_NONE|…`) / regedit の `.reg`(`"…"=hex:`) / 生の hex 列に対応。

> `regf_decode -d "*PolAdtEv/(default)"` でも渡せる(`reg_poladtev` は `hex:`
> ブロックを拾うので結果は同じ)。ただし `-d` は「どの値をフル hex で**ダンプ**
> するか」を指定するもので**フィルタではない**ため、ハイブのツリー全体も一緒に
> 出力される。単一の値には `-f -p` のほうがきれい。なお切り詰められた入力
> (`…[NN bytes]`)は検出してエラーにするので、`-f`(または `-d`)でフル値を渡すこと。

> 構造はフォーマット仕様書ではなく、実ハイブのバイト列から起こし、
> kazamiya 氏「PolAdtEv_Structure」(rev5) と `auditpol /list /category /v`・
> `auditpol /get /category:*` の実出力で裏取りした。ヘッダ/フッタの未確定
> バイトは意味を付けず unknown のまま表示する(Fact is Fact)。

詳細は本書『デジタル・フォレンジックの原理』第5部「Windows イベントログ」
(監査ポリシー — 何が記録されるか)を参照。
