# jl_appid — JumpList AppID(CRC-64)計算機(単一 .c = 単一バイナリ)
CC      := gcc
CFLAGS  := -Wall -Wextra -O2 -std=gnu11
LDFLAGS :=
DESTDIR ?= $(HOME)/bin

TARGET  := jl_appid

.PHONY: all install clean
all: $(TARGET)

$(TARGET): $(TARGET).c
	$(CC) $(CFLAGS) -o $@ $< $(LDFLAGS)

# ~/bin(PATH内)へコピー配備。DESTDIR で配備先を上書き可。
# appids.csv も同じ場所に置く(逆引き時にバイナリ横の appids.csv を参照するため)。
install: all
	@mkdir -p $(DESTDIR)
	install -m 0755 $(TARGET) $(DESTDIR)/
	install -m 0644 appids.csv $(DESTDIR)/

clean:
	rm -f $(TARGET)
