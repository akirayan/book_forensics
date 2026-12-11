# sb_decode — Windows ShellBags デコーダ（第2段）

Windows の **ShellBags**（ユーザーが開いたフォルダの履歴）を解読する調査用ツール。
ShellBags は `NTUSER.DAT` / `UsrClass.DAT` の `…\Shell\BagMRU` 以下に、各フォルダを表す
**ITEMIDLIST（PIDL / SHITEMID）** のバイナリとして格納される。sb_decode はこれを解いて、
「どのフォルダが、いつ開かれたか」を CSV で出す。

**二段構成の第2段**として作ってある ―― 生のレジストリ(ハイブ)解析は `regf_decode` が担い、
sb_decode は **`regf_decode` の出力を標準入力で受け取って**、その中の ShellBags 構造だけを解く。
（`~/src/wheel_reinvention/` の方針＝生ハイブ解析は一箇所に集約し、構造ごとのデコーダを薄く重ねる）

## 二段パイプライン

```bash
# NTUSER.DAT のデスクトップ系 ShellBags（source 列は自動判定で NTUSER）
regf_decode -f -p "/ROOT/Software/Microsoft/Windows/Shell/BagMRU" NTUSER.DAT \
  | sb_decode

# UsrClass.DAT（ルートは <SID>_Classes）。BagMRU ルートは自動判定するので -p はそこまで辿れば良い
regf_decode -f -p "/<SID>_Classes/Local Settings/Software/Microsoft/Windows/Shell/BagMRU" UsrClass.DAT \
  | sb_decode
```

- **`-f` 必須**：ShellBags の PIDL は 32 バイトを超える。`-f`（全バイナリ）が無いと途中で切れる
  （sb_decode は切り詰めを検出すると警告する）。
- `regf_decode` が REGF→hbin→cell→nk/vk を解き、`キーパス｜KEY｜時刻` と
  `キーパス/値名｜REG_BINARY｜hex` を出す。sb_decode はそれを読む。

## ビルド

```bash
make            # gcc -std=c11、sb_decode を生成
make clean
```

依存は C コンパイラのみ（iconv 不要）。

## 使い方

```
… | sb_decode [--source LABEL] [--header] [-v]
   sb_decode <regf_output.txt> [--source LABEL] [--header]

  [FILE]           regf_decode 出力をこのファイルから読む（既定: 標準入力）
  --source LABEL   CSV の source 列を明示指定（既定: BagMRU パスから NTUSER/UsrClass を自動判定）
  --header         CSV ヘッダ行を出す
  -v               詳細（Shell Item の hex ダンプを stderr へ）
```

パイプもファイル名も無い（端末に直結）か、入力が空のときは使い方を表示して終わる。

CSV 列（ヘッダは小文字・空白なし、タイムスタンプ等は裸、`decoded_path` のみ引用符）：

```
mru_time,modified,accessed,created,mft_ref,source,kind,decoded_path,bagmru_path
```

- **mru_time**：その BagMRU キーの最終書き込み時刻（＝そのフォルダが最後に開かれた時刻の目安）。ISO8601・UTC・FILETIME（100ns）。
- **modified/accessed/created**：Shell Item 内の FAT/NTFS タイムスタンプ（フォルダ自身の時刻）。列順は M,A,C で mft_decode と同じ。ISO8601・UTC・FAT は2秒精度。
- **mft_ref**：BEEF0004 拡張が持つ MFT エントリ参照（外部媒体のフォルダ特定に効く）。
- **source**：由来ハイブ（`NTUSER` / `UsrClass`）。2本の CSV を `cat｜sort` で束ねたとき行の出所を見分ける。
- **decoded_path**：`My Computer\C:\Users\…` と復元したパス（空白を含みうるので引用符付き）。**bagmru_path**：`Desktop\0\2\1` 形式。
- すべて UTC。他ツール出力と `cat｜sort` しやすいよう、タイムスタンプに引用符・` UTC` 接尾辞は付けない。

## ソース構成

| ファイル | 役割 |
|---|---|
| `main.c` | CLI、入力の読み込み、BagMRU ツリーの再帰走査（パス組み立て・MRU 時刻・1SPS 処理） |
| `sb_input.c/.h` | **regf_decode 出力のパーサ**。`keypath→{時刻, {値名→バイト列}}` のノード表を組む（第1段の入口の代替） |
| `sb_item.c` / `sb_item.h` | **PIDL/SHITEMID の解読**（`decode_shell_item`＋BEEF0004・GUID・FAT時刻・hexdump・CSV 出力） |
| `sb_main.h` | 共通定数・グローバル |

データの流れ：`regf_decode -f` → `sb_input`（ノード表）→ `main`（ツリー走査）→ `sb_item`（PIDL 解読）→ CSV。

## ShellBags 構造メモ（デコードの勘所）

- **BagMRU ツリー**：キーの入れ子がフォルダ階層そのもの。キー `X` の**値 `N`** ＝ 子キー `X/N` の
  Shell Item(PIDL)。子フォルダの名前は「親 `X` の値 `N`」から得る。
- **Shell Item(SHITEMID)**：offset 0x02 の type で種別（`0x1F` GUID、`0x2F` ドライブ、`0x31/0x32`
  フォルダ/ファイル）。名前・FAT 時刻・MFT 参照（BEEF0004 拡張）が埋まっている。
- **MRU Time**：そのノード（親キー）の last_written。同じ親の全エントリに同じ時刻が付く。
- **1SPS（AutoList）**：type=0x00＋`1SPS` シグネチャは Serialized Property Store。名前は出ないが
  サブキーは辿る（CSV は飛ばす）。

## フォレンジック的価値

ShellBags は、**ファイルやフォルダが削除された後も「かつてそこを開いた」痕跡**として残る。
外部 SSD/USB のフォルダ、ネットワーク共有、既に無いパスの閲覧履歴を復元できる。

## 方針・制限

- `Bags\<N>\Shell`（表示設定）や NodeSlot の完全展開は扱わない（本ツールは BagMRU のフォルダ履歴に集中）。
- 並び順は BagMRU の格納順（MRUListEx による並べ替えは将来）。
- **Fact is Fact**：PIDL に埋まった値を忠実に出す。難読化された値や欠損は、それと分かる形で扱う。
- 出力は決定論的。実機ハイブで `regf_decode` 版と旧・自前ハイブ版の出力一致を検証、AddressSanitizer clean。
