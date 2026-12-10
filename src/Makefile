# book_forensics/src — 書籍『デジタル・フォレンジックの原理』の自作ツール一式
#
#   make            : コンパイル物をビルドし、venv ツールもセットアップ(~/bin)
#                       ※ venv フォルダは「ビルド＝setup」なので make でも pip が走る(冪等)。
#   make install    : 種別ごとに既定の配備先へ配備(いずれも PATH 内)
#                       OS 非依存スクリプト(.sh/.cmd) → ~/fileserver/scripts
#                       OS 固有バイナリ(.c をビルド)   → ~/bin
#                       venv ツール(olevba/malware/geoip) → ~/bin に venv＋ラッパー
#                         ※ install の最後に setup スクリプトを実行(pip。冪等)。
#   make bin        : ~/bin に行くものだけ配備(OS固有バイナリ＋venvツール)。
#                       scripts を共有マウントで持つ環境では fileserver/scripts への
#                       配備を省ける(例: Kali の /mnt/fileserver/scripts は Mac の
#                       ~/fileserver/scripts のマウント＝スクリプトは配備済み)。
#   make clean      : ビルド生成物を削除(venv は消さない)
#
#   配備先を変えるとき:  make install SCRIPT_DESTDIR=... BIN_DESTDIR=... VENV_DESTDIR=...
#   個別フォルダだけ:    make -C regf_decode install   （各自の既定先へ）
#   venv を飛ばしたいとき: make install VENV_SUBDIRS=
#
# 各サブフォルダが自前の Makefile(all / install / clean)を持ち、既定の
# DESTDIR も種別に合わせてある。このトップ Makefile はそれらを順に呼ぶだけ。
BIN_DESTDIR    ?= $(HOME)/bin
SCRIPT_DESTDIR ?= $(HOME)/fileserver/scripts
VENV_DESTDIR   ?= $(HOME)/bin

# OS 固有バイナリ(host/arch 依存。各 OS でビルドしてその OS の ~/bin へ)
BIN_SUBDIRS    := evtx_decode fat_decode gpt_decode mbr_decode \
                  md_decode ntfs_decode reg_decode regf_decode \
                  lnk_decode jl_decode jl_appid srum_decode sb_decode
# OS 非依存スクリプト(VM からも共有で見える ~/fileserver/scripts へ)
SCRIPT_SUBDIRS := bitlocker_lab dfir_tools logon_lab mwua service_lab setup_vol3
# venv ベースのツール(setup スクリプトが venv＋ラッパーを ~/bin に作る。install で pip)
VENV_SUBDIRS   ?= setup_olevba malware geoip

# ビルド対象(コンパイル/コピー)。venv は build しない(install でのみ pip 実行)。
BUILD_SUBDIRS := $(BIN_SUBDIRS) $(SCRIPT_SUBDIRS)
ALL_SUBDIRS   := $(BUILD_SUBDIRS) $(VENV_SUBDIRS)

.PHONY: all bin install clean

all:
	@for d in $(BUILD_SUBDIRS); do \
	  echo "==> $$d (build)"; \
	  $(MAKE) -C $$d all || exit 1; \
	done
	@for d in $(VENV_SUBDIRS); do \
	  echo "==> $$d (venv setup -> $(VENV_DESTDIR))"; \
	  $(MAKE) -C $$d install DESTDIR="$(VENV_DESTDIR)" || exit 1; \
	done

install:
	@for d in $(BIN_SUBDIRS); do \
	  echo "==> $$d (install -> $(BIN_DESTDIR))"; \
	  $(MAKE) -C $$d install DESTDIR="$(BIN_DESTDIR)" || exit 1; \
	done
	@for d in $(SCRIPT_SUBDIRS); do \
	  echo "==> $$d (install -> $(SCRIPT_DESTDIR))"; \
	  $(MAKE) -C $$d install DESTDIR="$(SCRIPT_DESTDIR)" || exit 1; \
	done
	@for d in $(VENV_SUBDIRS); do \
	  echo "==> $$d (venv setup -> $(VENV_DESTDIR))"; \
	  $(MAKE) -C $$d install DESTDIR="$(VENV_DESTDIR)" || exit 1; \
	done

# ~/bin に行くものだけ(OS固有バイナリ＋venvツール)。fileserver/scripts は触らない。
bin:
	@for d in $(BIN_SUBDIRS); do \
	  echo "==> $$d (install -> $(BIN_DESTDIR))"; \
	  $(MAKE) -C $$d install DESTDIR="$(BIN_DESTDIR)" || exit 1; \
	done
	@for d in $(VENV_SUBDIRS); do \
	  echo "==> $$d (venv setup -> $(VENV_DESTDIR))"; \
	  $(MAKE) -C $$d install DESTDIR="$(VENV_DESTDIR)" || exit 1; \
	done

clean:
	@for d in $(ALL_SUBDIRS); do \
	  echo "==> $$d (clean)"; \
	  $(MAKE) -C $$d clean || exit 1; \
	done
