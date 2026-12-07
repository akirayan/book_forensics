# case_disk — ディスク/パーティションの検証イメージ（第1部）

書籍『デジタル・フォレンジックの原理』**第1部「ディスクとファイルシステム」**のハンズオン用
イメージをまとめた。MBR/GPT のパーティションテーブルと、UEFI ブートの ESP（FAT32）を
扱う。いずれも検証用に作成したもので、実在の個人情報・資格情報は含まない。解析に使う
自作デコーダ（`mbr_decode` / `gpt_decode` / `fat_decode`）は `src/` にある ―― **コードは
`src/`、データはこの `data/case_disk/`**。

## ファイル

| ファイル | 内容 | 使う章 |
|---|---|---|
| `mbr_test.img.gz` | 10 MB・MBR。プライマリ2区画（NTFS 4M＋Linux 4M） | パーティション（`part01_01`） |
| `ebr_test.img.gz` | MBR＋**拡張区画＋論理区画**（EBR チェーン） | 同上 |
| `gpt_test.img.gz` | 10 MB・**GPT**（保護MBR＋GPTヘッダ＋区画エントリ） | 同上 |
| `esp.img.gz` | 約18MB(圧縮)。Windows 11（UEFIブート）機から **ESP（FAT32）だけを切り出した** raw イメージ。展開すると約200MB。中身は `EFI/Boot/`・`EFI/Microsoft/` のブートファイル | UEFI/ブート（`part01_02`） |

`.gz` は展開して使う（元の `.gz` は残す）。

```bash
gunzip -k mbr_test.img.gz        # mbr_test.img ができる
gunzip -k ebr_test.img.gz
gunzip -k gpt_test.img.gz
gunzip -k esp.img.gz             # esp.img（約200MBのFAT32 raw）
```

> [!NOTE]
> `part01_01` は `dd`＋`fdisk`/`gdisk` で**読者が自分で作る**手順も載せている。その場合、
> ディスク署名（MBR）や GUID・CRC32（GPT）は乱数なので**本文の数字とは必ず異なる**が、
> 構造は同じでデコーダの読み方は変わらない。ここの `.gz` は「本文と同じ出力を再現したい」
> ときの保険だ。

## パーティションテーブル（mbr/ebr/gpt）の使い方

```bash
./mbr_decode mbr_test.img          # MBR 区画表をデコード
./mbr_decode ebr_test.img          # 拡張＋論理（EBR チェーン）
./gpt_decode gpt_test.img          # GPT をデコード
```

## ESP（esp.img）の使い方

ESP パーティション単体なので GPT のオフセット計算は不要。そのまま FAT32 としてマウント
できるし、マウントせず `fat_decode` を生イメージに向けてもよい。

```bash
mkdir -p /mnt/esp
sudo mount -o ro,noexec,nodev,loop esp.img /mnt/esp
ls -lR /mnt/esp/EFI
sudo umount /mnt/esp

# マウントせず自作デコーダで
fat_decode esp.img | head
```

ブート構成情報 `EFI/Microsoft/Boot/BCD` はレジストリ（REGF）ハイブで、ブートローダのパスや
デバイス GUID を含むが、ユーザーの資格情報は含まない。

## 完全性の検証

| 対象 | SHA-256 |
|---|---|
| `mbr_test.img.gz` | `1d56130b4e2c54a4c16b90f692815b6310bc1ce1b6c892575957e24c5fffa382` |
| `ebr_test.img.gz` | `6bc72e72846c7477c87106bac7174e3a758205303a40fab0d9c0d59912d393ea` |
| `gpt_test.img.gz` | `8127f2dabeba4b49474dd0a96cc336d42094d92997212dffd2a77448a73ba1cf` |
| 展開後 `esp.img` | `dd8399c64d103b56926047989c327c7967659b7ad4bcdf7b3cff172d4f7d2249` |

```bash
shasum -a 256 mbr_test.img.gz ebr_test.img.gz gpt_test.img.gz
gzip -dc esp.img.gz | shasum -a 256       # -> dd8399...（展開後 esp.img）
```

詳細は本書第1部「ディスクとファイルシステム」各章を参照。
