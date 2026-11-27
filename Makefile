GBDK ?= $(HOME)/.local/opt/gbdk
LCC  := $(GBDK)/bin/lcc
OUT  := zztris-chromatic.gbc

all: $(OUT)

# MBC5 + RAM + BATTERY (0x1B), 8KB SRAM (-Wm-ya1), CGB compatible (-Wm-yc), 64KB ROM (-Wm-yo4)
$(OUT): src/main.c src/data.h
	$(LCC) -Wm-yc -Wm-yt0x1B -Wm-ya1 -Wm-yo4 -Wm-yn"ZZTRIS" -o $(OUT) src/main.c

clean:
	rm -f $(OUT) *.o *.lst *.sym *.map *.ihx *.asm *.noi
