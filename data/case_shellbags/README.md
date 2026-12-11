# case_shellbags — ShellBags（NTUSER.DAT / UsrClass.dat）の検証データ（ShellBags 章）

書籍『デジタル・フォレンジックの原理』の ShellBags ハンズオン用データ。
ShellBags は「ユーザーがどのフォルダを・いつ開いたか」を、`NTUSER.DAT` / `UsrClass.dat` の
`…\Shell\BagMRU` 以下に ITEMIDLIST（PIDL）として残す。フォルダやドライブが削除された後も
痕跡が残るのが特徴。解析は自作の二段パイプライン（`src/regf_decode` → `src/sb_decode`）で行う
―― **コードは `src/`、データはこの `data/case_shellbags/`**。

> [!NOTE]
> ハンズオンの基本は**読者が自分で採取する**こと。両ハイブとも稼働中はロックされるので、
> 自分の Windows のボリュームシャドウコピー（VSS）か、保全済みイメージを読み取り専用で
> マウントして取り出す（SRUM 章の採取法と同じ）。ここの公開データは、自分で採れない読者が
> **本書の出力と突き合わせて検証する**ためのフォールバックである。

## ファイル

| ファイル | 元の場所 |
|---|---|
| `NTUSER.DAT` | `C:\Users\endoaki\NTUSER.DAT`（デスクトップ/ネットワークのツリー） |
| `UsrClass.dat` | `C:\Users\endoaki\AppData\Local\Microsoft\Windows\UsrClass.dat`（ドライブ内で開いたフォルダ） |

検証機（Windows 11・`win11ja114`・ユーザー `endoaki`）の実データで、実在の第三者の個人情報は
含まない（ラボ内のネットワーク共有やマウントしたファイルサーバーの閲覧履歴が記録されている）。

## 使い方

```bash
# NTUSER（デスクトップ/ネットワーク）。source 列は BagMRU パスから自動判定
regf_decode -f -p "/ROOT/Software/Microsoft/Windows/Shell/BagMRU" NTUSER.DAT \
  | sb_decode --header

# UsrClass（ドライブ内で開いたフォルダ）。<SID> は実データのもの
SID=S-1-5-21-842971399-2517075446-1932419135-1001_Classes
regf_decode -f -p "/$SID/Local Settings/Software/Microsoft/Windows/Shell/BagMRU" UsrClass.dat \
  | sb_decode
```

`-f`（全バイナリ）は必須（PIDL は 32 バイトを超える）。CSV 列は
`mru_time, modified, accessed, created, mft_ref, source, kind, decoded_path, bagmru_path`
（時刻は ISO8601・UTC、列順は M,A,C で `mft_decode` と同じ）。
`mru_time`＝親を開いてそのフォルダが列挙された時刻（**UTC**・兄弟は同値）、`modified/accessed/created`＝フォルダ自身の時刻。

## SHA-256

```
00a86adf22e36d7c4a298046da440d0ae4ceb47aa42ab18127f98628d70040d1  NTUSER.DAT
42e8371a08d84524b642d0397e5d4d16d9db8f2a0865e9605f99dbc452ba532b  UsrClass.dat
```
