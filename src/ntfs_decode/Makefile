# ntfs_decode — NTFS 構造デコーダ群
#   「単一 .c = 単一バイナリ」方式(reg_decode と同じ)。
#   ツールを足すときは TOOLS に名前を足すだけ。
#   lifecycle.sh は検証用シェルスクリプト(ビルド対象外・配備のみ)。
#   *.vmdk / *.vhd.gz は検証用データで実行ファイルではない(配備しない)。
CC      := gcc
CFLAGS  := -Wall -Wextra -O2 -std=gnu11
LDFLAGS :=
ifeq ($(shell uname -s),Darwin)
  LDFLAGS += -liconv
endif
DESTDIR ?= $(HOME)/fileserver/scripts

TOOLS   := logfile_decode mft_ads_dump mft_decode mft_runlist mft_tm_decode \
           ntfs_vbr tm_judge usn_carve usn_decode usn_deleted
SCRIPTS := lifecycle.sh

.PHONY: all install clean
all: $(TOOLS)

%: %.c
	$(CC) $(CFLAGS) -o $@ $< $(LDFLAGS)

# ~/fileserver/scripts(PATH内)へコピー配備。DESTDIR で配備先を上書き可。
install: all
	@mkdir -p $(DESTDIR)
	install -m 0755 $(TOOLS) $(SCRIPTS) $(DESTDIR)/

clean:
	rm -f $(TOOLS)
