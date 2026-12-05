# case_logon — ログオンの痕跡（コンソール / RDP / SMB / SSH / セッション ＋ SYSTEM 横展開）ログサンプル

書籍『デジタル・フォレンジックの原理』第6部「ログオンの痕跡」のハンズオン用に用意した、**Windows 11（日本語）での各種ログオンを観察したときのログ**です。すべて検証用 VM（`WIN11JA114`）から採取したもので、実在の個人情報・資格情報は含まれていません。

このフォルダは複数の観点をまとめている。A〜F は**受け手側**のログオン（第6部）、G は**三ホストを貫く送信元 4648 / 7045**（第7部）、H は**監査ポリシー**（`SECURITY` ハイブの `PolAdtEv`、第5部）。

- **コンソールログオン**（`Security_console.evtx`）——物理/ローカルの対話ログオン。
- **RDP ログオン**（`Security_rdp_*.evtx`）——3 クライアント（Windows `mstsc` / macOS / Linux `xfreerdp`）からの RDP と、乗っ取り検証。
- **ネットワークログオン / SMB**（`Security_smb_normal.evtx`）——共有アクセス（Type=3）と、File Share 監査でしか残らない `5140`/`5145`。
- **SSH ログイン**（`Security_ssh_normal.evtx` ＋ `OpenSSH_Operational.evtx`）——Security が接続元を記録せず、sshd 専用ログにしか残らない。2 ログのクロスソース。
- **異常に見えるログ**（`Security_tunnel_case1.evtx` / `Security_tunnel_case2.evtx` / `Security_takeover3.evtx`）——踏み台経由 RDP の「名前と IP の食い違い」、**ループバック（`127.0.0.1`）からの RDP**（netsh portproxy ＋ PortProxy レジストリ）、乗っ取り／ロック解除で LogonType が揺れる様子。
- **セッションそのもの**（`RCM.evtx` / `LSM.evtx`）——Security の監査設定とは独立に残る TerminalServices のセッションログ。
- **SYSTEM として横へ（送信元 `4648` / `7045`）**（`*_outbound.evtx` / `samba_kali081_caseB.log`）——en121→ja114(SYSTEM)→kali081 の三ホスト連鎖。送信元の `4648`・サービス導入 `7045`・受け手 samba ログを突き合わせる（第7部）。
- **監査ポリシー（`SECURITY` ハイブ）**（`SECURITY`）——これらの Security ログに「何が記録されるか」を決める `PolAdtEv`。`reg_poladtev` で復号し、takeover2/3 の監査 on/off の裏取りに使う（第5部）。

## ファイル

| ファイル | 内容 |
|---|---|
| `Security_console.evtx` | コンソールログオン観察（`1102` クリア→失敗→成功→`testuser` 作成）。clean、304 件 |
| `Security_rdp_normal.evtx` | Windows（`mstsc`）と macOS からの RDP。clean、198 件 |
| `Security_rdp_linux.evtx` | Kali Linux の `xfreerdp` からの RDP。clean、80 件 |
| `Security_rdp_takeover2.evtx` | 乗っ取り検証（コンソール→ロック/解除→RDP 乗っ取り→取り戻し）。**前半は監査オフ、後半は「Other Logon/Logoff Events」監査オンで同じ操作を再現**。clean、343 件 |
| `Security_smb_normal.evtx` | SMB 共有アクセス（Type=3）。Windows `net use`（EN121）/ Linux `smbclient`（kali081）＋失敗。**File Share 監査追加で `5140`/`5145`（`secret.txt` 読取）も収録**。clean、135 件 |
| `Security_ssh_normal.evtx` | SSH ログイン（Windows OpenSSH）。3 クライアント＋localhost のパスワード/公開鍵成功＋失敗。本命セッションは Type=8（パスワード）/ Type=3（公開鍵）。clean、251 件 |
| `OpenSSH_Operational.evtx` | sshd 専用ログ（Event `4`）。接続元 IP・認証方式・公開鍵指紋を収録。**クリアしておらず 2026-01-12〜11-30 の約10か月**（旧ホスト名 `DESKTOP-OEK698C` の記録も残る）。clean、134 件 |
| `Security_tunnel_case1.evtx` | **踏み台経由 RDP**（`win11en121`→`kali081`→`win11ja114`）。Type=3 の `WorkstationName=WIN11EN121` なのに `IpAddress=172.16.28.81`（kali）の**食い違い**。console 在/不在で Type=7/Type=10 の 2 回。clean、247 件 |
| `Security_tunnel_case2.evtx` | **ループバック RDP**（`win11en121`→`win11ja114:13389`→netsh portproxy→`127.0.0.1:3389`）。Type=10／Type=3 とも **`IpAddress=127.0.0.1`**（Type=3 の `WorkstationName` は `WIN11EN121` のまま）。直接 RDP（`172.16.28.121`）の対照も収録。clean、179 件 |
| `portproxy_case2.reg` | case2 の **PortProxy レジストリ**export（`HKLM\SYSTEM\…\Services\PortProxy\v4tov4\tcp` = `0.0.0.0/13389 → 127.0.0.1/3389`）。ディスクイメージだけで中継の存在を立証できる証拠 |
| `Security_takeover3.evtx` | **乗っ取り／ロック解除**。console↔RDP(en121/kali) を 5 遷移＋画面ロック/アンロック 2 回。`Type=2` は新規/アンロック/取り戻しで同じ姿、RDP は Type=7/Type=10。決め手は `4800`/`4801`・`4778`/`4779`。clean、508 件 |
| `RCM.evtx` | TerminalServices-RemoteConnectionManager の Operational ログ（RDP 認証成功 `1149` ×11）。原名 `Microsoft-Windows-TerminalServices-RemoteConnectionManager%4Operational.evtx` |
| `LSM.evtx` | TerminalServices-LocalSessionManager の Operational ログ（`21/22/23/24/25/40`）。**2026-01-12〜11-27 の約10か月**・console/RDP 両方。原名 `Microsoft-Windows-TerminalServices-LocalSessionManager%4Operational.evtx` |
| `RCM_dec1.evtx` / `LSM_dec1.evtx` | 上記 RCM/LSM の**後日エクスポート**（2026-01-12〜**12-01**）。**異常編の case1（踏み台）・case2（ループバック）を含む**ので、`dfir_session_timeline.sh` でこれらを RCM/LSM 側から再構成できる（loopback は LSM で `127.0.0.1`、本物の console は「ローカル」）。clean、RCM 104／LSM 546 件 |
| `Security_en121_outbound.evtx` | **送信元（en121）の Security**（第7部）。操作者が `net use`/`sc`/`schtasks` で ja114 へ資格情報を明示提示した**送信元 `4648`**（×10）。`4624`/`4672` ペア、`1102`。clean、15 件 |
| `Security_ja114_outbound.evtx` | **中継（ja114）の Security**（第7部）。en121 からの着信 `4624`(×14) と、**SYSTEM サービスが kali へ `net use` した★送信元 `4648`**（`07:46:56.569`・**Subject 空＝`S-1-0-0`**）。`4625`×3（誤パス）、`4798`。clean、47 件 |
| `System_ja114_outbound.evtx` | **中継（ja114）の System**（第7部）。サービス導入 **`7045`**（`casebsvc`・binPath に資格情報が**平文**・`Security UserID`＝導入者 SID `…-1001`）＋ `7000`/`7009`（起動失敗/タイムアウト）。clean、7 件 |
| `TaskSched_ja114_outbound.evtx` | **中継（ja114）の TaskScheduler/Operational**（第7部）。`schtasks` のタスク登録・実行・削除に伴う一連（`100/102/129/200/201` ほか）。**このログは既定で無効**＝有効化しない限り着信側にほぼ痕跡が残らないことの実例。154 件 |
| `samba_kali081_caseB.log` | **受け手（kali081）の samba 認証ログ**（1 行・第7部）。ja114 の★`4648` と**4ms 差で一致**する `NT_STATUS_OK`（`[KALI081]\endoaki`・`remote host 172.16.28.114`・`07:46:56.565 UTC`）。三ホスト連鎖の着地点 |
| `SECURITY` | **監査ポリシーハイブ**（第5部）。`reg save HKLM\SECURITY` で保全した `SECURITY` ハイブ（原名のまま）。`Policy\PolAdtEv`（`REG_NONE`・152 バイト・9 カテゴリ）にこの端末の実効監査設定が刻まれている。`reg_poladtev` で復号する。Accounts 配下の SID はすべて組込み（唯一の機種固有は RID 501＝ビルトイン Administrator）＝個人ユーザー名は含まない |

Security 系は `wevtutil epl`（エクスポート）で取り出しているため、ヘッダは正規化されており `flags=0x00(clean)` です。

## 完全性の検証

