# dfir_tools — DFIR 整理スクリプト群(コンパイル不要)
#   EXE = Unix シェル/Python スクリプト(0755)、CMD = Windows バッチ(0644)。
DESTDIR ?= $(HOME)/fileserver/scripts

EXE := dfir_service_added.sh dfir_service_list.sh \
       dfir_outbound_logon.sh \
       dfir_session_list.sh dfir_session_timeline.sh e2c.sh \
       pt_timeline
CMD := dfir_service_list.cmd

.PHONY: all install clean
all:
	@:

# ~/fileserver/scripts(PATH内)へコピー配備。DESTDIR で配備先を上書き可。
install:
	@mkdir -p $(DESTDIR)
	install -m 0755 $(EXE) $(DESTDIR)/
	install -m 0644 $(CMD) $(DESTDIR)/

clean:
	@:
