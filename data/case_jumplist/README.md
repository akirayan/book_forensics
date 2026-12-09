# case_jumplist — JumpList(AutomaticDestinations)の検証データ（第6部 JumpList 章）

書籍『デジタル・フォレンジックの原理』**第6部**の JumpList 章ハンズオン用データ。
JumpList が LNK 単体では分からない **「どのアプリで・何回」** を語ること、そして
**エクスプローラー関連の記録を切り分ける**必要があることを確かめる。解析に使う自作デコーダ
`jl_decode` は `src/` にある ―― **コードは `src/`、データはこの `data/case_jumplist/`**。
いずれも検証用ラボ機 `win11ja114` の実データで、実在の第三者の個人情報・資格情報は含まない。

> [!NOTE]
> ハンズオンの基本は**読者が自分で作る**こと。エクスプローラーから、あるテキストを
> **メモ帳で2回**・画像を**ダブルクリックで数枚**開き、`%APPDATA%\Microsoft\Windows\Recent\
> AutomaticDestinations\` を採取して `jl_decode` にかける。ここの公開データは、自分で
> 作らない・作れない読者が**本書の出力と突き合わせて検証する**ためのフォールバックである。
> 自作データは AppID・タイムスタンプが当然ちがうが、構造と読みは同じになる。

## ファイル（AutomaticDestinations ＝ OLE CFB コンテナ、DestList は V6。採取機 `win11ja114`）

| ファイル(AppID) | 中身の性格 | 正体 |
|---|---|---|
| `a61657a5e5dfbdc` | テキストのみ | **メモ帳**（Windows 11）。AUMID `Microsoft.WindowsNotepad_8wekyb3d8bbwe!App` の CRC-64（先頭0省略で15桁） |
| `a52b0784bd667468` | 画像のみ（`ms-photos:…` 含む） | **フォト**。AUMID `Microsoft.Windows.Photos_8wekyb3d8bbwe!App` |
| `5f7b5f1e01b83767` | 画像・テキスト・UNC が**混在** | **エクスプローラー**（ダブルクリックで開いた**ファイル**の横断記録。特定アプリではない） |
| `f01b4d95cf55d32a` | `knownfolder:{GUID}` やUNC**フォルダ** | **エクスプローラー**（開いた**フォルダ**の記録）。AUMID `Microsoft.Windows.Explorer` |
| `5a2098e080cf7ac4` | 空の DestList | 起動後に一度もファイルを開いていないアプリ（空それ自体が情報） |
| `dd7c3b1adb1c168b` | `ms-gamingoverlay://…` | プロトコル（ユーザーファイルばかりではない例） |

**要点**：1つのファイルを開くと、そのアプリのJumpList（メモ帳=`a616`、フォト=`a52b`）だけでなく、
**エクスプローラー関連**（`5f7b`＝ファイル、`f01b`＝フォルダ）にも同じ記録が残る。`5f7b` が画像もテキストも
混在させているのがその証拠で、「別AppID＝別アプリ」と早合点すると取り違える。アプリの識別には
`5f7b`/`f01b` を除いた**アプリ固有のJumpList**を使う（@ukichi (2018) も「5f7b/f01b はエクスプローラー関連
なので、それ以外を見る」と記す）。

## 使い方

```bash
# 同じ .txt が メモ帳(a616) と エクスプローラー(5f7b) の両方に現れる
jl_decode a61657a5e5dfbdc.automaticDestinations-ms
jl_decode 5f7b5f1e01b83767.automaticDestinations-ms   # 画像も混在＝エクスプローラー

# アプリの裏取りは AppID を自分で計算(src/jl_appid)
jl_appid "Microsoft.WindowsNotepad_8wekyb3d8bbwe!App"   # -> a61657a5e5dfbdc
jl_appid "Microsoft.Windows.Photos_8wekyb3d8bbwe!App"   # -> a52b0784bd667468
jl_appid "Microsoft.Windows.Explorer"                   # -> f01b4d95cf55d32a

# 公開データで検証するなら期待出力と突き合わせる
jl_decode a61657a5e5dfbdc.automaticDestinations-ms | diff - a61657a5e5dfbdc.decoded.txt
```

## SHA-256

```
8cd4e96acf2f88f5621a2f94639e7f0f0f6a618207c810c072f43cf63582ccc6  a61657a5e5dfbdc.automaticDestinations-ms
508d494d1f0499ce21a28817d2b8ed5d0ef03e9774b3de7fc50b2718e0de077e  a52b0784bd667468.automaticDestinations-ms
4b256eff51619748592d47a7a68ed840fb85190851197a6c2b0282ddbb4d635c  5f7b5f1e01b83767.automaticDestinations-ms
802fcd092e10e8f9e5d0c16c657db2e44843e6fd6e77d571f63b5f76cbf15102  f01b4d95cf55d32a.automaticDestinations-ms
17b9f8177b95468e5681286f2af053af9519ebb754004d9e4000a30fe15f1d3e  5a2098e080cf7ac4.automaticDestinations-ms
7da125c90a598d60dd409acecaff97fa1fbcde22c23ab3228a50363538ae52a2  dd7c3b1adb1c168b.automaticDestinations-ms
```
