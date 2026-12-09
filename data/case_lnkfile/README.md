# case_lnkfile — LNK(ショートカット)の検証データ（第6部 LNK 章）

書籍『デジタル・フォレンジックの原理』**第6部**の LNK 章ハンズオン用データ。
「**LNK は実行ファイルを指すだけ**」という思い込みを崩し、**LNK 単体でコードが走る**ことを
バイトから確かめるための検体をまとめた。解析に使う自作デコーダ `lnk_decode` は `src/` にある
―― **コードは `src/`、データはこの `data/case_lnkfile/`**。

> [!NOTE]
> ハンズオンの基本は**読者が自分でショートカットを作る**こと（Windows でショートカットを新規作成し、
> リンク先に `cmd.exe /c "…"` を書き、アイコンを PDF に変える）。ここの公開データは、自分で作らない・
> 作れない読者が**本書の出力と突き合わせて検証する**ためのフォールバックである。
> 自作の LNK はドライブシリアルやタイムスタンプが当然ちがうが、構造とデコーダの読みは同じになる。

## ファイル

| ファイル | 内容 |
|---|---|
| `cmd-shortcut.lnk` | **要の検体。** PDF アイコンに偽装した LNK。リンク先＝`cmd.exe`、引数＝`/c "echo %date% %time% > %TEMP%\now.txt"`、実行時の大きさ＝**最小化**。クリックすると cmd がコマンドを実行する（本検体は無害な `echo` で挙動を証明）。実攻撃では引数が PowerShell のダウンロード＆実行になる |
| `notepad-shortcut.lnk` | 比較用の**正常な**ショートカット（`notepad.exe` を指すだけ・引数なし） |
| `cmd-shortcut.lnk.decoded.txt` | `lnk_decode cmd-shortcut.lnk` の期待出力（突き合わせ用） |
| `notepad-shortcut.lnk.decoded.txt` | `lnk_decode notepad-shortcut.lnk` の期待出力 |
| `cmd-shortcut.lnk.properties.png` | エクスプローラーのプロパティ画面。PDF アイコン・`cmd.exe /c …` のリンク先・最小化実行・`type now.txt` による実行証跡が1枚に写っている |

## 使い方

```bash
# 要の検体をデコード（引数フィールドに実行コードが見える）
lnk_decode cmd-shortcut.lnk

# 公開データで検証するなら、期待出力と突き合わせる
lnk_decode cmd-shortcut.lnk | diff - cmd-shortcut.lnk.decoded.txt
```

`[String Data]` の `Arguments` 行がこの検体の核心である。`notepad-shortcut.lnk` では `Arguments: N/A`、
`cmd-shortcut.lnk` では `/c "echo %date% %time% > %TEMP%\now.txt"` となり、**LNK が何を実行するか**が
バイトから読み取れる。

## SHA-256

```
2b92be79ce121d7f216ccb30e9c3453dfbc25671d7f7e576d451b1cc61e0b55f  cmd-shortcut.lnk
13bc61458f243d929ec935019898fc44084579766a1d6705f403597807932f6d  notepad-shortcut.lnk
```

いずれも検証用に作成したものであり、実在の個人情報・資格情報・悪性コードは含まない
（`cmd-shortcut.lnk` の引数は無害な `echo` のみ）。
