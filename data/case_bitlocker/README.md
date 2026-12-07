# case_bitlocker — BitLocker 暗号化ボリュームの復号と MFT 調査

書籍『デジタル・フォレンジックの原理』第2部「BitLocker 暗号化ディスクの保全と復号」章の
ハンズオン用データ。検証用 VM `WIN11JA114` で作成した、**小さい BitLocker テスト VHD**で
ある。実在の個人情報・資格情報は含まない。鍵はテスト用（下記）で、作成手順は
`src/bitlocker_lab/bl_create.cmd` に公開している。

> 実運用サイズ（GB 級）の完全暗号化 VHD は暗号文＝非圧縮で配布できないため、
> ~40 MB の小さな版を使う。鍵を知った状態で `dislocker` → `mft_decode` と解析する、
> 「保全の壁を越えてからディスクを読む」流れをそのまま再現できる。

## ファイル

| ファイル | 内容 |
|---|---|
| `bl_test_small.vhd` | 40 MB・固定 VHD・MBR・1 パーティション（NTFS・ラベル BLTEST）。BitLocker **XTS-AES-128・完全暗号化**。BitLocker ボリュームの先頭は**オフセット 65536**（パーティション1＝セクタ128） |
| `bl_test_small_log.txt` | 作成時の `diskpart` / `manage-bde` の実ログ（`WIN11JA114`）。暗号化方式・保護機能・回復キーの発行がそのまま残る |

中身（復号後の NTFS）：

| パス | 状態 |
|---|---|
| `\Documents\report.docx` | 通常ファイル |
| `\secret.txt` / `\test.txt` | 通常ファイル |
| `\to_be_deleted.txt` | **暗号化後に作成→削除**。MFT に削除レコードが残る（`mft_decode` で `DELETED`） |

## 鍵（テスト用）

| 保護機能 | 値 |
|---|---|
| ユーザーパスワード | `hellobitlocker` |
| 数値回復キー | `070334-393646-467775-682682-533555-297781-140327-139106` |

## 完全性の検証

| 対象 | SHA-256 |
|---|---|
| `bl_test_small.vhd` | `fe50edea9ab08a6a5a6fe2a935055113acb67e7e31c380dffd3da1370c92f4d9` |
| `bl_test_small_log.txt` | `32768f6adc943416f4c536e8b5e358ea933868579a96e4582c794cd5731f66cb` |

```bash
shasum -a 256 bl_test_small.vhd bl_test_small_log.txt
```

## 読み方（Linux での復号 → MFT 調査）

BitLocker ボリュームはオフセット 65536 から始まる。`dislocker-fuse` で復号すると、
復号結果は通常ファイル（`dislocker-file`）として現れるので、`mft_decode` などを
`sudo` なしでそのまま適用できる。

```bash
mkdir -p /tmp/bl

# 回復キーで
dislocker-fuse -V bl_test_small.vhd -O 65536 \
  -p070334-393646-467775-682682-533555-297781-140327-139106 -- /tmp/bl
# またはパスワードで
dislocker-fuse -V bl_test_small.vhd -O 65536 -u"hellobitlocker" -- /tmp/bl

# 復号ボリューム(NTFS)を自作デコーダで MFT 調査
mft_decode /tmp/bl/dislocker-file
#   \Documents\report.docx などが IN_USE、to_be_deleted.txt が DELETED で出る

fusermount -u /tmp/bl
```

`dislocker` は Linux の BitLocker 復号ツール（`apt install dislocker`）。`mft_decode` ほかの
MFT 系デコーダは本書の自作ツール（`src/ntfs_decode/` 系）。VHD の作り直しは
`src/bitlocker_lab/bl_create.cmd`（Windows）。詳細は本書第2部「BitLocker」章を参照。
