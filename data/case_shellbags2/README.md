# case_shellbags2 — ShellBags 統制実験の検証データ（第6部 ShellBags 章 49.2）

書籍『デジタル・フォレンジックの原理』**第6部**の ShellBags ハンズオン、**49.2「自分で操作して
データを取る（統制実験）」**用のデータ。`case_shellbags`（49.1 の公開データ）とは**別のデータ
セット**で、こちらは「どの操作が・どのハイブに・どの時刻で記録されるか」を**時刻の正解つき**で
検証するためのもの。

統制実験の内容：クリーンな Windows 11 に VHD で第2ディスク `X:` を用意し
（`src/shellbags_lab/create_vhd.cmd`）、`X:\lab\alpha\bravo\{charlie,charlie1,charlie2,charlie3}`
を手で作成（各フォルダの作成時刻を `ls-files.cmd` で記録）。その後、エクスプローラーの
**左ペインでツリー展開**し、続いて**右ペインで開き**、各操作を `now.cmd` で時刻の窓として挟んだ
（バッチは `src/shellbags_lab/`）。採取はゲストを**クリーンシャットダウン**してから
（レジストリの遅延書き込み対策）仮想ディスクを読み取り専用でマウントして行った。

> [!NOTE]
> ハンズオンの基本は**読者が自分で実験する**こと。この公開データは、自分でやらない読者が
> **本書の出力と突き合わせて検証する**ためのフォールバックである。

## ファイル

| ファイル | 元の場所 / 中身 |
|---|---|
| `NTUSER.DAT` | `C:\Users\endoaki\NTUSER.DAT`。デスクトップ/ネットワーク名前空間（この実験の `X:` は入らない＝Network の旧履歴のみ） |
| `UsrClass.dat` | `…\Local\Microsoft\Windows\UsrClass.dat`。**ローカルドライブ `X:` で開いたフォルダ**がここに入る（本実験の主役） |
| `test_disk.vhd.gz` | 第2ディスク `X:`（`C:\test_disk.vhd`）の gzip。`lab\alpha\bravo\charlie*` が入った 32MB の NTFS VHD。`mft_ref` 照合（`mft_decode`）用 |

検証機（Windows 11・`win11ja114`・ユーザー `endoaki`）の実データ。実在の第三者の個人情報は
含まない。

> [!WARNING]
> `UsrClass.dat` には本実験の `X:\lab\…` 以外に、その機械の既存の閲覧履歴も入っている。
> 実験の照合では `X:\lab`／`alpha`／`bravo`／`charlie*` の行だけを見る
> （`| grep -iE 'lab|alpha|bravo'`）。

## 使い方

```bash
# UsrClass を解いて X:\lab の統制実験データを見る（source 列は BagMRU パスから自動判定）
SID=S-1-5-21-842971399-2517075446-1932419135-1001_Classes
regf_decode -f -p "/$SID/Local Settings/Software/Microsoft/Windows/Shell/BagMRU" UsrClass.dat \
  | sb_decode --header | grep -iE 'mru_time|X:'

# VHD の MFT エントリ番号（mft_ref の正解）。MBR 第1パーティションを切り出して渡す
gunzip -k test_disk.vhd.gz
dd if=test_disk.vhd of=part1.img bs=512 skip=128 count=63360
mft_decode part1.img | grep -iE '\blab\b|alpha|bravo|charlie'
```

`-f`（全バイナリ）は必須（PIDL は 32 バイトを超える）。CSV 列は
`mru_time, modified, accessed, created, mft_ref, source, kind, decoded_path, bagmru_path`
（時刻は ISO8601・UTC、列順は M,A,C で `mft_decode` と同じ）。

要点：`mru_time`＝そのフォルダの子が列挙された操作時刻、`modified/accessed/created`＝フォルダ
自身の時刻の**スナップショット**（開いた時点で凍結）。`sb_decode` の `accessed` と `mft_decode`
の `accessed` を比べると、ShellBags が「タイムカプセル」であることが分かる（本文 49.2 参照）。

## SHA-256

```
f5963fda8b52e64d95c6a082d8fca6ec89967b4b6c08608f5029ee1e181fd23c  NTUSER.DAT
4e5bc73da8a0d4236348029ae7a3678c46e9da5955bdc1b2b0456ee78b6f2f27  UsrClass.dat
ff5a21a3e3e31c77ab42cc42da36a05bcd8e562acd6421337d8fd68b24612850  test_disk.vhd.gz
```
