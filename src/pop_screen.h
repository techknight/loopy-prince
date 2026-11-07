// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The composed frame's shape, shared by the core, the Loopy backend and the
// host harness: rendering conventions, not VDP properties.
//
// The original draws 320x200. The Loopy shows 256 columns, so the port
// drops every fifth source column (x % 5 == 4) at extraction time -- the
// user's decision of 2026-09-14, DIFFERENCES.md "Screen" -- and composes a
// 256x200 frame that the backend centres in the 224-line field.
//

#ifndef POP_SCREEN_H_INCLUDED
#define POP_SCREEN_H_INCLUDED

#define POP_SRC_W 320
#define POP_SRC_H 200

#define POP_SCREEN_W 256
#define POP_SCREEN_H 200

// The play surface (DS:1098, 320x192): the rows the room drawer clears
// and paints; the hit points live in the 8 rows below it.
#define POP_PLAY_H 192

// The 4:5 column map: source column x lands at POP_DROP5_X(x) when it is
// kept, and the columns 4, 9, 14, ... are the dropped ones.
#define POP_DROP5_X(x) ((x) - (x) / 5)

// The pixel loops run from work RAM on the console: the BIOS leaves the
// cartridge at two wait states, so an opcode fetched from ROM costs
// three bus cycles to work RAM's one (the sibling ports measured the
// leaf loops at half their time). The linker script carries .ramfunc
// inside .data; noinline keeps the loop out of its ROM caller.
#if defined(__sh__) && !defined(POP_HOST)
#define POP_RAMLEAF __attribute__((section(".ramfunc"), noinline))
// The hottest leaves, in the CPU's own 1 KB instead (tools/loopy.ld, .onchip).
// Work RAM's rows are 1 KB and every access to another row reopens it, so a
// loop running from work RAM that also touches work RAM pays on nearly every
// instruction: 6.65 cycles an instruction against 1.90 from on-chip RAM on a
// console (Loopy Attorney's BENCH=mem). A fill must stay a loop here, not
// become a call to memset in the cartridge. tools/lp_cost.py says what a
// routine is worth before it takes any of the room.
#define POP_ONCHIP __attribute__((section(".onchip.text"), noinline, \
                                  optimize("no-tree-loop-distribute-patterns")))
#define POP_ONCHIP_DATA __attribute__((section(".onchip.data")))
#else
#define POP_RAMLEAF
#define POP_ONCHIP
#define POP_ONCHIP_DATA
#endif
#define POP_DROP5_DROPPED(x) ((x) % 5 == 4)

// Palette slots in the 8bpp frame. Index 0 is not a colour on the Loopy's
// bitmap layer (a zero pixel shows the backdrop), so the level palette's
// colour 0 is mirrored into BACKDROP_A by the backend.
#define POP_SLOT_LEVEL 0       // 0..15: the level's 16-colour VGA palette

#endif
