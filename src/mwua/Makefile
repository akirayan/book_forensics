# mwua — マルウェア解析環境のセットアップ補助(Windows バッチ)
DESTDIR ?= $(HOME)/fileserver/scripts

CMD := mwua_setup_ip.cmd mwua_setup_ssh.cmd mwua_setup_gitbash.cmd

.PHONY: all install clean
all:
	@:

# ~/fileserver/scripts(PATH内)へコピー配備。DESTDIR で配備先を上書き可。
install:
	@mkdir -p $(DESTDIR)
	install -m 0644 $(CMD) $(DESTDIR)/

clean:
	@:
