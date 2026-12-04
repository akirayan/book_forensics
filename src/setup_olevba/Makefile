# setup_olevba — oletools(olevba ほか ole*)を専用 venv に常設する
#
#   make / make install : OS 判定で olevba_setup_<os>.sh を BINDIR=$(DESTDIR) で実行
#       - venv_olevba($HOME/bin・マシンごと)に oletools[full] を入れ、
#       - ole* ラッパーを $(DESTDIR)(＝install target・PATH#1)に生成する
#   make clean          : 何もしない(venv は自動削除しない)
#
# venv はプラットフォーム固有バイナリ(python 本体・依存)を含むので $HOME 配下(マシンごと)。
# wrapper も venv を指す(マシン固有)ので venv と同じ ~/bin に置く(本書「Python製ツールを常設する」節に一致)。
# setup の BINDIR は install target と一致させる(BINDIR=$(DESTDIR) を渡す)。
DESTDIR ?= $(HOME)/bin

OS := $(shell uname -s)
ifeq ($(OS),Darwin)
  SUFFIX := macos
else
  SUFFIX := linux
endif

.PHONY: all setup install clean

all: install
setup: install

# setup スクリプトを BINDIR=$(DESTDIR) で実行し、ole* ラッパーを DESTDIR へ生成。
install:
	BINDIR="$(DESTDIR)" bash ./olevba_setup_$(SUFFIX).sh

clean:
	@echo "clean: venv は自動削除しない(必要なら rm -rf ~/bin/venv_olevba)"
