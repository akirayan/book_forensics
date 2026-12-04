#!/bin/bash
# fetch_tools.sh — ir_starter_kit の tools/ バイナリを「照合」し、欠落は入手先を案内する。
#
# 使い方:
#   ./tools/fetch_tools.sh verify   … SHA256SUMS で照合のみ。全一致で 0、欠落/不一致で 1。
#   ./tools/fetch_tools.sh guide    … 照合に加え、欠落ツールの入手先・置き場所・期待ハッシュを表示（既定）。
#
# 方針: 本書が依拠した「既知正常バイナリ」の SHA-256 を tools/SHA256SUMS に固定してある。
#       各ツールを下記の公式配布元から入手して tools/<ツール>/ に置き、本スクリプトで照合する。
#       DumpIt は登録制のため常に手動入手（公式ページから取得）。
#
# bash 3.2 安全（配列・連想配列を使わない）。macOS(shasum)/Linux(sha256sum) 両対応。
set -u

KIT_DIR=$(cd "$(dirname "$0")/.." && pwd)   # tools/ の親 = kit ルート
cd "$KIT_DIR" || exit 2
SUMS="tools/SHA256SUMS"
ACTION="${1:-guide}"

[ -f "$SUMS" ] || { echo "ERROR: $SUMS が見つからない" >&2; exit 2; }

# SHA-256 生成コマンド（macOS=shasum / Linux=sha256sum）
if command -v sha256sum >/dev/null 2>&1; then
  shagen() { sha256sum "$1" | awk '{print $1}'; }
elif command -v shasum >/dev/null 2>&1; then
  shagen() { shasum -a 256 "$1" | awk '{print $1}'; }
else
  echo "ERROR: sha256sum も shasum も無い" >&2; exit 2
fi

# ツール → 入手先（1 行 1 ツール。guide で表示）
tool_source() {
  case "$1" in
    avml)         echo "github.com/microsoft/avml のリリース（MIT。avml / avml-aarch64）" ;;
    dwarf2json)   echo "github.com/volatilityfoundation/dwarf2json のリリース（darwin/linux-amd64）" ;;
    btf2json)     echo "github.com/vobst/btf2json のリリース（公開ビルドは Linux x86_64。他archは cargo build --release）" ;;
    MemProcFS)    echo "github.com/ufrisk/MemProcFS のリリース（zip を展開して配置）" ;;
    ewftools-x64) echo "github.com/libyal/libewf のリリース（Windows ビルド）。Linux は apt install ewf-tools でよい" ;;
    dumpit)       echo "Magnet Forensics（旧 Comae）の配布ページ ※登録制・手動入手（ARM64/x64/x86）" ;;
    *)            echo "（README「ツールの入手」参照）" ;;
  esac
}

# --- 照合（SHA256SUMS の各行を OK / 不一致 / 欠落 に分類） ---
ok=0; bad=0; miss=0
missing_tools=""
total=$(grep -c . "$SUMS")

while read -r h p; do
  [ -n "${p:-}" ] || continue
  if [ ! -e "$p" ]; then
    miss=$((miss + 1))
    t=$(printf '%s\n' "$p" | sed 's#tools/\([^/]*\)/.*#\1#')
    case " $missing_tools " in *" $t "*) : ;; *) missing_tools="$missing_tools $t" ;; esac
    continue
  fi
  got=$(shagen "$p")
  if [ "$got" = "$h" ]; then
    ok=$((ok + 1))
  else
    bad=$((bad + 1))
    echo "不一致: $p"
    echo "   期待 $h"
    echo "   実際 $got"
  fi
done < "$SUMS"

echo "照合: OK=$ok  不一致=$bad  欠落=$miss  （計 $total）"

# --- guide: 欠落ツールの入手案内 ---
if [ "$ACTION" = "guide" ] && [ -n "$missing_tools" ]; then
  echo ""
  echo "=== 未配置のツール（入手して tools/<ツール>/ に置き、再実行で照合）==="
  for t in $missing_tools; do
    echo ""
    echo "[$t]  -> tools/$t/"
    echo "   入手先: $(tool_source "$t")"
    echo "   必要ファイル（期待 SHA-256）:"
    grep " tools/$t/" "$SUMS" | awk '{printf "     %s  %s\n", $2, $1}'
  done
  echo ""
  echo "配置後:  ./tools/fetch_tools.sh verify  で全一致を確認。"
fi

# 終了コード: verify は欠落/不一致があれば 1。guide は案内なので常に 0（照合結果は上に表示）。
if [ "$ACTION" = "verify" ]; then
  [ "$bad" -eq 0 ] && [ "$miss" -eq 0 ] && exit 0 || exit 1
fi
exit 0
