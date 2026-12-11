# vss_lab — VSS(ボリュームシャドウコピー)章の採取/解析補助スクリプト
DESTDIR ?= $(HOME)/fileserver/scripts

# ライブ採取(copy_from_vss)・デモ影作成(create_vss)・FUSE無し解析(read_shadows)
CMD := copy_from_vss.cmd create_vss.cmd
PY  := read_shadows.py

.PHONY: all install clean
all:
	@:

# ~/fileserver/scripts(PATH内・OS非依存置き場)へ配備。DESTDIR で上書き可。
install:
	@mkdir -p $(DESTDIR)
	install -m 0644 $(CMD) $(DESTDIR)/
	install -m 0755 $(PY)  $(DESTDIR)/

clean:
	@:
