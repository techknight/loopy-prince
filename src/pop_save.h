// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The two files the original keeps beside it (notes/docs/save.md):
// PRINCE.SAV, the game saved with Ctrl-G on levels 3..13 (1000:1F13:
// the minutes and frames left, the level, the hit points; 1000:1FF3
// loads it from the title, Ctrl-L) and PRINCE.HOF, the hall of fame
// (1000:38DB reads, 3886 writes: the count, then six entries of a name
// and the time left). The bytes are the files' (little-endian words);
// the platform keeps them in the cart's SRAM, the host in memory.
//

#ifndef POP_SAVE_H
#define POP_SAVE_H

#include <stdint.h>

#define POP_SAVE_BYTES   8      // PRINCE.SAV: [516E] [5172] [10B0] [4806]
#define POP_HOF_MAX      6
#define POP_HOF_NAME     25     // DS:5A8A: 0x19 bytes of name, the typed limit 0x18
#define POP_HOF_ENTRY    29     // + minutes (u16) + frames (u16)
#define POP_HOF_BYTES    (2 + POP_HOF_MAX * POP_HOF_ENTRY)

typedef struct {
	char name[POP_HOF_NAME];
	int16_t minutes, frames;    // +0x19, +0x1B: the time left
} pop_hof_entry_t;

extern int16_t pop_hof_count;               // [4258]
extern pop_hof_entry_t pop_hof[POP_HOF_MAX];    // DS:5A8A

// The platform's storage: `what` 0 the save game (POP_SAVE_BYTES), 1 the
// hall of fame (POP_HOF_BYTES). Read gives 1 when a block of that length
// is there.
int pop_storage_read(int what, void *dst, int len);
void pop_storage_write(int what, const void *src, int len);

void save_game_1f13(void);                  // 1000:1F13: the file and "GAME SAVED"
int load_game(void);                        // 1000:1FF3: 1 when loaded (start_level_arg, the time, the hit points)
int pop_saved_level(void);                  // the port's: the saved game's level, 0 for none
void pop_hof_load(void);                    // 1000:38DB
void pop_hof_store(void);                   // 1000:3886
int pop_hof_rank(void);                     // 1000:333A's search: the rank the time left earns (6: none)
void pop_hof_insert(int rank);              // 1000:333A: the entries below shift down, the new one takes the time
void pop_hof_draw(void);                    // 1000:3803: the entries in their rects (DS:0EA4)
void pop_hof_name_draw(int rank, const char *name);   // 1000:3932: a name with its shadow
void pop_hof_time(char *out, int minutes, int frames); // DS:0F2F "%d:%02d" of (minutes - 1, frames / 12)

#endif
