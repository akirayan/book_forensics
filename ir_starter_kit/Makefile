# ir_starter_kit — IR 保全キット（配備＋同梱バイナリの入手ガイド）
#
#   make install : キット一式を $(DESTDIR)/ir_starter_kit/ へ配備
#                    （既定 ~/fileserver/scripts … PATH 内・VM からも共有で見える）。
#                    スクリプト・README・tools/(存在するバイナリ) を rsync で同期する。
#                    CASES の中身とビルド成果物(.pdb 等)・シンボルキャッシュは配備しない。
#   make fetch   : tools/ のバイナリを SHA-256 照合し、欠落は入手先・置き場所・期待ハッシュを案内。
#   make verify  : tools/ のバイナリを SHA-256 照合のみ（全一致で 0／欠落・不一致で 1）。
#   make clean   : 何もしない（ツール・ケースデータは消さない）。
#
#   配備先を変えるとき:  make install DESTDIR=/somewhere
#
# このキットは OS 非依存スクリプト(.sh/.cmd)＋同梱バイナリの集合体で、
# 「丸ごと fileserver/scripts に置いて VM から使う」運用（第2部参照）。
# 同梱バイナリは tools/ 配下・.gitignore 済み（本体は git に入れない）。入手は make fetch。
DESTDIR ?= $(HOME)/fileserver/scripts
KITDEST := $(DESTDIR)/ir_starter_kit

.PHONY: all install fetch verify clean

all: install

# キットを配備。tools/ のバイナリは「今あるものだけ」同期する（無ければ骨格だけ）。
install:
	@mkdir -p "$(KITDEST)"
	rsync -a \
	  --exclude='.git*' --exclude='.DS_Store' --exclude='Makefile' \
	  --exclude='CASES/*' \
	  --exclude='*.pdb' --exclude='*.ilk' --exclude='*.exp' --exclude='*.lib' \
	  --exclude='tools/**/Symbols/' --exclude='__pycache__/' \
	  ./ "$(KITDEST)/"
	@echo "配備: $(KITDEST)/"

fetch:
	@bash tools/fetch_tools.sh guide

verify:
	@bash tools/fetch_tools.sh verify

clean:
	@echo "clean: ツール・ケースデータは削除しない"
