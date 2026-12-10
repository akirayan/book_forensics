# jl_appid — JumpList AppID(CRC-64)計算機

JumpList（`*.automaticDestinations-ms`）のファイル名＝**AppID** を自分で計算して、
「このファイル名はどのアプリか」を**逆引き・検証**するための小さなツール。`jl_decode` の兄弟。

AppID は、アプリの**実行ファイルパス**（システムが自動付与する場合）または
**AppUserModelID（AUMID）**を **CRC-64** した16進である。ツール出力の AppID を鵜呑みにせず、
自分で計算して突き合わせられるようにするのが狙い（`~/src/wheel_reinvention/` の方針＝車輪の再発明）。

## アルゴリズム（reflected CRC-64）

- 多項式 `0x92C64265D32139A4`、初期値 `0xFFFFFFFFFFFFFFFF`、末尾XORなし
- 入力を**大文字化**して **UTF-16LE** 化し、1バイトずつ CRC
- 出力は上位32bit→下位32bit（ビッグエンディアン）の16進。**JumpList のファイル名は先頭の 0 を省く**（15桁になることがある）
- システム自動付与のアプリは、パスを **KNOWNFOLDER GUID** で正規化してから CRC（本ツールは System32 / SysWOW64 / Program Files / Program Files (x86) / Windows を内蔵）
- 明示的 AUMID を持つ（パッケージ版など）アプリは、AUMID 文字列をそのまま CRC

標準の CRC-64 ではない独自構成（Hexacorn の AppID 計算で公開されている多項式）。大文字化は ASCII 前提
（アプリのパス／AUMID は通常 ASCII）。

## ビルド

```bash
make            # gcc -std=gnu11、jl_appid を生成
make install    # ~/bin へ配備(DESTDIR で変更可)
make clean
```

## 使い方

**パス/AUMID → AppID を計算（順方向）:**

```bash
jl_appid "C:\Windows\System32\notepad.exe"
jl_appid "Microsoft.WindowsNotepad_8wekyb3d8bbwe!App"
```

出力は `<AppID(ファイル名形)>  <入力>`。パスを与えると正規化後の文字列も表示する。

**AppID → 既知アプリ名を逆引き（AutomaticDestinations のファイル名から「何のアプリ？」）:**

```bash
jl_appid a61657a5e5dfbdc                         # -> Notepad (Windows 11)
jl_appid f01b4d95cf55d32a.automaticDestinations-ms   # 拡張子付きでも可
jl_appid -f /path/to/appids.csv dd7c3b1adb1c168b # 別の appids.csv を指定
```

引数が16進のAppID（1〜16桁、`.automaticDestinations-ms` 等の拡張子付きも可）なら**逆引き**、
それ以外（パス/AUMID）なら**計算**に自動で切り替わる。逆引きは ①内蔵の主要アプリ表 →
②`appids.csv`（`-f` 指定、カレント、またはバイナリと同じディレクトリ）の順に探す。
`make install` は `appids.csv` もバイナリ横に配備するので、`~/bin` からでも全量を引ける。

## 検証済みテストベクタ

```
C:\Windows\System32\notepad.exe             -> 9b9cdc69c1c24e2b  (notepad x64)
{D65231B0-...}\notepad.exe                  -> 918e0ecb43d17e23  (notepad 32bit)
Microsoft.WindowsNotepad_8wekyb3d8bbwe!App  -> a61657a5e5dfbdc   (Windows 11 メモ帳)
```

本書の検証データ `data/case_jumplist` の `a61657a5e5dfbdc` が、Windows 11 のメモ帳だと
これで確かめられる。

## 同梱の AppID 一覧（appids.csv）

`appids.csv` は、検証機（Windows 11・`win11ja114`）の `Get-StartApps` が返すアプリ一覧の
各 AppUserModelID／パスを本ツールで CRC-64 した **AppID → アプリ名** の対応表である
（列：`appid,app_name,source`）。JLECmd の `AppIdsList.txt` に相当する逆引き用の素材で、
JumpList のファイル名から `grep` で引ける。

```bash
grep '^a61657a5e5dfbdc' appids.csv   # -> a61657a5e5dfbdc,メモ帳,Microsoft.WindowsNotepad_...!App
```

本書で実データから特定した `a52b…`（フォト）・`f01b…`（エクスプローラー＝フォルダ）・
`1b4d…`（explorer.exe）・`5f7b…`（エクスプローラー＝開いたファイル。これは計算で求まらない
内部 AppID）も収録してある。別の端末で引きたいときは、その端末の `Get-StartApps` の出力を
同じ要領で `jl_appid` に通せば、自分の一覧を作れる（本リストはあくまで一例）。

