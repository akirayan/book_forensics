# logon_lab — ログオン検証ラボのセットアップ補助(Windows バッチ)
DESTDIR ?= $(HOME)/fileserver/scripts

CMD := enable-rdp.cmd

.PHONY: all install clean
all:
	@:

# ~/fileserver/scripts(PATH内)へコピー配備。DESTDIR で配備先を上書き可。
install:
	@mkdir -p $(DESTDIR)
	install -m 0644 $(CMD) $(DESTDIR)/

clean:
	@:
