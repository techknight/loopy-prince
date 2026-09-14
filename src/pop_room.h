// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The level in memory and the room drawer (room_draw 1000:A1F1 and the
// tile drawers, notes/docs/room_draw.md and levels.md).
//

#ifndef POP_ROOM_H
#define POP_ROOM_H

#include <stdint.h>

#define POP_ROOMS 24
#define POP_TILES 30

// The level record as loaded to DS:5174 and fixed up (level_fixup_all
// 1000:BA03): tiles and modifiers by room (1-based), the door tables,
// the links (left, right, up, down), the start position, the guards.
typedef struct {
	uint8_t tiles[POP_ROOMS + 1][POP_TILES];    // [0] unused
	uint8_t mods[POP_ROOMS + 1][POP_TILES];
	uint8_t doors1[256];
	uint8_t doors2[256];
	uint8_t links[POP_ROOMS + 1][4];
	uint8_t rooms;
	uint8_t start_room, start_pos, start_dir;
	uint8_t guard[7][POP_ROOMS + 1];
	uint8_t number;                             // the level number
	uint8_t palace;                             // level_type[number]
} pop_level_t;

extern pop_level_t pop_level;

// Load level n from the generated records: the raw bytes into the
// structure, then the fix-up.
void pop_level_load(int n);

// Set the image slots for the level (load_level 1000:0E70: slot 6 the
// room set of the level's type with the level's patches, slot 7 its
// second set; game_init_data 1000:02FE: slot 1 PRINCE.DAT's set 150)
// and build the DAC as the game leaves it (notes/docs/room_draw.md
// "Palette banks"): 256 RGB555 entries.
void pop_level_slots(void);
extern uint16_t pop_dac[256];
void pop_dac_bank0_ega(void);           // bank 0: the BIOS's EGA colours

// Compose room r of the loaded level into pop_canvas as 1000:4FF3 draws
// it afresh (static: objects at their loaded states, no characters): the
// play area cleared, every tile queued, the redraw marks cleared
// (1000:9507), the lists flushed.
void pop_room_draw(int r, int clear);   // 1000:4FF3(clear): the play area cleared first only on a room change and at a level's start

// The tile scan of a frame (1000:BBD2): the marked tiles' pieces into
// the lists, each mark consumed, with the objects hook (1000:C033) called
// for the objects of no tile, of each tile as it is reached, and of the
// row above, in that order.
void pop_room_scan_marked(int r);
extern void (*pop_room_objects_hook)(int tile);
void pop_room_marks_clear(void);        // 1000:9507

#endif
