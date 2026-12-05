# case_usbdisk — 外部ディスクの接続履歴（レジストリ PartitionTableCache ＋ Event 1006）

書籍『デジタル・フォレンジックの原理』のハンズオン用データ。検証用 VM
（`WIN11JA114`、Windows 11 日本語）から採取した **SYSTEM ハイブ**と
**Partition/Diagnostic イベントログ**で、実在の個人情報・資格情報は含まれていない。
現れるのはラボの機材だけ——VMware 仮想 NVMe ディスクと、Realtek RTL9210B-CG の
USB-NVMe アダプタ経由で接続した外付けディスクである。

このデータは二つの章で共通して使う。

- **第4部「レジストリ」**（構造 / hbin・cell / `regf_decode`）——`SYSTEM` を 1 層目
  デコーダ `regf_decode` で解き、キー・値・LastWrite を取り出す素材。
- **第6部「外部記憶媒体の接続履歴調査」**——`SYSTEM` の `PartitionTableCache`
  （スナップショット）を `reg_ptcache` で、`Partition%4Diagnostic` の Event ID 1006
  （全接続履歴）を `pt_timeline` で解く。両者で「面」を突き合わせる。

## ファイル

| ファイル | 内容 |
|---|---|
| `SYSTEM` | 保全した SYSTEM ハイブ（原名のまま）。`CurrentControlSet`＝`ControlSet001`。`PartMgr` の `PartitionTableCache` に **4 台**の GPT ディスクのキャッシュを保持 |
| `Microsoft-Windows-Partition_Diagnostic.evtx` | `Microsoft-Windows-Partition%4Diagnostic.evtx`（`%4`＝`/`）をファイル名安全に改名したもの。Event ID 1006 を **60 件**（`2026-01-12` 〜 `2026-12-04`） |

派生物（`evtx_decode`/`reg_ptcache`/`pt_timeline` の出力）は同梱しない。読者が
自分で生成して確かめる。

## 完全性の検証

| 対象 | SHA-256 |
|---|---|
| `SYSTEM` | `3c5828658b34694bb4ba0cb3e4ff3d75d1df6e051f9767bf24bc73288ddb6399` |
| `Microsoft-Windows-Partition_Diagnostic.evtx` | `f3765a8580d0453b19479b5f190fc737adc011e89b513be4f3fd20e4fbb35585` |

```bash
shasum -a 256 SYSTEM Microsoft-Windows-Partition_Diagnostic.evtx
```

## 読み方

**① レジストリのスナップショット**（`reg_ptcache`、第4部・第6部）。最終接続時点の
GPT レイアウトが 4 台分キャッシュされている。

```text
$ regf_decode -f -d "*PartitionTableCache" SYSTEM | reg_ptcache | grep -E '=== Device|Partition Count'
=== Device #1  [NVMe VMware_Virtual_N] ===
  Partition Count:  4
=== Device #3  [Realtek RTL9210B-CG] ===
  Partition Count:  3
  ...
```

**② 全接続履歴のタイムライン**（`pt_timeline`、第6部）。Event 1006 は上書きされない
ので、スナップショットには残らない過去の変化まで追える。

```text
$ evtx_decode -t -e 1006 Microsoft-Windows-Partition_Diagnostic.evtx > evtx1006.txt
$ pt_timeline evtx1006.txt --summary
  DISK 1: RTL9210B-CG ...
  ★ Rec#24  2026-12-04T06:07:11Z  PartCount 2 → 1   [DELETED] 'Basic data partition'
  ★ Rec#25  2026-12-04T06:13:52Z  PartCount 1 → 0   [DELETED]
  ★ Rec#27  2026-12-04T06:17:07Z  PartCount 0 → 1   [NEW] 'Microsoft reserved partition'
  ★ Rec#28  2026-12-04T06:17:52Z  PartCount 1 → 2   [NEW] 'Basic data partition'
  ...
```

RTL9210B の外付けディスクは、`06:07`〜`06:13` に既存パーティションを削除して
**パーティション 0 個まで消去**し、その直後（`06:17`〜）に MSR から順に
**ゼロから再パーティション**している。スナップショット（`reg_ptcache`）だけなら
最終状態しか見えないが、Event 1006 がこの初期化と再構築の全過程を時刻付きで記録している
——「Fact is Fact」を積み上げられるのはこの追記ログの側である。

## 採取方法

ラボの `WIN11JA114` で USB-NVMe アダプタ（Realtek RTL9210B-CG）経由の外付けディスクを
抜き差し・再パーティションし、`SYSTEM` ハイブを `reg save`、Partition/Diagnostic ログを
`wevtutil epl` で保全した。

ツールは本リポジトリの `src/` 以下——`regf_decode`/`evtx_decode` はそれぞれ
`src/regf_decode/`・`src/evtx_decode/`、`reg_ptcache` は `src/reg_decode/`、
`pt_timeline` は `src/dfir_tools/`。
