# geoip — IP ジオロケーション(ip_geoinfo / ip_geomap)を専用 venv で常設する
#
#   make / make install : スクリプトを $(DESTDIR) にコピーし、同じ場所に venv を作る
#       - ip_geoinfo.sh / ip_geomap.sh / update_geoip.sh / setup_venv_geoip.sh
#         を $(DESTDIR)(PATH#1)へコピー
#       - setup_venv_geoip.sh を $(DESTDIR) で実行し venv_geoip_<os> をそこに生成
#   make clean          : 何もしない(venv は自動削除しない)
#
#   スクリプトは SCRIPT_DIR 相対で venv_geoip_<os>/ と GeoIP/ を探すため、
#   スクリプト・venv・データは同じディレクトリ($(DESTDIR))に同居させる。
#
#   ※ GeoLite2 データ(MaxMind)は再配布不可。別途、$(DESTDIR) で
#     MAXMIND_LICENSE_KEY を設定して ./update_geoip.sh を実行し、
#     $(DESTDIR)/GeoIP/ に展開する。
#
# venv・データとも SCRIPT_DIR 相対なので、スクリプトと同じ ~/bin に置く(マシンごと)。
DESTDIR ?= $(HOME)/bin

SCRIPTS := ip_geoinfo.sh ip_geomap.sh update_geoip.sh setup_venv_geoip.sh

.PHONY: all setup install clean

all: install
setup: install

# スクリプトを $(DESTDIR) へ置き、その場で venv を作る(SCRIPT_DIR 相対で解決させる)。
install:
	@mkdir -p "$(DESTDIR)"
	install -m 0755 $(SCRIPTS) "$(DESTDIR)/"
	cd "$(DESTDIR)" && bash ./setup_venv_geoip.sh

clean:
	@echo "clean: venv は自動削除しない(必要なら rm -rf $(DESTDIR)/venv_geoip_*)"
