# md_decode — Linux md(ソフトウェアRAID)スーパーブロック・デコーダ
#   ソース md_super.c = バイナリ md_super(ソース名に合わせる)。
CC      := gcc
CFLAGS  := -Wall -Wextra -O2 -std=gnu11
LDFLAGS :=
ifeq ($(shell uname -s),Darwin)
  LDFLAGS += -liconv
endif
DESTDIR ?= $(HOME)/fileserver/scripts

TARGET  := md_super

.PHONY: all install clean
all: $(TARGET)

$(TARGET): $(TARGET).c
	$(CC) $(CFLAGS) -o $@ $< $(LDFLAGS)

# ~/fileserver/scripts(PATH内)へコピー配備。DESTDIR で配備先を上書き可。
install: all
	@mkdir -p $(DESTDIR)
	install -m 0755 $(TARGET) $(DESTDIR)/

clean:
	rm -f $(TARGET)
