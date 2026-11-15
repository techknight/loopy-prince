# Prince of Persia for the Casio Loopy
#
# A port of Broderbund's Prince of Persia (MS-DOS, v1.3, 1992) to the Casio
# Loopy. Game data, art, levels and music are extracted at build time from
# the user's own copy of the DOS game; nothing from it lives in this
# repository.
#
# Produces:
#   LoopyPrince.bin               - native big-endian (LoopyMSE, Floopy Drive)
#   LoopyPrince-little-endian.bin - little-endian 16-bit words (MAME)
#   obj/LoopyPrince.elf           - the same with its debug info
# scripts/build.sh with no arguments also files the two ROMs under
# release/ by their No-Intro name.
#
# Layout follows Kasami's loopy-homebrew-template: boot/ is the SH-1
# startup and vector table, platform/ is the Casio Loopy backend (with the
# sound library in platform/lps/), and src/ is the game core -- kept free
# of any hardware dependency so host/ can build the same sources natively
# for debugging and regression testing (Makefile.host).

# Cart battery-backed save RAM (the original's PRINCE.SAV record).
SRAMSIZE  = 8K
STACKSIZE = 8K
ROMSIZE   = 4M

# SuperH cross-compiler, from the Wonderful Toolchain:
#   make WONDERFUL_TOOLCHAIN=$HOME/wonderful
# Also required: python3 (ROM checksum fixer, the extractor) and dd.
WONDERFUL_TOOLCHAIN ?= /opt/wonderful
TOOLBIN ?= $(WONDERFUL_TOOLCHAIN)/toolchain/gcc-sh-elf/bin/
PREFIX  ?= sh-elf-
CC  = $(TOOLBIN)$(PREFIX)gcc
OBJ = $(TOOLBIN)$(PREFIX)objcopy

FIXROM = /usr/bin/env python3 ./tools/fixrom.py

OBJDIR = ./obj
ROM    = ./LoopyPrince.bin
ROMSWP = ./LoopyPrince-little-endian.bin
# Carries the DWARF info for debugging; kept in obj/, out of players' way.
ELF    = $(OBJDIR)/LoopyPrince.elf

LDSCRIPT = ./tools/loopy.ld