| 対象 | SHA-256 |
|---|---|
| `Security_console.evtx` | `9e8032215ac659f711ff1edfe82eaa9f438f8ce523289cb850b281adcd66be67` |
| `Security_rdp_normal.evtx` | `f24601b77ee66a06006170162ff6f2034908c7f6eed0cc9060252132c1953756` |
| `Security_rdp_linux.evtx` | `9d4936755c6f120ffe4f54f749a477a83fbc6ba4a3b4583fcd154006ec4b5398` |
| `Security_rdp_takeover2.evtx` | `37d6eb549907cf6f963e7ba53d3baa472a3b64a07d83b5f8c43aa117db275b54` |
| `Security_smb_normal.evtx` | `7ddb4be07674fe90f7c0dbd4739bd2d1b863110db5bc2c833f91bcbcaab5a544` |
| `Security_ssh_normal.evtx` | `721d1a801e4728b73fb3d1b506a765d5e2acce63c560e4006ce4c04522c197af` |
| `OpenSSH_Operational.evtx` | `9c295c87d3aaa126e2d19de99ed9b5c25ef36a2e3eecf221b5058b9502ff1a04` |
| `Security_tunnel_case1.evtx` | `23759e3ecf3f552dc01bd600e57e32c04f3fe644dd9f7e1e56e464d26100c78f` |
| `Security_tunnel_case2.evtx` | `c00090105b450a78b73eb5c24943291d7c0fb0207372713cd6038acfd1555fe4` |
| `portproxy_case2.reg` | `d9888709b87bb1ba419d02d14a5b5e421aefd196397c75fcff6f584161c739ff` |
| `Security_takeover3.evtx` | `3784fab009591d1da86db105971b1c40ea63e20e2f01c5789c5cfd2ebf414dd4` |
| `RCM.evtx` | `2b876ca7c995bad8ce455a9436d08a432f8c6fa956256e83576d9db77fc9cb1f` |
| `LSM.evtx` | `d4c0beb7d0b33f0accbda4b94bca69a79bbfbad0faa51f82ef2bcfd6b2635a17` |
| `RCM_dec1.evtx` | `35cec6e06d2684b416be978c562527c4ea3acb5f012ae63e2affe3a8bb0d7606` |
| `LSM_dec1.evtx` | `de8dff59ddf38d11eae614035c9bf1f3371fab7ab82251a3077a78ddfefffe3c` |
| `Security_en121_outbound.evtx` | `5eb83c9b8fc4cbee59b5843ec6ea0f50258908ef0e2ef3ce44398f903f991f7c` |
| `Security_ja114_outbound.evtx` | `efec3dcc320c2387f5cec8815ef3e7b7c07d60771be173dab4d009ee4c2e370e` |
| `System_ja114_outbound.evtx` | `b93a31af824d2e40f8c9de3085ca6b6dfb927adcf15cfa913797d7215a14f735` |
| `TaskSched_ja114_outbound.evtx` | `f17987ac523ec34f67ebefad7bce69882dd0dedb9bf7c54f8e5e198f6faa21d6` |
| `samba_kali081_caseB.log` | `9d9d292917f9e6a04d5572707cf98e808580baba35b1fd3d3635908b642528ee` |
| `SECURITY` | `4d11ccc57326dbc8208281b959bdc8da561fc7cdcf2902b51ca5170b87b9493b` |

```bash
shasum -a 256 Security_console.evtx Security_rdp_normal.evtx Security_rdp_linux.evtx \
              Security_rdp_takeover2.evtx Security_smb_normal.evtx \
              Security_ssh_normal.evtx OpenSSH_Operational.evtx \
              Security_tunnel_case1.evtx Security_tunnel_case2.evtx portproxy_case2.reg \
              Security_takeover3.evtx RCM.evtx LSM.evtx RCM_dec1.evtx LSM_dec1.evtx \
              Security_en121_outbound.evtx Security_ja114_outbound.evtx \
              System_ja114_outbound.evtx TaskSched_ja114_outbound.evtx samba_kali081_caseB.log \
              SECURITY
```

---

## A. コンソールログオン（`Security_console.evtx`）

Security ログをクリア（`1102`）してから、わざとログオンを失敗させ、正しくログオン・ログオフし、標準ユーザー `testuser` を作成する——という一連を記録したもの（ログオン失敗の素材に使った `root` / `admin` / `kanri` は実在しないアカウント。パスワードは Security ログに残らない）。

