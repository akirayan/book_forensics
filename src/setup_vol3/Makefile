# setup_vol3 — Volatility 3 検証環境セットアップ(シェルスクリプト)
DESTDIR ?= $(HOME)/fileserver/scripts

EXE := setup_vol3_linux.sh setup_vol3_macos.sh

.PHONY: all install clean
all:
	@:

# ~/fileserver/scripts(PATH内)へコピー配備。DESTDIR で配備先を上書き可。
install:
	@mkdir -p $(DESTDIR)
	install -m 0755 $(EXE) $(DESTDIR)/

clean:
	@:
