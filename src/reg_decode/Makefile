# reg_decode — 2nd-layer registry decoders
#
# 1st layer: regf_decode が regf ハイブ(SYSTEM/SOFTWARE/NTUSER...)を
#            テキスト(/PATH|TYPE|VALUE 形式)に展開する。
# 2nd layer: ここの各ツールが、その出力(や regedit.exe / evtx の出力)を
#            受け取り、個別のレジストリ・アーティファクトを解く。
#
# 各ツールは「単一 .c = 単一バイナリ」。
# ツールを追加するときは TOOLS に名前を足すだけ(reg_ptcache の隣に並べる)。
# (sb_decode のような「複数 .c で1ツール」とは設計が異なる点に注意)

CC      := gcc
CFLAGS  := -Wall -Wextra -O2 -std=c11 -D_POSIX_C_SOURCE=200809L
DESTDIR ?= $(HOME)/bin

# macOS(Darwin) は libiconv が別ライブラリ(reg_ptcache が使用)。
# Linux(glibc) は iconv が libc に含まれるため不要。
ifeq ($(shell uname -s),Darwin)
  LDFLAGS += -liconv
endif

TOOLS   := reg_ptcache reg_poladtev

.PHONY: all install clean
all: $(TOOLS)

%: %.c
	$(CC) $(CFLAGS) -o $@ $< $(LDFLAGS)

# ~/bin(PATH内)へコピー配備。DESTDIR で配備先を上書き可。
# 注: pt_timeline は対応する .c が無い既存バイナリのため、ここでは扱わない。
install: all
	@mkdir -p $(DESTDIR)
	install -m 0755 $(TOOLS) $(DESTDIR)/

clean:
	rm -f $(TOOLS)
