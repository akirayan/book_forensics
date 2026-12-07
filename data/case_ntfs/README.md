# case_ntfs — NTFS 解剖（第3部）のハンズオン用イメージ

書籍『デジタル・フォレンジックの原理』**第3部「NTFS を解剖する」**で使う検証用ディスク
イメージをまとめた。いずれも検証用 VM（`WIN11JA114` ほか）で作成したもので、実在の
個人情報・資格情報は含まない。解析に使う自作デコーダ（`ntfs_vbr` / `mft_decode` /
`mft_runlist` / `mft_ads_dump` / `usn_decode` / `usn_carve` / `logfile_decode` ほか）は
`src/ntfs_decode/` にある ―― **コードは `src/`、データはこの `data/case_ntfs/`** に置く。

## ファイル

| ファイル | 内容 | 使う章 |
|---|---|---|
| `HDD10MB-flat.vmdk` | 10 MB・MBR・区画1 が 4 MB の NTFS（`E:` 相当、練習用）。先頭オフセット `65536`（セクタ128）。`dns-icmp.pcapng` に `Zone.Identifier` ADS が残る | VBR / MFT / ADS / DataRun / FileTime（`part03_01`〜`05`） |
| `HDD10MB.vmdk` | 上の flat を指す VMware 記述子（`RW 20480 FLAT "HDD10MB-flat.vmdk" 0`）。**flat と同じ場所に置くこと** | 同上 |
| `case_usn.vhd.gz` | 約 32 MB・NTFS（`F:`）。`fsutil usn createjournal` で USN を有効化し、作成・改名・削除・コピーを数回行った。`MFT#55` が 3 回使い回されている（lifecycle 題材） | USN / USN carve / `$LogFile` / lifecycle（`part03_06`〜`08`） |
| `case_copy.vhd.gz` | 約 64 MB・NTFS。`ABCD` フォルダ（101 ファイル）を **コピー → 削除 → 再コピー** した | コピー/削除ケーススタディ（`part03_09`） |

`.gz` は展開して使う（元の `.gz` は残す）。

```bash
gunzip -k case_usn.vhd.gz        # case_usn.vhd ができる
gunzip -k case_copy.vhd.gz       # case_copy.vhd ができる
```

## 使い方（ループデバイスに繋ぐ）

区画を名前で指せるよう、`losetup -P`（読み取り専用 `-r`）で繋ぐ。

```bash
# 例: HDD10MB
sudo losetup -r -f -P --show HDD10MB-flat.vmdk     # 例 /dev/loop0 … 区画は /dev/loop0p1
sudo ./ntfs_vbr /dev/loop0p1

# loop を使わず flat にオフセットを渡してもよい（root 不要）
./ntfs_vbr HDD10MB-flat.vmdk 65536
```

`HDD10MB-flat.vmdk` は中身が RAW のディスクイメージなので、`losetup -P` でカーネルが
区画を読み、`/dev/loop0p1` が生える。`case_usn.vhd` / `case_copy.vhd` も同様に
`/dev/loop0p1` が区画になる。

## 完全性の検証

| 対象 | SHA-256 |
|---|---|
| `HDD10MB-flat.vmdk` | `121dfd348707bccff97fc5bfeb67f50e2cf7e0b3bf48e09bc0329b2ae5739e1b` |
| `HDD10MB.vmdk` | `78dfb59d50812dde30b82b086c7100b74dfdccc55cc73800a71c6c8b6fa1f435` |
| `case_copy.vhd.gz` | `8830dcdb8c611f1e3ef28a38c90b1dde5812abab4ecaa5773b2161793971ca6a` |
| `case_usn.vhd.gz` | `be14128f982c3aefc2a4d6ab1c8665455df6e803b8996a44d367f8630af2652c` |

```bash
shasum -a 256 HDD10MB-flat.vmdk HDD10MB.vmdk case_copy.vhd.gz case_usn.vhd.gz
```

詳細は本書第3部「NTFS を解剖する」各章を参照。
