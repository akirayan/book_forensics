# case_srum — SRUM（SRUDB.dat）の検証データ（第7部 SRUM 章）

書籍『デジタル・フォレンジックの原理』**第7部「実行の痕跡」**の SRUM 章ハンズオン用データ。
SRUM が「どのアプリが・いつ・どれだけ（CPU/IO/ネットワーク）資源を使ったか」を
アプリ単位・1時間刻み・約30〜60日ぶん残すこと、中でも**ネットワークの送受信バイト数が
データ持ち出し（exfiltration）の決定打**になることを、ESE を一から解いて確かめる。
解析に使う自作デコーダ `srum_decode` は `src/` にある ―― **コードは `src/`、データはこの
`data/case_srum/`**。

> [!NOTE]
> ハンズオンの基本は**読者が自分で採取する**こと。SRUM は稼働中ロックされるので、
> 自分の Windows のボリュームシャドウコピー（VSS）か、保全済みイメージを読み取り専用で
> マウントして `C:\Windows\System32\sru\SRUDB.dat` を取り出す。ここの公開データは、自分で
> 採れない読者が**本書の出力と突き合わせて検証する**ためのフォールバックである。
> SRUM は数十日ぶん溜まって初めて意味を持つので、作りたてのクリーン環境ではなく、
> しばらく運用した環境から採るとよい。

## ファイル

| ファイル | 内容 |
|---|---|
| `SRUDB.dat` | 検証機（Windows 11・`win11ja114`）から採取した ESE データベース（version 0x620 / page size 4096 / clean shutdown / 約4,480ページ） |

いずれも検証用ラボ機の実データで、実在の第三者の個人情報・資格情報は含まない
（ユーザー `endoaki`・ラボ内 IP・ラボの保全ツールの通信が記録されているのみ）。

## 使い方

```bash
srum_decode SRUDB.dat        # DB ヘッダ（署名・ページサイズ・状態・チェックサム）
srum_decode -p SRUDB.dat     # 全ページの B木マップ
srum_decode -c SRUDB.dat     # カタログ=全テーブル/列の定義（Network Data Usage 等を特定）
srum_decode -m SRUDB.dat     # IdMap=IdIndex -> アプリ名/SID
srum_decode -n SRUDB.dat        # Network Data Usage を CSV（アプリ別。総量行は除外）
srum_decode -n --full SRUDB.dat # 総量(集計)行 #1/#2 も含める

# 持ち出し調査の第一手: 送信バイト数で降順
srum_decode -n SRUDB.dat | tail -n +2 | sort -t, -k4 -nr | head
```

この検証機では、ネットワーク越しの保全（`ewfacquire.exe` 約25.9GB）やメモリ採取
（`DumpIt.exe` 約4.3GB）が送信量の上位に並ぶ。正規の大量転送だが、不正な持ち出しも
同じ見え方で浮かぶ。

SRUM は各スナップショットに**総量(集計)行**を1本書く（`AppId=1`/`UserId=2` の予約値。
`SruDbIdMapTable` の採番は 3 から始まり 1・2 は欠番）。これはその時間帯の通信総量（全アプリ
合計以上）で、`-n` の既定では**除外**（本数のみ表示）、`--full` で `#1`/`#2` として含める。
まず `--full` の総量行で異常な時間帯を特定し、その時間帯のアプリ別行で犯人アプリを名指しする
二段構えに使える。なお TimeStamp はスナップショットの実時刻（分精度・秒00、毎時00分ではない）で **UTC**（出力の `Z`。現地時間は時差を足す。JST=+9h）。

## SHA-256

```
85997bd89d89cad06b6f84f7907c17cec486e827264f0346c44e1762aed80a85  SRUDB.dat
```
