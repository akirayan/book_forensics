# book_forensics/src — 書籍『デジタル・フォレンジックの原理』の自作ツール一式
#
#   make            : 全サブフォルダの実行ファイルをビルド
#   make install    : 全実行ファイルを $(DESTDIR) へコピー配備
#                     (既定 ~/fileserver/scripts … PATH 内)
#   make clean      : ビルド生成物を削除
#
#   配備先を変えるとき:  make install DESTDIR=$(HOME)/bin
#   個別フォルダだけ:    make -C regf_decode install
#
# 各サブフォルダが自前の Makefile(all / install / clean)を持ち、
# このトップ Makefile はそれらを順に呼ぶだけ。
DESTDIR ?= $(HOME)/fileserver/scripts

SUBDIRS := dfir_tools evtx_decode fat_decode gpt_decode logon_lab \
           mbr_decode md_decode mwua ntfs_decode reg_decode regf_decode \
           service_lab setup_vol3

.PHONY: all install clean

all:
	@for d in $(SUBDIRS); do \
	  echo "==> $$d (build)"; \
	  $(MAKE) -C $$d all || exit 1; \
	done

install:
	@for d in $(SUBDIRS); do \
	  echo "==> $$d (install -> $(DESTDIR))"; \
	  $(MAKE) -C $$d install DESTDIR="$(DESTDIR)" || exit 1; \
	done

clean:
	@for d in $(SUBDIRS); do \
	  echo "==> $$d (clean)"; \
	  $(MAKE) -C $$d clean || exit 1; \
	done
