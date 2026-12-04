#!/bin/bash
#
# setup_venv_geoip.sh - ip_geoinfo.sh / ip_geomap.sh 用 VENV セットアップ
#
# Usage:
#   bash setup_venv_geoip.sh
#
# このスクリプトを ip_geoinfo.sh と同じディレクトリに置いて実行する。
# 実行後の構成:
#   <SCRIPT_DIR>/venv_geoip_darwin/   (macOS の場合)
#   <SCRIPT_DIR>/venv_geoip_linux/    (Linux の場合)
#

SCRIPT_DIR=$(dirname "$(realpath "$0")")
OS=$(uname -s | tr '[:upper:]' '[:lower:]')
VENV_PATH="${SCRIPT_DIR}/venv_geoip_${OS}"

echo "[setup] OS        : $(uname -s)"
echo "[setup] SCRIPT_DIR: ${SCRIPT_DIR}"
echo "[setup] VENV_PATH : ${VENV_PATH}"
echo ""

if [ -d "${VENV_PATH}" ]; then
    echo "[setup] VENV already exists. Skipping creation."
    echo "[setup] To rebuild: rm -rf ${VENV_PATH} && bash $0"
else
    echo "[setup] Creating VENV..."
    python3 -m venv "${VENV_PATH}"
fi

echo "[setup] Installing packages (geoip2, pandas, folium)..."
source "${VENV_PATH}/bin/activate"
pip install --upgrade pip --quiet
pip install geoip2 pandas folium --quiet
deactivate

mkdir -p "${VENV_PATH}/GeoIP"

echo ""
echo "[setup] Done."
echo "[setup] Next: Download GeoLite2-City and GeoLite2-ASN from MaxMind"
echo "[setup]   and extract to: ${VENV_PATH}/GeoIP/"
echo ""
echo "[setup] Expected layout:"
echo "   ${VENV_PATH}/GeoIP/"
echo "   ├── GeoLite2-City_YYYYMMDD/"
echo "   │   └── GeoLite2-City.mmdb"
echo "   └── GeoLite2-ASN_YYYYMMDD/"
echo "       └── GeoLite2-ASN.mmdb"
