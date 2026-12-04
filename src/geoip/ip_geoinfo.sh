#!/bin/bash
#
# ip_geoinfo.sh - IP address → GeoInfo CSV (stdout)
#
# Usage:
#   ip_geoinfo.sh 8.8.8.8
#   ip_geoinfo.sh 8.8.8.8 1.1.1.1 203.0.113.1
#   cat ip_list.txt | ip_geoinfo.sh
#   grep -oE '\b([0-9]{1,3}\.){3}[0-9]{1,3}\b' access.log | sort -u | ip_geoinfo.sh
#
# Output (CSV, stdout):
#   IP,Latitude,Longitude,ASN_Org,City,Country
#
# Dependencies:
#   - Python VENV: venv_geoip_darwin (macOS) or venv_geoip_linux (Linux)
#   - Python packages: geoip2
#   - MaxMind GeoLite2-City and GeoLite2-ASN databases
#
# Directory layout (relative to this script):
#   <SCRIPT_DIR>/
#   ├── ip_geoinfo.sh        (this script)
#   ├── ip_geomap.sh
#   └── venv_geoip_darwin/   (macOS VENV; venv_geoip_linux/ on Linux)
#       └── GeoIP/           (GeoIP DB は venv 内に置く)
#           ├── GeoLite2-City_YYYYMMDD/
#           │   └── GeoLite2-City.mmdb
#           └── GeoLite2-ASN_YYYYMMDD/
#               └── GeoLite2-ASN.mmdb
#
# Setup (run once per OS):
#   python3 -m venv <SCRIPT_DIR>/venv_geoip_$(uname -s | tr '[:upper:]' '[:lower:]')
#   source <SCRIPT_DIR>/venv_geoip_darwin/bin/activate   # or venv_geoip_linux
#   pip install geoip2
#   deactivate
#

# --- ポータブルパス解決 ---
# スクリプト自身の場所を実行時に解決する
# macOS ~/fileserver/scripts/ からでも Kali /mnt/fileserver/scripts/ からでも動作する
SCRIPT_DIR=$(dirname "$(realpath "$0")")

# --- OS 判別 ---
OS=$(uname -s | tr '[:upper:]' '[:lower:]')   # darwin / linux
VENV_PATH="${SCRIPT_DIR}/venv_geoip_${OS}"

# --- GeoIP DB 自動検出 ---
# 日付ディレクトリ（GeoLite2-City_YYYYMMDD）の中で最新のものを選ぶ
# MaxMind の月次更新後は新しいディレクトリを展開するだけでよい
GEOIP_DIR="${VENV_PATH}/GeoIP"
GEOIP_DB_CITY=$(ls "${GEOIP_DIR}/GeoLite2-City_"*/GeoLite2-City.mmdb 2>/dev/null | sort | tail -1)
GEOIP_DB_ASN=$(ls "${GEOIP_DIR}/GeoLite2-ASN_"*/GeoLite2-ASN.mmdb 2>/dev/null | sort | tail -1)

# --- 事前チェック ---
if [ ! -d "${VENV_PATH}" ]; then
    echo "[ip_geoinfo] ERROR: VENV not found: ${VENV_PATH}" >&2
    echo "[ip_geoinfo]   Setup: python3 -m venv ${VENV_PATH}" >&2
    echo "[ip_geoinfo]          source ${VENV_PATH}/bin/activate" >&2
    echo "[ip_geoinfo]          pip install geoip2" >&2
    echo "[ip_geoinfo]          deactivate" >&2
    exit 1
fi

if [ -z "${GEOIP_DB_CITY}" ]; then
    echo "[ip_geoinfo] ERROR: GeoLite2-City DB not found under ${GEOIP_DIR}/" >&2
    echo "[ip_geoinfo]   Download GeoLite2-City.tar.gz from MaxMind and extract to ${GEOIP_DIR}/" >&2
    exit 1
fi

if [ -z "${GEOIP_DB_ASN}" ]; then
    echo "[ip_geoinfo] ERROR: GeoLite2-ASN DB not found under ${GEOIP_DIR}/" >&2
    echo "[ip_geoinfo]   Download GeoLite2-ASN.tar.gz from MaxMind and extract to ${GEOIP_DIR}/" >&2
    exit 1
fi

# --- VENV 有効化 ---
source "${VENV_PATH}/bin/activate"

# --- Python スクリプトを一時ファイルに展開 ---
TMP_PY=$(mktemp /tmp/ip_geoinfo_XXXXXX.py)

cat <<'TMP_PY_EOF' > "${TMP_PY}"
import os
import sys
import geoip2.database

# DB パスはシェルから環境変数で受け取る（heredoc 内でハードコードしない）
GEOIP_DB_CITY = os.environ["GEOIP_DB_CITY"]
GEOIP_DB_ASN  = os.environ["GEOIP_DB_ASN"]

reader_city = geoip2.database.Reader(GEOIP_DB_CITY)
reader_asn  = geoip2.database.Reader(GEOIP_DB_ASN)

def lookup(ip):
    ip = ip.strip()
    if not ip:
        return
    try:
        c = reader_city.city(ip)
        lat     = c.location.latitude  or ""
        lon     = c.location.longitude or ""
        city    = c.city.name          or ""
        country = c.country.name       or ""

        a   = reader_asn.asn(ip)
        org = a.autonomous_system_organization or ""
        # org にカンマが含まれる場合は CSV 壊れ防止のためクォート
        safe_org = f'"{org}"' if "," in org else org

        print(f"{ip},{lat},{lon},{safe_org},{city},{country}")

    except Exception:
        # 未登録 IP / プライベート IP は空フィールドで出力（パイプラインを止めない）
        print(f"{ip},,,,,")

# 引数があれば引数を処理、なければ stdin を処理
if len(sys.argv) > 1:
    for ip in sys.argv[1:]:
        lookup(ip)
else:
    for line in sys.stdin:
        lookup(line)
TMP_PY_EOF

# --- DB パスを Python に環境変数で渡す ---
export GEOIP_DB_CITY GEOIP_DB_ASN

# --- 実行 ---
python "${TMP_PY}" "$@"

# --- クリーンアップ（立つ鳥跡を濁さず） ---
rm -f "${TMP_PY}"
deactivate
