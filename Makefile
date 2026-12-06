PROJECT_ROOT=./
BUILD_DIR=build
AS=/opt/amiga/bin/vasmm68k_mot
ASFLAGS= -Faout -DOSCOMPAT
CC=/opt/amiga/bin/m68k-amigaos-gcc
CXX=/opt/amiga/bin/m68k-amigaos-gcc
OBJS_NAMES=ptplayer.asm.o module.o modplayer.o debug.o system.o ilbmr.o asset_loader.o embedded_assets.o tiles.o animation.o keyboard_input.o joystick.o copper.o sprite.o bob.o sfx.o ball.o castle.o scores.o ai.o paddle.o title.o game.o crusader.o
OBJS=$(addprefix $(BUILD_DIR)/,$(OBJS_NAMES))
CFLAGS += -D__OSCOMPAT -DOSCOMPAT -I ../SDI/includes -m68000 -msoft-float -O2 -mcrt=nix13 -fomit-frame-pointer -msmall-code
LDFLAGS += -s
#CFLAGS += -I ../SDI/includes -O2 -noixemul -fomit-frame-pointer -lm

# Optimize non-hot UI/setup/I/O/data translation units for size (-Os)
# (hot game loop, dragon renderer, & decompressor stay at -O2 for 50 FPS on 7 MHz 68000)
SIZE_OPT_OBJS=$(addprefix $(BUILD_DIR)/,embedded_assets.o scores.o title.o sfx.o ilbmr.o module.o copper.o modplayer.o paddle.o debug.o)
$(SIZE_OPT_OBJS): CFLAGS += -Os

PYTHON ?= python3

.PHONY: all adf adf-ffs hd clean

all:	Crusader

adf:	Crusader
	$(PYTHON) build_adf.py --fs ofs --adf Crusader.adf

adf-ffs:	Crusader
	$(PYTHON) build_adf.py --fs ffs --adf Crusader.adf

hd:	Crusader
	$(PYTHON) build_adf.py --fs ofs --adf Crusader.adf --hd-dir Crusader_HD

Crusader:	$(OBJS)
	$(CXX) $(CFLAGS) $(LDFLAGS) -o $@ $^

$(BUILD_DIR)/%.asm.o:	$(PROJECT_ROOT)%.asm | $(BUILD_DIR)
	$(AS) $(ASFLAGS) -o $@ $<

$(BUILD_DIR)/%.o:	$(PROJECT_ROOT)%.cpp | $(BUILD_DIR)
	$(CXX) -c $(CFLAGS) $(CXXFLAGS) $(CPPFLAGS) -o $@ $<

$(BUILD_DIR)/%.o:	$(PROJECT_ROOT)%.c | $(BUILD_DIR)
	$(CC) -c $(CFLAGS) $(CPPFLAGS) -o $@ $<

$(BUILD_DIR):
	mkdir -p $@

clean:
	rm -fr Crusader Crusader.adf Crusader_HD Crusader_HD.lha $(BUILD_DIR)