| Event ID | 意味 | このサンプルでの内容 |
|---|---|---|
| `1102` | ログのクリア | 先頭。観察を楽にするため最初にクリアした記録 |
| `4625` | ログオン失敗 | パスワード違い ×3（SubStatus `0xC000006A`）／ユーザー名違い ×3（`runas` 由来、`0xC0000064`） |
| `4624` | ログオン成功 | コンソール（LogonType 2）。UAC により標準／昇格の 2 トークンがペアで記録される |
| `4672` | 特別な権限の割り当て | 昇格トークン側のログオンにのみ付く（標準ユーザー `testuser` には付かない） |
| `4647` | 利用者によるサインアウト | 本人が明示的にログオフした記録 |
| `4634` | ログオフ | セッション破棄（付随アカウント・切断を含む） |
| `4720` / `4732` | アカウント作成／グループ追加 | `testuser` を作成し `Users` グループへ追加（標準ユーザー） |

---

## B. RDP ログオン（`Security_rdp_*.evtx`）

検証用 Windows 11 VM（`WIN11JA114`、172.16.28.114）へ、**3 つの異なるクライアント**から RDP 接続したもの。各セッションは切断ではなく**サインアウト**で閉じ、毎回まっさらな新規セッションとして記録している。

- `WIN11EN121`（172.16.28.121、Windows `mstsc`）
- macOS の RDP クライアント（172.16.28.1）
- Kali Linux（172.16.28.81、`kali081`）の `xfreerdp`（FreeRDP） ※`Security_rdp_linux.evtx`

### 読みどころ——Type=3 と Type=10

RDP の 4624 には **2 種類の LogonType** が現れる。時刻は UTC。

| 時刻(UTC) | Type | WorkstationName | IpAddress | 意味 |
|---|---|---|---|---|
| 08:01:47 / :49 | **3** | `WIN11EN121`（大文字） | 172.16.28.121 | en121（`mstsc`）の NLA 認証。**2 件**（クライアント実装） |
| 08:01:51 | **10** ×2 | `WIN11JA114` | 172.16.28.121 | RDP 対話セッション（UAC ペア。WS は接続先＝自分） |
| 08:08:12 | **3** | `-`（空） | 172.16.28.1 | macOS の NLA 認証。**1 件**・WS は空 |
| 08:08:13 | **10** ×2 | `WIN11JA114` | 172.16.28.1 | RDP 対話セッション（UAC ペア） |
| 03:04:45 | **3** | `kali081`（小文字） | 172.16.28.81 | `xfreerdp` の NLA 認証（`Security_rdp_linux.evtx`）。**1 件** |
| 03:04:46 | **10** ×2 | `WIN11JA114` | 172.16.28.81 | RDP 対話セッション（UAC ペア） |

- **Type=10 の `WorkstationName` は接続先自身（`WIN11JA114`）で固定**——接続元の手がかりにならない（罠）。
- **接続元を確実に指すのは `IpAddress`**。`WorkstationName` は Type=3 にクライアント次第で入る（Windows=実ホスト名大文字／Linux=実ホスト名小文字／macOS=空）。しかも `/client-hostname:` で**詐称可能**なので鵜呑みにしない。
- **UAC の標準／昇格ペアになるのは Type=10 のみ**（`TargetLinkedLogonId` で相互参照）。Type=3（NLA）はペアではない。
- 本人のサインアウト `4647` は Type=10 の標準トークン側に出る。
- 古い `rdesktop` は NLA（CredSSP）非対応で接続できず痕跡自体が残らない。NLA を話せる `xfreerdp` は上記のログを残す。

### `Security_rdp_takeover2.evtx`——通説の訂正＋監査の before/after

「ロック解除や既存セッションへの RDP 再接続は `Type=7`（Unlock）になる」という通説を実データで検証したもの。現在の Windows 11 では**そうならなかった**。**前半（04:xx、監査オフ）**と**後半（05:xx、監査オン）**が 1 本に入っている。

前半（監査オフ）：

| 時刻(UTC) | 操作 | 記録された 4624 |
|---|---|---|
| 04:20:53 | コンソールログイン | **Type=2** ×2 |
| 04:30:18 | ロック→**アンロック** | **Type=2** ×2（Type=7 ではない） |
| 04:33:38 | `kali081` から RDP で乗っ取り | **Type=3 ＋ Type=10 ×2**（通常の RDP と同じ） |
| 04:35:25 | コンソールへ取り戻し | **Type=2** ×2 |

- **Type=7 は 1 件も出ない**。`4778`/`4779`・`4800`/`4801` も出ていないが、これは監査サブカテゴリ **「その他のログオン/ログオフ イベント（Other Logon/Logoff Events）」が未有効**だったため（存在しないのではない）。
- 「乗っ取り」は特別なイベント ID ではなく、**ログオフを挟まず Type=2 と Type=3/10 が交互に積み上がる時系列**（＋デスクトップの継続）として現れる。

