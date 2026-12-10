# sb_decode — Windows ShellBags デコーダ（regf_decode 出力を受ける第2段）
CC      := gcc
CFLAGS  := -Wall -Wextra -O2 -std=c11
DESTDIR ?= $(HOME)/bin

TARGET  := sb_decode
SRCS    := main.c sb_input.c sb_item.c
OBJS    := $(SRCS:.c=.o)
HDRS    := $(wildcard *.h)

.PHONY: all install clean

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) -o $@ $^

%.o: %.c $(HDRS)
	$(CC) $(CFLAGS) -c $< -o $@

install: all
	@mkdir -p $(DESTDIR)
	install -m 0755 $(TARGET) $(DESTDIR)/

clean:
	rm -f $(TARGET) $(OBJS)
