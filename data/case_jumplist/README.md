# case_jumplist — JumpList(AutomaticDestinations)の検証データ（第6部 JumpList 章）

書籍『デジタル・フォレンジックの原理』**第6部**の JumpList 章ハンズオン用データ。
JumpList が LNK 単体では分からない **「どのアプリで・何回」** を語ることを確かめる。
解析に使う自作デコーダ `jl_decode` は `src/` にある ―― **コードは `src/`、データはこの
`data/case_jumplist/`**。いずれも検証用のラボ機（`win11ja114` 他）の実データで、実在の
第三者の個人情報・資格情報は含まない。

> [!NOTE]
> ハンズオンの基本は**読者が自分で作る**こと。Windows で、あるテキストファイルを
> **メモ帳で2回・別のエディタで1回**開き、`%APPDATA%\Microsoft\Windows\Recent\
> AutomaticDestinations\` を採取して `jl_decode` にかける。ここの公開データは、自分で
> 作らない・作れない読者が**本書の出力と突き合わせて検証する**ためのフォールバックである。
> 自作データは AppID・ドライブシリアル・タイムスタンプが当然ちがうが、構造と読みは同じになる。

## ファイル（AutomaticDestinations ＝ OLE CFB コンテナ、DestList は V6）

| ファイル(AppID) | 採取機 | 内容 | 使いどころ |
|---|---|---|---|
| `a61657a5e5dfbdc` | win11ja114 | **メモ帳（Windows 11）** が `Desktop\新規 テキスト ドキュメント.txt`(**2回**) と `Downloads\test file.txt`(1回) | 「どのアプリで・何回」の核。AppID は AUMID `Microsoft.WindowsNotepad_8wekyb3d8bbwe!App` の CRC-64（先頭0省略で15桁） |
| `5f7b5f1e01b83767` | win11ja114 | **別のテキストエディタ** が**同じ** `…\新規 テキスト ドキュメント.txt`(1回) と `test file.txt`(1回) | 同一ファイルを別アプリが開いた＝AppID で識別・AccessCount で頻度 |
| `5a2098e080cf7ac4` | — | **空の DestList**（起動後に一度もファイルを開いていないアプリ） | 「空それ自体が情報」 |
| `f01b4d95cf55d32a` | desktop-oek698c | **エクスプローラー** が Desktop/Downloads/Videos/Music/Pictures/Documents を 5/4/3/3/3/3 回 | `knownfolder:{GUID}` の解決・アクセス頻度（別の採取機） |
| `dd7c3b1adb1c168b` | — | `ms-gamingoverlay://…`（プロトコル） | 「JumpList はユーザーファイルばかりではない」 |

同じ `AutomaticDestinations\` フォルダには、ユーザーが開いたファイル・空のもの・システムの
プロトコルが入り混じる。これが現実の姿である。

## 使い方

```bash
# アプリAとアプリBを並べると、同じファイルを2つのアプリが開いたと分かる
jl_decode 5f7b5f1e01b83767.automaticDestinations-ms
jl_decode a61657a5e5dfbdc.automaticDestinations-ms

# 公開データで検証するなら期待出力と突き合わせる
jl_decode 5f7b5f1e01b83767.automaticDestinations-ms | diff - 5f7b5f1e01b83767.decoded.txt
```

AppID（ファイル名の16進）はアプリのパスから算出される固定値で、同一アプリからは常に同じ値になる。
`5f7b…` と `a616…` という**別々のAppID**に同じファイルが現れることが、「2つの別アプリが開いた」の
動かぬ証拠になる。具体のアプリ名は AppID の既知リスト（例：EricZimmerman/JLECmd の AppIdsList.txt）で引く。

## SHA-256

```
f6eaf42fb67c347da1950bfab29974afd205be234fb17510e5d378b89057e524  5f7b5f1e01b83767.automaticDestinations-ms
807584b1b01544196653dfb6bbffcabab57b604c0e64798c1cf3c624cb201a3d  a61657a5e5dfbdc.automaticDestinations-ms
0cc48391800c69ccfa4a4e41d885dd84a438bb79cc2b2c10b4b5172c382f3e67  5a2098e080cf7ac4.automaticDestinations-ms
332bf2a5eedea790a04424f9168c10ae73170a215829ec0a134153a416fe577e  f01b4d95cf55d32a.automaticDestinations-ms
b43d2129e8e3b4c1b49751d138af4f725da821970a049aaa1bd0f5ee40e99597  dd7c3b1adb1c168b.automaticDestinations-ms
```
