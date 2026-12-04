#!/usr/bin/env bash
# =============================================================================
# update_geoip.sh — MaxMind GeoLite2 (City + ASN) DB を最新に更新する。
#
#   ip_geoinfo.sh は <SCRIPT_DIR>/GeoIP/GeoLite2-City_YYYYMMDD/ の中から
#   最新日付を自動選択する。本スクリプトは最新 tar.gz を取得・検証・展開し、
#   古い世代を掃除するだけ（展開後は ip_geoinfo.sh がそのまま新DBを使う）。
#
# 認証: MaxMind の無料 GeoLite2 ライセンスキーが必要。
#   方法A) 同じディレクトリに maxmind.env を置く（git 対象外）:
#            export MAXMIND_LICENSE_KEY='xxxxxxxx'
#   方法B) 環境変数で渡す:
#            MAXMIND_LICENSE_KEY='xxxx' ./update_geoip.sh
#
# 使い方:
#   ./update_geoip.sh                 # City と ASN を更新
#   KEEP=3 ./update_geoip.sh          # 各 edition を3世代残す（既定2）
#
# 実行後の確認:
#   ./ip_geoinfo.sh 49.252.112.145    # 国名が出れば成功
# =============================================================================
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
OS="$(uname -s | tr '[:upper:]' '[:lower:]')"   # darwin / linux
GEOIP_DIR="$SCRIPT_DIR/venv_geoip_$OS/GeoIP"     # GeoIP DB は venv 内
ENV_FILE="$SCRIPT_DIR/maxmind.env"
KEEP="${KEEP:-2}"               # 各 edition の保持世代数
EDITIONS=("GeoLite2-City" "GeoLite2-ASN")

die() { printf 'ERROR: %s\n' "$*" >&2; exit 1; }

# shellcheck disable=SC1090
[ -f "$ENV_FILE" ] && . "$ENV_FILE"
KEY="${MAXMIND_LICENSE_KEY:-}"
[ -n "$KEY" ] || die "MAXMIND_LICENSE_KEY が未設定です（$ENV_FILE か環境変数で指定）。"

command -v curl >/dev/null 2>&1 || die "curl が必要です。"
command -v tar  >/dev/null 2>&1 || die "tar が必要です。"
mkdir -p "$GEOIP_DIR"

# sha256 ツール（Linux: sha256sum / macOS: shasum -a 256）
if command -v sha256sum >/dev/null 2>&1; then
    sha256() { sha256sum "$1" | awk '{print $1}'; }
elif command -v shasum >/dev/null 2>&1; then
    sha256() { shasum -a 256 "$1" | awk '{print $1}'; }
else
    die "sha256sum / shasum が見つかりません。"
fi

update_edition() {
    local ed="$1"
    local url="https://download.maxmind.com/app/geoip_download?edition_id=${ed}&license_key=${KEY}&suffix=tar.gz"
    local tmp; tmp="$(mktemp -d)"
    trap 'rm -rf "$tmp"' RETURN

    echo "[$ed] ダウンロード中…"
    curl -fSL --retry 3 -o "$tmp/db.tar.gz"       "$url"        || die "[$ed] ダウンロード失敗（ライセンスキー/ネットワークを確認）。"
    curl -fSL --retry 3 -o "$tmp/db.tar.gz.sha256" "${url}.sha256" || die "[$ed] sha256 取得失敗。"

    echo "[$ed] チェックサム検証…"
    local expected actual
    expected="$(awk '{print $1}' "$tmp/db.tar.gz.sha256")"
    actual="$(sha256 "$tmp/db.tar.gz")"
    [ -n "$expected" ] && [ "$expected" = "$actual" ] || die "[$ed] sha256 不一致（expected=$expected actual=$actual）。"

    echo "[$ed] 展開…"
    tar -xzf "$tmp/db.tar.gz" -C "$GEOIP_DIR"      # tarball 内が GeoLite2-xxx_YYYYMMDD/ になっている

    local newest
    newest="$(ls -d "$GEOIP_DIR/${ed}_"*/ 2>/dev/null | sort | tail -1)"
    echo "[$ed] 最新: ${newest:-（展開結果が見つかりません）}"

    # 古い世代を掃除（KEEP 世代残す。負数 head を使わず移植性を確保）
    local all total remove
    all="$(ls -d "$GEOIP_DIR/${ed}_"*/ 2>/dev/null | sort)"
    total="$(printf '%s\n' "$all" | grep -c . || true)"
    remove=$(( total - KEEP ))
    if [ "$remove" -gt 0 ]; then
        printf '%s\n' "$all" | head -n "$remove" | while read -r old; do
            [ -n "$old" ] || continue
            echo "[$ed] 削除(古い): $old"
            rm -rf "$old"
        done
    fi
}

for ed in "${EDITIONS[@]}"; do
    update_edition "$ed"
done

echo
echo "完了。確認: $SCRIPT_DIR/ip_geoinfo.sh 49.252.112.145"
echo "       （国名が出れば更新成功。空のままなら MaxMind 側でも未登録の可能性）"