後半（監査オンで同じ操作を再現）：

| 時刻(UTC) | 記録 |
|---|---|
| 05:11:17 / 05:12:07 | `4800`（ロック）/ `4801`（アンロック） LogonId=`0x16156b4` |
| 05:14:14 | `4779` 切断 `Session=Console` LogonId=`0x16156b4` |
| 05:14:15 | `4778` 再接続 `Session=RDP-Tcp#0` **Client=`kali081`/`172.16.28.81`** LogonId=`0x16156b4` |
| 05:15:21 / :22 | `4779`（RDP-Tcp#0 切断）→ `4778`（Console 再接続） |

- **同一 `LogonId 0x16156b4`（＝セッション ID 5）が Console↔RDP-Tcp#0 を渡り歩く**＝乗っ取りの明示。`4778` が攻撃側の `ClientName`/`ClientAddress` を名指しする。
- それでも **`Type=7` は 0 件**（アンロックは `4801`＋`Type=2`）。増えたのは `4778/4779/4800/4801` であって通説の `Type=7` ではない。
- `auditpol` 変更自体が `4719`（監査ポリシー変更）として残る。
- 教訓：痕跡が「無い」と結論する前に、そのイベントが監査対象だったか（`auditpol /get /category:*`）を確かめる。

---

## C. RCM / LSM——Security.evtx の外側からセッションを見る

`RCM.evtx` / `LSM.evtx` は、`Security.evtx` の**監査設定とは独立**して RDP・セッションの痕跡を残す 2 本の Operational ログ。`4624` が 1 件も無くても、ここにセッションの流れが残る。

- `RCM.evtx`（RemoteConnectionManager）＝ **RDP 認証成功 `1149`**（`ユーザー名｜接続元 IP`）。RDP 経路の起点。
- `LSM.evtx`（LocalSessionManager）＝ セッションの開始/終了。`21`(ログオン)/`22`(シェル開始)/`23`(ログオフ)/`24`(切断)/`25`(再接続)/`40`(完全終了)。ペイロードは `ユーザー名｜セッションID｜接続元(IP または「ローカル」)`。

この 2 本は `WIN11JA114` のフルイメージから採取し、`2026-01-12` から `2026-11-27` までの**約10か月**ぶんが残っている。RDP ログオンは 5 件、**コンソール（ローカル）ログオンは 26 件**。だから次の 2 点を同じデータで確かめられる。

1. **RDP のセッション再構成**——`1149`(RCM) → `21`→`22`→`23`→`40`(LSM) を 1 本に束ねる。本書の `dfir_session_timeline.sh` がこれを自動化する。
2. **Security.evtx の外側**——`Security_*.evtx` は数十分〜数時間ぶんだが、LSM には**10か月前（1月）のコンソールログオン**まで残る。しかも LSM はログオン当時のホスト名を保持するので、この端末が `DESKTOP-2KOGNIP`（初期セットアップ）→ `DESKTOP-OEK698C` → `WIN11JA114` と改名されてきた**来歴**まで読める。

