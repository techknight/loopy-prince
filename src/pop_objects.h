// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The animated tiles ("trobs": 3-byte records, 1000:8A00), the falling
// floors ("mobs": 6-byte records, 1000:9A60), the door events (1000:9650)
// and the redraw bookkeeping they keep (notes/docs/objects.md).
//

#ifndef POP_OBJECTS_H
#define POP_OBJECTS_H

#include <stdint.h>

// The current tile of the trob / event routines (1000:9A3E).
extern uint8_t tile_cur_mod;            // [4524]
extern uint8_t tile_cur_type;           // [4EBD]

void tile_cur_load(int index);          // 1000:9A3E

// The redraw marks the trobs and the falling floors set for the frame
// drawer (the rest are pop_vars.h's).
extern uint8_t redraw_tiles_36a8[30];   // [36A8] 1000:9107: the tile's animated pieces
extern uint8_t redraw_tiles_60ee[30];   // [60EE] 1000:91BF: the tile's foreground

// Doors (the level record's two 256-byte tables, [4E58] / [4E5A]).
int door_state(int i);                  // 1000:95B3: doors2[i] & 0x1F
int door_state_set(int v, int i);       // 1000:95CA
int door_tile(int i);                   // 1000:95EF: doors1[i] & 0x1F
int door_more(int i);                   // 1000:9606: another entry follows
int door_room(int i);                   // 1000:9623

// Events.
void button_pressed(int door, int type, int with_sound);   // 1000:9650
void button_breaks(void);               // 1000:96D6
void torch_flicker_set(int8_t v);       // 1000:98D2
void spikes_trigger(int index, int room);       // 1000:92E0

int trob_find(void);                    // 1000:94C7

// Per frame.
void trobs_step(void);                  // 1000:8A00
void mobs_step(void);                   // 1000:9A60

// Room entry.
void room_tiles_entered(int index, int room, int type);    // 1000:9244 / 921B / 9279 by type

#endif
