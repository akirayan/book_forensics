# srum_decode — Windows SRUM(SRUDB.dat / ESE)デコーダ(単一 .c = 単一バイナリ)
CC      := gcc
CFLAGS  := -Wall -Wextra -O2 -std=gnu11
LDFLAGS :=
DESTDIR ?= $(HOME)/bin

TARGET  := srum_decode

.PHONY: all install clean
all: $(TARGET)

$(TARGET): $(TARGET).c
	$(CC) $(CFLAGS) -o $@ $< $(LDFLAGS)

install: all
	@mkdir -p $(DESTDIR)
	install -m 0755 $(TARGET) $(DESTDIR)/

clean:
	rm -f $(TARGET)