> ファイル名は短く `RCM.evtx` / `LSM.evtx` にしているが、**実端末での原名**は
> `Microsoft-Windows-TerminalServices-RemoteConnectionManager%4Operational.evtx` /
> `Microsoft-Windows-TerminalServices-LocalSessionManager%4Operational.evtx`
> であり、`%SystemRoot%\System32\winevt\Logs\` に置かれている。

---

## D. SMB ネットワークログオン（`Security_smb_normal.evtx`）

共有ホスト `WIN11JA114` に `C:\share`（共有名 `labshare`、`secret.txt` を同梱）を置き、2 クライアントからアクセスした。**「ファイルの共有」「詳細なファイル共有」監査を追加有効化**（`{0CCE9224}` / `{0CCE9244}`）している点が肝。

- `WIN11EN121`（172.16.28.121、Windows `net use`）
- `kali081`（172.16.28.81、Linux `smbclient`）

| Event ID | 意味 | このサンプルでの内容 |
|---|---|---|
| `4624` | ログオン成功 | **Type=3**（ネットワーク）。`NtLmSsp`/`NTLM V2`、対話セッション無し・UAC ペア無し（`linked_id=0x0`） |
| `4625` | ログオン失敗 | `testuser` 誤パス ×4（`0xC000006A`）、`endoaki` 誤パス、`admin` 不在（`0xC0000064`） |
| `5140` | 共有へのアクセス | `\\*\labshare`（→`c:\share`）・`IPC$` へ、接続元 IP 付き |
| `5145` | 詳細なファイル共有 | **`RelativeTargetName=secret.txt`** の読取（`AccessMask=0x120089`）。一覧（`dir`）はルート＋`%%4416 %%4423` |

- **WorkstationName はクライアント次第**——Windows `net use`＝`WIN11EN121`、Linux `smbclient`＝`KALI081`（ともに大文字）。確実な接続元は `IpAddress`。
- **「誰が入ったか」（`4624`）と「何に触れたか」（`5140`/`5145`）は別の監査**。File Share 監査を足さないと後者は 1 件も残らない。

## E. SSH ログイン（`Security_ssh_normal.evtx` ＋ `OpenSSH_Operational.evtx`）

`WIN11JA114` の OpenSSH Server へ、3 クライアント＋localhost からパスワード/公開鍵でログインした。**Security と sshd 専用ログ（OpenSSH/Operational）の 2 本**を合わせて読む。

| Event | ログ | 役割 |
|---|---|---|
| `4624`/`4625`（`sshd-session.exe`） | Security | ユーザー・LogonType・時刻。**接続元 IP は空（`-`）・WS は自分（`WIN11JA114`）** |
| Event `4` | OpenSSH/Operational | `Accepted/Failed password`・`Accepted publickey … RSA SHA256:…`・接続元 IP・切断 |

- **1 回の SSH ログイン＝複数の `4624`**：`sshd_NNNNN`（仮想アカウント）の **Type=5**、使い捨ての **Type=3**（MSV1\_0、直後に `4634`）、そして本命セッション。
- **本命の LogonType が認証方式を映す**——パスワード＝**Type=8**（NetworkCleartext）、公開鍵＝**Type=3**（MSV1\_0・持続）。
- **接続元 IP・認証方式・公開鍵指紋は Security に無く OpenSSH/Operational にしかない**。両ログを時刻で突き合わせて 1 セッションが完成する（例：Security の本命 Type=8 `08:39:22` ↔ OpenSSH `Accepted password … from 172.16.28.1`）。
- `OpenSSH_Operational.evtx` はクリアしていないので、**2026-01-12 のパスワードログイン**（旧ホスト名 `DESKTOP-OEK698C` 時代）まで遡れる——Security をクリアしても sshd 自身のログは連動して消えない。

---

## F. 異常に見えるログ（`Security_tunnel_case1.evtx` / `Security_tunnel_case2.evtx` / `Security_takeover3.evtx`）

### 踏み台経由の RDP（`Security_tunnel_case1.evtx`）

実クライアント `win11en121` → 踏み台 `kali081`（`ssh -g -L 12345:172.16.28.114:3389`）→ ターゲット `win11ja114:3389`。ターゲットの 4624 には**名前と IP の食い違い**が残る。

| フィールド | 値 | 指す機器 |
|---|---|---|
| `WorkstationName`（Type=3） | `WIN11EN121` | 実クライアント（`mstsc` が名乗る） |
| `IpAddress` | `172.16.28.81` | 踏み台 `kali081`（TCP の送信元） |

- 実クライアント `win11en121` の本当の IP（`172.16.28.121`）は、ターゲットのログには**一度も現れない**（踏み台の netstat にのみ）。
- console 在/不在で 2 回採取——在なら既存セッションへ再接続して **Type=7**、ログオフ後なら新規で **Type=10**。経路の痕跡（名前/IP 不一致）は両方に出る。

### ループバックからの RDP（`Security_tunnel_case2.evtx` ＋ `portproxy_case2.reg`）

実クライアント `win11en121` → `win11ja114:13389` → **netsh portproxy**（`0.0.0.0/13389 → 127.0.0.1/3389`）→ `win11ja114` 自身の `127.0.0.1:3389`。最後に 3389 へ繋ぐのが portproxy＝自分自身なので、RDP の送信元が `127.0.0.1` になる。

| | ループバック経由（13389） | 直接（3389・対照） |
|---|---|---|
| `IpAddress`（Type=10／Type=3） | **`127.0.0.1`** | `172.16.28.121` |
| `WorkstationName`（Type=3） | `WIN11EN121`（遠隔 Windows 名のまま） | `WIN11EN121` |

- **`127.0.0.1` からの RDP は物理的にありえない**＝「この端末の中から出口が作られた」印。`IpAddress` はトンネルの出口であって物理的な接続元ではない。
- Type=3 NLA は **`WorkstationName=WIN11EN121`（遠隔）＋ `IpAddress=127.0.0.1`（自分）** の極端な食い違い。
- **決め手はレジストリ**：`portproxy_case2.reg`（`HKLM\SYSTEM\…\Services\PortProxy\v4tov4\tcp` = `0.0.0.0/13389 → 127.0.0.1/3389`）。`SYSTEM` ハイブに永続化されるので、**ディスクイメージだけで中継の存在を立証できる**。
- SSH ログイン痕は出ない（portproxy は Windows ネイティブでログオンを伴わない）。実案件は Chisel（outbound HTTPS・サービス常駐）だったが、ループバック RDP という核は同じ。

### 乗っ取り／ロック解除（`Security_takeover3.evtx`）

console↔RDP(`win11en121`/`kali081`) の間で入口を 5 回入れ替え、最後に画面ロック/アンロックを 2 回。LogonType だけでは操作を確定できないことを示すサンプル。

- **`Type=2`** は、新規コンソールログオン・アンロック・別入口からの取り戻しの **3 つが同じ姿**（`127.0.0.1`・UAC ペア）。
- **RDP 乗っ取り**は `Type=7`（既存へ再接続）にも `Type=10`（新規）にもなる。
- 確定させるのは `4800`/`4801`（ロック/解除）と `4778`/`4779`（セッション移動とクライアント名）。1 本のセッション（`TargetLogonId=0x5cc5cad`）が Console↔RDP-Tcp#N を渡り歩く。
- ※ `4778`/`4779`/`4800`/`4801` は監査サブカテゴリ「その他のログオン/ログオフ イベント」を有効化して初めて残る（このサンプルは有効）。

---

## G. SYSTEM として横へ ── 送信元 `4648` と `7045`（第7部）

第7部「攻撃の痕跡」の横展開（lateral movement）章の実データ。A〜F が**受け手側**のログオンだったのに対し、ここは **en121→ja114→kali081 の三ホストを貫く一本の線**を、各ホストのログを突き合わせて再構成する。

舞台：操作者（`endoaki`）が送信元 `WIN11EN121` から中継 `WIN11JA114`（SYSTEM）を経て、受け手 `kali081` の SMB 共有へ到達する。中継での実行手段は **`sc`（サービス作成＝LocalSystem 権限で任意コード）**。

| ホスト | ログ | 決め手 |
|---|---|---|
| en121（送信元） | `Security_en121_outbound.evtx` | 操作者の**送信元 `4648`**（明示資格情報でのログオン）。「誰が仕掛けたか」はここに名前付きで残る |
| ja114（中継） | `System_ja114_outbound.evtx` | **`7045`**＝`casebsvc` 導入。binPath に `net use … /user:kali081\endoaki <PASSWORD>` が**平文**で残り、`<System><Security UserID>` が導入者 SID（`…-1001`＝人間のアカウント） |
| ja114（中継） | `Security_ja114_outbound.evtx` | SYSTEM サービスが kali へ出す**★送信元 `4648`**（`07:46:56.569`）。ただし `Subject` は**空（`S-1-0-0`）**・ProcessID `0x4`＝「誰が」は分からない。帰属は上の `7045` 導入者 SID で補う |
| kali081（受け手） | `samba_kali081_caseB.log` | samba の `NT_STATUS_OK`。ja114 の★`4648`（`07:46:56.569`）と **4ms 差（`07:46:56.565`）で一致**＝同一イベントの送信側／受信側 |

読みどころ：

- **送信元 `4648` と SYSTEM 文脈の罠**——同じ `4648` でも、操作者本人が打てば `Subject` に名前が入る（en121）。だが SYSTEM サービス経由だと `Subject` が空になる（ja114 の★）。**空の 4648 を見たら、同時刻帯の `7045` 導入者 SID を探す**のが帰属の定石。
- **`7045` の binPath は資格情報の平文リーク**——サービス定義はパスワードを平文で保持する。侵害後の資格情報回収点であり、防御側の検知点でもある。
- **三つの既定の壁**——`net use`（SMB 445・既定開）／ `sc`（UAC トークンフィルタ LATFP・既定で遠隔制限）／ `schtasks`（ファイアウォール RPC グループ・既定無効）。攻撃者がこれらを**こじ開けた操作そのものが痕跡**になる。`TaskSched_ja114_outbound.evtx` は、その壁（既定無効の Operational ログ）を有効化しない限り着信側にほぼ何も残らないことの実例。
- **点→線→面**——各 dfir ツールは先頭列を ISO-8601 UTC で揃えるので、`cat *.csv | sort` でホスト跨ぎ・痕跡跨ぎの統一タイムラインになる。`7045` の整理には本書の `dfir_service_added.sh`（`../../src/dfir_tools/`）を使う。

詳細は本書第7部の横展開章を参照。

---

## H. 監査ポリシー（`SECURITY` ハイブの `PolAdtEv`）── 第5部

A〜F の Security ログに「何が記録され、何が記録されないか」を決めているのが、この端末の
監査ポリシーである。実効値は `SECURITY\Policy\PolAdtEv`（`REG_NONE`）にバイナリで刻まれ、
電源を落としたディスクでも `auditpol` を使わずにここから読める。1 層目 `regf_decode` で
値を取り出し、2 層目 `reg_poladtev` で解く（既定は英語表記、`--ja` で日本語）。

```text
$ regf_decode -f -p "/ROOT/Policy/PolAdtEv" SECURITY | reg_poladtev --ja
  header : ver=0x0100  categories=9  count-offset=0x86
