# logon_lab — ログオン検証ラボのセットアップ補助・キャプチャ・ハンズオン再現(Windows バッチ)
DESTDIR ?= $(HOME)/fileserver/scripts

# ラボ設定 / イベントログ採取 / OUTBOUND 4648 再現スクリプト
CMD := enable-rdp.cmd setup-auditpol.cmd \
       capture-en121.cmd capture-ja114.cmd \
       ev4648_case_a.cmd ev4648_case_b.cmd ev4648_case_c.cmd
# 監査ポリシーの工場出荷値(比較の基準データ)
DATA := auditpol-factory-26H2.csv

.PHONY: all install clean
all:
	@:

# ~/fileserver/scripts(PATH内)へコピー配備。DESTDIR で配備先を上書き可。
install:
	@mkdir -p $(DESTDIR)
	install -m 0644 $(CMD) $(DESTDIR)/
	install -m 0644 $(DATA) $(DESTDIR)/

clean:
	@:
