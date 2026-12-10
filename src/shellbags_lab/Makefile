# shellbags_lab — ShellBags ハンズオン(ch49.2 統制実験)の下ごしらえ用 Windows バッチ
DESTDIR ?= $(HOME)/fileserver/scripts

# 第2ディスク(VHD)の作成・切り離し / 作成時刻一覧 / 操作時刻(UTC)の記録
CMD := create_vhd.cmd detach_vhd.cmd ls-files.cmd now.cmd

.PHONY: all install clean
all:
	@:

# ~/fileserver/scripts(PATH内)へコピー配備。DESTDIR で配備先を上書き可。
install:
	@mkdir -p $(DESTDIR)
	install -m 0644 $(CMD) $(DESTDIR)/

clean:
	@:
