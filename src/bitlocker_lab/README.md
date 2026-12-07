# bitlocker_lab — BitLocker 検証ボリュームを作る

書籍『デジタル・フォレンジックの原理』第2部「BitLocker 暗号化ディスクの保全と復号」章の
ハンズオン用に、**小さい BitLocker テストボリューム**を作る Windows バッチ。

## なぜ「作る」スクリプトなのか

完全暗号化した BitLocker ボリュームは**暗号文＝非圧縮**で、実運用サイズ（GB 級）だと
公開リポジトリに載せられない。そこで ~40 MB の小さな VHD を各自で生成し、Linux 側で
`dislocker` → `mft_decode` と解析する、という再現可能な流れにしている。鍵（回復キー）は
生成のたびに新しくなるので、**作った本人が本当の鍵で解く**——テスト用の固定鍵を配る
よりフォレンジックとして素直である。

## 作る（Windows 側）

WIN11JA114 などの Windows 機で、**管理者の cmd** から実行する。

```bat
bl_create.cmd
```

- 途中、BitLocker のパスワードとして `hellobitlocker` を 2 回入力する。
- `manage-bde -protectors -get` が表示する **Numerical Password（回復キー）を控える**。
  これが Linux 側の `dislocker` に渡す鍵になる。
- 既定で `C:\bl_test_small.vhd`・40 MB。`set SIZE=64` 等で上書き可（極小ボリュームは
  BitLocker に拒否されるので、`-on` がエラーなら上げる。40 MB は実績あり）。

できあがるもの：

| 項目 | 値 |
|---|---|
| VHD | `C:\bl_test_small.vhd`（40 MB・固定・MBR・NTFS・ラベル BLTEST） |
| 暗号化 | XTS-AES-128・完全暗号化 |
| プロテクター | ユーザーパスワード `hellobitlocker` ＋ 数値回復キー（毎回新規） |
| 中身 | `\Documents\report.docx`・`\secret.txt`・`\test.txt` |
| 削除痕跡 | `\to_be_deleted.txt` を**暗号化後に作成→削除**（MFT に削除レコードが残る） |

## 解く（Linux 側）

作った VHD を解析ホスト（例：kali081）に渡し、パーティション 1 の開始オフセットを
`-FVE-FS-` 署名から求めてから `dislocker-fuse` で復号する。復号ボリュームは通常ファイル
として見えるので、`mft_decode` などをそのまま適用できる（`sudo` 不要）。

```sh
# パーティション1(=BitLocker ボリューム)の開始オフセットを探す
grep -abom1 -- "-FVE-FS-" bl_test_small.vhd      # 署名位置。ボリューム先頭はその3バイト手前

mkdir -p /tmp/bl
# 回復キーで
dislocker-fuse -V bl_test_small.vhd -O <offset> -p<回復キー> -- /tmp/bl
# またはパスワードで
dislocker-fuse -V bl_test_small.vhd -O <offset> -u"hellobitlocker" -- /tmp/bl

# 復号ボリューム(NTFS)を MFT から調べる(自作デコーダ)
mft_decode /tmp/bl/dislocker-file                 # report.docx などの MFT レコード
fls -rp   /tmp/bl/dislocker-file | grep report    # Sleuth Kit でも確認できる

fusermount -u /tmp/bl
```

`dislocker` は本リポジトリの道具ではなく、Linux の BitLocker 復号ツール（`apt install
dislocker`）。`mft_decode` ほかの MFT 系デコーダは本書の自作ツールで、`src/ntfs_decode/`
系に置いている。詳細は本書第2部「BitLocker」章のハンズオンを参照。