■ ログオン/ログオフ  (Logon/Logoff) ...   12
    [ 0] ログオン                             成功および失敗
    [ 7] その他のログオン/ログオフ イベント 成功および失敗
■ 詳細追跡  (Detailed Tracking) ...   6
    [ 0] プロセス作成                       監査なし
```

この端末では **「ログオン」「その他のログオン/ログオフ イベント」が成功および失敗で監査オン**
——だから `takeover2` 後半や `takeover3` で `4778`/`4779`/`4800`/`4801`（セッション移動・
ロック/解除）が残る。逆に `takeover2` 前半はこの監査がオフで、同じ操作でも痕跡が出なかった。
一方 **「プロセス作成」は監査なし**なので、この端末の Security ログに `4688` は期待できない。
監査ポリシーを先に読むと、EVTX の「無い」が「元から録っていない」のか「消された」のかを
切り分けられる——第5部「監査ポリシー — 何が記録されるか」の実データである。

---

## 読み解きの入口（Linux / macOS）

書籍で自作した `evtx_decode` での例。EventViewer の「イベント ID でフィルタ」は `-e`、「詳細タブの XML 表示」は `-x` に対応する。`evtx_decode` は `../../src/evtx_decode/`、`e2c.sh`／`dfir_session_list.sh`／`dfir_session_timeline.sh`／`dfir_service_added.sh` は `../../src/dfir_tools/` にある。

```bash
# 概要（ヘッダ・レコード一覧）
evtx_decode Security_console.evtx

