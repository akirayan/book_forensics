# gpt_decode — GPT(GUID Partition Table)構造デコーダ(単一 .c = 単一バイナリ)
CC      := gcc
CFLAGS  := -Wall -Wextra -O2 -std=gnu11
LDFLAGS :=
ifeq ($(shell uname -s),Darwin)
  LDFLAGS += -liconv
endif
DESTDIR ?= $(HOME)/fileserver/scripts

TARGET  := gpt_decode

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
