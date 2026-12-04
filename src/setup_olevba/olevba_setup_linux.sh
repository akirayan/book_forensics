#!/bin/bash
# olevba_setup_linux.sh
# oletools[full]（olevba 他）を Linux（Debian/Kali 系）に常設する。
# 方針: PEP 668 を避けるため専用 venv に入れ、PATH 上のラッパーから呼ぶ（activate 不要）。
# 冪等（再実行可）。全段の成功は保証しない――失敗は警告して継続し、最後に動作検証する。
#
# 使い方:  bash olevba_setup_linux.sh
# 検証記録: verification/oletools_macos_setup.md（Linux の差分は本スクリプト冒頭コメント参照）

set -u

# venv はマシンごと（$HOME 配下）に置く。fileserver/scripts は Mac/Linux で共有され得るため、
# プラットフォーム固有バイナリ（python 本体・依存）を含む venv を置くと別OSで壊れる。
# BINDIR（PATH に出す wrapper の置き先）は install target（Makefile の DESTDIR）と同じにする。
# wrapper は $VENV/bin/* を参照するので、各マシンの venv で正しく解決される。
VENV="$HOME/bin/venv_olevba"                   # 専用 venv（マシンごと・$HOME 固定）
BINDIR="${BINDIR:-$HOME/bin}"   # wrapper 設置先＝install target(DESTDIR)。PATH#1。
TOOLS="olevba oleid mraptor pcodedmp xlmdeobfuscator oledir olemap olemeta \
oletimes oleobj olebrowse olefile ftguess rtfobj msodde pyxswf \
msoffcrypto-tool ezhexviewer"

say(){ printf '\033[1;34m[*]\033[0m %s\n' "$*"; }
warn(){ printf '\033[1;33m[!]\033[0m %s\n' "$*"; }
err(){ printf '\033[1;31m[x]\033[0m %s\n' "$*"; }

# --- 1. python3 ---
if ! command -v python3 >/dev/null 2>&1; then
  err "python3 が見つかりません。 sudo apt install python3 python3-venv python3-full"; exit 1
fi
say "python3: $(python3 --version 2>&1) ($(command -v python3))"

# --- 2. venv（python3-venv が無いと失敗する）---
mkdir -p "$BINDIR"
if [ -x "$VENV/bin/python" ]; then
  say "既存 venv を再利用: $VENV"
else
  say "venv を作成: $VENV"
  if ! python3 -m venv "$VENV" 2>/tmp/venv_err.$$; then
    err "venv 作成に失敗。多くは python3-venv 未導入:  sudo apt install python3-venv python3-full"
    sed 's/^/    /' /tmp/venv_err.$$ 2>/dev/null; rm -f /tmp/venv_err.$$
    exit 1
  fi
  rm -f /tmp/venv_err.$$
fi

# --- 3. pip / oletools[full] / setuptools ---
say "pip を更新"
"$VENV/bin/python" -m pip install --upgrade pip >/dev/null 2>&1 || warn "pip 更新に失敗（継続）"
say "oletools[full] を導入"
if ! "$VENV/bin/python" -m pip install "oletools[full]"; then
  err "oletools[full] の導入に失敗（ネットワーク/プロキシを確認）"; exit 1
fi
# Python 3.12+ は distutils 削除 → xlmdeobfuscator が落ちる。setuptools でシムを補う。
say "setuptools を導入（Python 3.12+ の distutils シム）"
"$VENV/bin/python" -m pip install setuptools >/dev/null 2>&1 || warn "setuptools 導入に失敗（xlmdeobfuscator が動かない可能性）"

# --- 4. ラッパー作成 ---
say "ラッパーを作成: $BINDIR"
made=0
for t in $TOOLS; do
  if [ ! -x "$VENV/bin/$t" ]; then warn "venv に無いので skip: $t"; continue; fi
  if [ -e "$BINDIR/$t" ] && ! grep -q "venv_olevba" "$BINDIR/$t" 2>/dev/null; then
    warn "既存ファイルがある（当スクリプト製でない）ので skip: $t"; continue
  fi
  # wrapper は literal $HOME を焼く（fileserver/scripts が Mac/Linux 共有でも各マシンの venv で解決）。
  printf '#!/bin/bash\nexec "$HOME/bin/venv_olevba/bin/%s" "$@"\n' "$t" > "$BINDIR/$t" \
    && chmod +x "$BINDIR/$t" && made=$((made+1))
done
say "ラッパー作成数: $made"

# --- 5. PATH 確認 ---
case ":$PATH:" in
  *":$BINDIR:"*) : ;;
  *) warn "$BINDIR が PATH にありません。"
     warn "Debian/Kali は ~/.profile が '~/bin があれば PATH に追加' する。"
     warn "いま有効化するには:  export PATH=\"$BINDIR:\$PATH\"（恒久化は再ログイン or .profile 読み直し）";;
esac

# --- 6. 動作検証 ---
say "動作検証"
ver="$("$VENV/bin/pip" show oletools 2>/dev/null | awk -F': ' '/^Version/{print $2}')"
say "oletools: ${ver:-不明}"
if "$VENV/bin/olevba" /tmp/__olevba_smoke__.xlsm 2>&1 | grep -q 'olevba'; then
  say "olevba 実行OK"
else
  err "olevba が実行できません"
fi
if "$VENV/bin/xlmdeobfuscator" --help >/dev/null 2>&1; then
  say "xlmdeobfuscator OK"
else
  warn "xlmdeobfuscator が動きません（setuptools 導入を確認）"
fi
say "完了。使い方:  olevba <file.xlsm>"