# ログオン失敗だけを XML で（SubStatus の対比を確認）
evtx_decode -x -e 4625 Security_console.evtx

# endoaki の 4624 を Type / WorkstationName / IP で一覧（RDP）
evtx_decode -c -e 4624 Security_rdp_normal.evtx | \
  awk -F',' '{split($10,f,"|"); if(f[6]=="endoaki") \
    printf "%s  Type=%-2s  WS=%-12s IP=%s\n", \
    substr($3,12,8), f[9], (f[12]==""?"-":f[12]), f[19]}'

# RCM/LSM を CSV 化してセッションを再構成（本書のツール）
e2c.sh RCM.evtx LSM.evtx                         # それぞれ .csv を生成
dfir_session_timeline.sh RCM.evtx.csv LSM.evtx.csv

# Security からログオン一覧（表）を作る
e2c.sh -s Security_console.evtx | dfir_session_list.sh

# SMB：どのファイルに触れたか（5145 の RelativeTargetName）
evtx_decode -c -e 5145 Security_smb_normal.evtx | \
  awk -F',' '{split($10,f,"|"); \
    printf "%s  IP=%-13s file=%s\n", substr($3,12,8), f[6], f[8]}'

# SSH：接続元 IP・認証方式は OpenSSH 側にしかない（Security は空）
evtx_decode -c OpenSSH_Operational.evtx | \
  awk -F',' '$10 ~ /Accepted/ {m=$10; sub(/.*Accepted /,"",m); sub(/ port.*/,"",m); \
    print substr($3,12,8)"  "m}'

# 7045（サービス導入）を名前付き列で整理（第7部）。binPath 平文・導入者 SID を確認
evtx_decode -c System_ja114_outbound.evtx | dfir_service_added.sh
```

標準の `wevtutil` / PowerShell でも読める。

```powershell
wevtutil qe Security_console.evtx /lf:true /f:text /q:"*[System[(EventID=4624)]]"
```
