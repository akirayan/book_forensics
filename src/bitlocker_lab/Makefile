# bitlocker_lab — BitLocker 検証ボリューム作成スクリプト(Windows バッチ)
DESTDIR ?= $(HOME)/fileserver/scripts

# 小さい BitLocker テスト VHD を作る(第2部「BitLocker」章のハンズオン用)
CMD := bl_create.cmd

.PHONY: all install clean
all:
	@:

# ~/fileserver/scripts(PATH内)へコピー配備。DESTDIR で配備先を上書き可。
install:
	@mkdir -p $(DESTDIR)
	install -m 0644 $(CMD) $(DESTDIR)/

clean:
	@:
