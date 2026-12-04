#!/bin/bash
#
# ip_geomap.sh - GeoInfo CSV (stdin) → インタラクティブ World Map HTML
#
# Usage:
#   cat geoinfo.csv | ip_geomap.sh [output.html]
#   cat ip_list.txt | ip_geoinfo.sh | ip_geomap.sh result.html
#   cat ip_list.txt | ip_geoinfo.sh | tee geoinfo.csv | ip_geomap.sh result.html
#
# Input (stdin, CSV):
#   IP,Latitude,Longitude,ASN_Org,City,Country
#
# Output:
#   HTML ファイル（ブラウザで開くとインタラクティブな World Map）
#   ステータスメッセージは stderr に出力（パイプラインを汚さない）
#
# Dependencies:
#   - Python VENV: venv_geoip_darwin (macOS) or venv_geoip_linux (Linux)
#   - Python packages: pandas, folium
#
# Directory layout: ip_geoinfo.sh と同じ（同ディレクトリに配置すること）
#

# --- ポータブルパス解決 ---
SCRIPT_DIR=$(dirname "$(realpath "$0")")

# --- OS 判別 ---
OS=$(uname -s | tr '[:upper:]' '[:lower:]')   # darwin / linux
VENV_PATH="${SCRIPT_DIR}/venv_geoip_${OS}"

# --- 事前チェック ---
if [ ! -d "${VENV_PATH}" ]; then
    echo "[ip_geomap] ERROR: VENV not found: ${VENV_PATH}" >&2
    echo "[ip_geomap]   Setup: python3 -m venv ${VENV_PATH}" >&2
    echo "[ip_geomap]          source ${VENV_PATH}/bin/activate" >&2
    echo "[ip_geomap]          pip install pandas folium" >&2
    echo "[ip_geomap]          deactivate" >&2
    exit 1
fi

# --- VENV 有効化 ---
source "${VENV_PATH}/bin/activate"

# --- Python スクリプトを一時ファイルに展開 ---
TMP_PY=$(mktemp /tmp/ip_geomap_XXXXXX.py)

cat <<'TMP_PY_EOF' > "${TMP_PY}"
import sys
import pandas as pd
import folium

# 出力ファイル名（省略時は geo_map.html）
output_file = sys.argv[1] if len(sys.argv) > 1 else "geo_map.html"

# stdin から CSV を読み込む（ip_geoinfo.sh の出力形式）
df = pd.read_csv(sys.stdin, header=None,
                 names=["IP", "Lat", "Lon", "Org", "City", "Country"])

# Lat/Lon を数値型に変換（未登録 IP は空文字 → NaN → 削除）
df["Lat"] = pd.to_numeric(df["Lat"], errors="coerce")
df["Lon"] = pd.to_numeric(df["Lon"], errors="coerce")
df = df.dropna(subset=["Lat", "Lon"])

if df.empty:
    print("[ip_geomap] No valid coordinates found.", file=sys.stderr)
    sys.exit(0)

count = len(df)
print(f"[ip_geomap] {count} IPs plotted.", file=sys.stderr)

# 世界地図（中心 0,0、ズーム 2 = 全世界表示）
# ベースマップはキー不要の Esri(ArcGIS Online)地形図(World Topo Map)を使う。
# OSM は file:// 直開きでブロック、CartoDB は API キー必須になるため避ける。
m = folium.Map(
    location=[0, 0],
    zoom_start=2,
    tiles="https://server.arcgisonline.com/ArcGIS/rest/services/World_Topo_Map/MapServer/tile/{z}/{y}/{x}",
    attr="Tiles &copy; Esri",
)

# マーカー追加
for _, row in df.iterrows():
    # Org フィールドのクォートやタプル表記を整形
    org = str(row["Org"]).strip("(),'\"")
    popup_text = (
        f"<b>{row['IP']}</b><br>"
        f"{org}<br>"
        f"{row['City']}, {row['Country']}"
    )
    folium.Marker(
        location=[row["Lat"], row["Lon"]],
        popup=folium.Popup(popup_text, max_width=300),
        tooltip=row["IP"]          # マーカーにホバーすると IP 表示
    ).add_to(m)

m.save(output_file)
print(f"[ip_geomap] Map saved: {output_file}", file=sys.stderr)
TMP_PY_EOF

# --- 実行 ---
# $@ を渡す: 引数あり → $1 が出力ファイル名、引数なし → デフォルト名
python "${TMP_PY}" "$@"

# --- クリーンアップ ---
rm -f "${TMP_PY}"
deactivate