SRCS_S = $(wildcard boot/*.s) $(GEN_ASM)

# platform/ holds the Loopy backend, platform/lps/ the sound library (the
# MIDI driver, sequencer and effect engine).
SRCS_C = $(wildcard boot/*.c) $(wildcard platform/*.c) $(wildcard platform/lps/*.c) $(wildcard src/*.c) $(GEN_C)

OBJS = $(patsubst %.s,$(OBJDIR)/%.o,$(SRCS_S)) \
       $(patsubst %.c,$(OBJDIR)/%.o,$(SRCS_C))

OPTIMIZE = -O2

INCLUDES = -Iinclude -Iplatform -Iplatform/lps -Isrc -Isrc/pop_gen

CFLAGS  = $(OPTIMIZE) -g -gdwarf-4
# Extra flags from the command line, e.g. CFLAGS_EXTRA=-DLP_DEBUG_PICK for a
# diagnostic build.
CFLAGS += $(CFLAGS_EXTRA)
# -m1 selects the SH-1 ISA. -mrenesas is not optional: without it,
# __attribute__((interrupt_handler)) generates the wrong prologue, and the
# calling convention stops matching the BIOS.
CFLAGS += -m1 -mrenesas
CFLAGS += -MMD -MP
CFLAGS += -ffreestanding
CFLAGS += -falign-functions=4 -ffunction-sections -fdata-sections
CFLAGS += -fomit-frame-pointer -fno-asynchronous-unwind-tables -fno-unwind-tables
CFLAGS += $(INCLUDES)
CFLAGS += -DCASIO_LOOPY

# ---- Port switches (user decisions, 2026-09-14; DIFFERENCES.md). Each ships
# at its default.
#
# SFX: the synth has no PCM, so the game's digitised effects become MIDI
# gestures (`gestures`) or are dropped (`none`). Effects the original plays
# through the Adlib as MIDI stay MIDI either way.
SFX ?= gestures
CFLAGS += -DPOP_SFX_$(SFX)
# SPLASH: the Sticker Shock screen before the title (platform/lp_splash.c);
# 0 leaves it out.
SPLASH ?= 1
CFLAGS += -DLP_SPLASH=$(SPLASH)

# ---- Test and debug builds. None of these is a build to ship.
#
# AUTOPILOT=1 compiles a replay script into the cartridge and drives the
# game from it; LoopyMSE's synthesised input lands on a minority of frames.
# Implies TRACE. With LEVEL=N: the level starts as pophost trace starts it
# and plays src/pop_gen/lp_autopilot.h (tools/autopilot_gen.py KEYS SEED),
# leaving a record of every frame on the trace register for
# tools/autopilot_compare.py.
AUTOPILOT ?= 0
ifeq ($(AUTOPILOT),1)
CFLAGS += -DLP_AUTOPILOT -DLP_TRACE_BOOT
ifeq ($(wildcard src/pop_gen/lp_autopilot.h),)
$(error AUTOPILOT=1 needs src/pop_gen/lp_autopilot.h: run tools/autopilot_gen.py KEYS SEED first)
endif
endif
# PROFLOG=1 logs every game and cutscene frame's time into the cart's SRAM
# after the game's own blocks (platform/lp_proflog.c), for a console
# session with no serial cable: dump the SRAM and read it with
# tools/proflog.py. With FULLRUN=1 the cartridge plays the whole game by
# itself, and leaves the trace register (LoopyMSE's) alone.
PROFLOG ?= 0
ifeq ($(PROFLOG),1)
CFLAGS += -DLP_PROFLOG
endif
# FULLRUN=1 plays the whole game from the title from
# src/pop_gen/lp_fullrun.h (tools/fullrun_gen.py), each level's first frame
# starting from the seed the original's run of the same keys reached it
# with; a record of every frame on the trace register. Not with AUTOPILOT
# or LEVEL.
FULLRUN ?= 0
ifeq ($(FULLRUN),1)
ifeq ($(AUTOPILOT),1)
$(error FULLRUN=1 and AUTOPILOT=1 are separate builds)
endif
CFLAGS += -DLP_FULLRUN
ifneq ($(PROFLOG),1)
CFLAGS += -DLP_TRACE_BOOT
endif
ifeq ($(wildcard src/pop_gen/lp_fullrun.h),)
$(error FULLRUN=1 needs src/pop_gen/lp_fullrun.h: run tools/fullrun_gen.py DIR first)
endif
endif
# TRACE=1: boot checkpoint trace via a scratch VDP register (lp_platform.h).
TRACE ?= 0
ifeq ($(TRACE),1)
CFLAGS += -DLP_TRACE_BOOT
endif
# PROFILE=1: each frame's work against its budget, on the debug serial
# (platform/lp_scene_game.c).
PROFILE ?= 0
ifeq ($(PROFILE),1)
CFLAGS += -DLP_PROFILE -DLP_TRACE_BOOT
endif
# DIRTYTEST=1: after every restore the framebuffer must equal the backdrop
# outside the declared rectangles; a writer that did not declare its touch
# reddens the top rows.
DIRTYTEST ?= 0
ifeq ($(DIRTYTEST),1)
CFLAGS += -DLP_DIRTYTEST
endif
# PAGETEST=1 reads the VRAM page back after every blit; =2 withholds a
# band on purpose to prove the test can fail. BLITALL=1 sends every band.
PAGETEST ?= 0
ifeq ($(PAGETEST),1)
CFLAGS += -DLP_PAGETEST
endif
ifeq ($(PAGETEST),2)
CFLAGS += -DLP_PAGETEST -DLP_PAGETEST_FAULT
endif
BLITALL ?= 0
ifeq ($(BLITALL),1)
CFLAGS += -DLP_BLIT_ALL
endif
# SCENE= is the scene the ROM boots into; LEVEL= the level to start in
# (0: the title, its story and its demo, then level 1 -- the game as
# the original opens; N: straight into level N as Ctrl-A there would):
#   game      the game (M2..M5), the default
#   gallery   page through the extracted art (M1)
#   bringup   the video/sound test pattern
SCENE ?= game
LEVEL ?= 0
CFLAGS += -DLP_LEVEL=$(LEVEL)
ifneq ($(SCENE),)
CFLAGS += -DLP_SCENE_$(SCENE)
endif

# make cannot see changes to CFLAGS, so the active flag set is stamped into
# a sentinel every object depends on; its mtime bumps only when the set
# changes. (Pattern from LoopyDOOM.)
.DEFAULT_GOAL := all
FLAGSIG := SFX=$(SFX) SPLASH=$(SPLASH) AUTOPILOT=$(AUTOPILOT) FULLRUN=$(FULLRUN) PROFLOG=$(PROFLOG) TRACE=$(TRACE) PROFILE=$(PROFILE) DIRTYTEST=$(DIRTYTEST) PAGETEST=$(PAGETEST) BLITALL=$(BLITALL) OPTIMIZE=$(OPTIMIZE) SCENE=$(SCENE) LEVEL=$(LEVEL)
.PHONY: force
force:
$(OBJDIR)/.flags: force
	@mkdir -p $(OBJDIR)
	@printf '%s\n' '$(FLAGSIG)' | cmp -s - $@ 2>/dev/null || printf '%s\n' '$(FLAGSIG)' > $@

SIZEDEFS  = -Wl,--defsym=SRAMSIZE=$(SRAMSIZE)
SIZEDEFS += -Wl,--defsym=STACKSIZE=$(STACKSIZE)

LDFLAGS  = -nostartfiles -Wl,--gc-sections -Wl,--no-warn-rwx-segment
# A stray section silently vanishing is a very expensive bug on a machine
# with no MMU; make it a link error instead.
LDFLAGS += -Wl,--orphan-handling=error -Wl,--print-memory-usage
LDFLAGS += $(SIZEDEFS) -Wl,-T $(LDSCRIPT)

# picolibc supplies string/memory routines and malloc. The printf family
# comes from platform/lp_printf.c, not picolibc.
LIBS = -lc

# Assets extracted from the game at build time. The game is not in this
# repository and never may be, so these headers are generated, never
# committed -- tools/pop_files.py verifies every file by SHA-1 before
# anything reads it (set POP_DOS_DIR to the directory or zip holding the
# game; default ../resources). The headers depend on the flag sentinel, so
# a switch that changes extraction regenerates them.
GEN_DIR     = src/pop_gen
GEN_HEADERS = $(GEN_DIR)/pop_buildcfg.h $(GEN_DIR)/pop_levels.h $(GEN_DIR)/pop_tables.h $(GEN_DIR)/pop_seqtbl.h $(GEN_DIR)/pop_gfx.h $(GEN_DIR)/pop_audio.h $(GEN_DIR)/pop_audio_bake.h
GEN_ASM     = $(GEN_DIR)/pop_gfx_blob.s
GEN_C       = $(GEN_DIR)/pop_gfx.c $(GEN_DIR)/pop_tables.c $(GEN_DIR)/pop_seqtbl.c $(GEN_DIR)/pop_audio.c
GEN_TOOLS   = tools/extract_pop.py tools/pop_files.py tools/pop_manifest.json tools/pop_dat.py tools/pop_gfx.py tools/pop_levels.py tools/pop_tables.py tools/pop_seqtbl.py tools/pop_unpack.py tools/pop_emit_gfx.py

.PHONY: all clean rom dump gen version

all: rom

# The version the splash shows (platform/lp_splash.c): the newest v* tag in
# the git history, by tools/pop_version.py, which rewrites the header only
# when it changes. Taken in gen, in the source tree: the work copy
# scripts/build.sh builds in has no .git, and there the header already
# exists, so the rule below (for a tree that never ran gen) does not run.
GEN_VERSION = $(GEN_DIR)/pop_version.h
version:
	python3 tools/pop_version.py $(GEN_VERSION)
$(GEN_VERSION):
	python3 tools/pop_version.py $@

gen: version $(GEN_HEADERS)

$(GEN_HEADERS) $(GEN_ASM) $(GEN_C) &: $(GEN_TOOLS) $(OBJDIR)/.flags
	python3 tools/extract_pop.py

rom: $(ROM) $(ROMSWP)

$(OBJS): $(GEN_HEADERS) $(GEN_VERSION)

$(ELF): $(OBJS)
	$(CC) $(LDFLAGS) $^ $(LIBS) -o $@

$(ROM): $(ELF)
	$(OBJ) -O binary $< $@
	$(FIXROM) $@

# The little-endian image MAME takes: each 16-bit word's two bytes swapped.
$(ROMSWP): $(ROM)
	dd if=$< of=$@ conv=swab 2>/dev/null

$(OBJDIR)/%.o: %.s $(OBJDIR)/.flags
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJDIR)/%.o: %.c $(OBJDIR)/.flags
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

dump:
	@echo "size: $$(stat -c%s $(ROM)) bytes"
	@od -Ax -tx1 $(ROM) | head -2

clean:
	rm -rf $(OBJDIR) $(ROM) $(ROMSWP)

# The generated assets too (they are rebuilt from the game by `make gen`).
distclean: clean
	rm -rf $(GEN_DIR)

-include $(OBJS:.o=.d)
