# service_lab — サービス追加の検証ラボ(Windows バッチ)
#   ev7045_case_a : SCM 経由でサービスを入れ、System ログ EventID 7045 と
#                   HKLM\...\Services\<name> のキー LastWrite を同時刻に残す。
#                   IntelSvcHost.exe は notepad.exe の良性コピー(Defender 回避)。
DESTDIR ?= $(HOME)/fileserver/scripts

CMD := ev7045_case_a.cmd

.PHONY: all install clean
all:
	@:

# ~/fileserver/scripts(PATH内)へコピー配備。DESTDIR で配備先を上書き可。
install:
	@mkdir -p $(DESTDIR)
	install -m 0644 $(CMD) $(DESTDIR)/

clean:
	@:
