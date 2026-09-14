// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The character record, the sequence interpreter and the frame
// definitions (notes/docs/kid.md), and the position and collision
// helpers every character routine uses.
//

#ifndef POP_CHAR_H
#define POP_CHAR_H

#include <stdint.h>

// The 16-byte record at DS:3F1E (Char), copied to and from the kid's
// (DS:4556) and the guard's (DS:44D6); Opp (DS:4F70) is the other one.
typedef struct {
	uint8_t frame;          // +0
	uint8_t x;              // +1
	uint8_t y;              // +2
	int8_t direction;       // +3: 0 right, -1 left; 0x56 in the guard's = no guard
	int8_t curr_col;        // +4
	int8_t curr_row;        // +5
	uint8_t action;         // +6
	int8_t fall_x;          // +7
	int8_t fall_y;          // +8
	uint8_t room;           // +9
	uint8_t repeat;         // +A
	uint8_t charid;         // +B: 0 kid, 1 shadow, 2 guard, 4 skeleton, 5/6, 0x18 mouse
	uint8_t sword;          // +C: 0 sheathed, 2 drawn
	int8_t alive;           // +D: -1 alive; 0.. the death stages
	uint16_t curr_seq;      // +E: offset into pop_seq_code
} pop_char_t;

extern pop_char_t Char, Kid, Guard, Opp;

#define DIR_RIGHT 0
#define DIR_LEFT  (-1)
#define NO_GUARD  0x56

// The current frame's definition (DS:677C..6780, 1000:72A2).
typedef struct {
	uint8_t image, sword, dx, dy, flags;
} pop_frame_t;
extern pop_frame_t cur_frame;
extern uint8_t x_in_col;                // [4814] 1000:7538

// Record copies.
void kid_to_char(void);                 // 1000:7597
void guard_to_char(void);               // 1000:75C1
void char_to_kid(void);                 // 1000:75AC
void char_to_guard(void);               // 1000:75D6
void load_kid(void);                    // 1000:75EB: kid to Char, guard to Opp
void load_guard(void);                  // 1000:761D: guard to Char, kid to Opp

// Sequences.
void seq_start(int id);                 // 1000:627E
void seq_step(void);                    // 1000:739C: run the bytecode to the next frame
void frame_load(void);                  // 1000:72A2: cur_frame from Char
void char_col_update(void);             // 1000:7295: curr_col from the frame's foot
void frame_and_col(void);               // 1000:728C

// Positions.
int x_facing(int dx);                   // 1000:735B: Char.x + dx in the facing direction (as a byte)
int x_to_col(int x);
int col_at_7538(int x);                 // 1000:7538: without the 7                    // 1000:7526: the column of x (x_in_col set)
int char_foot_x(void);                  // 1000:733D
int dist_to_col_front(int x);           // 1000:7CDC: x's distance to its column's front edge (facing)
int char_dist_to_front(void);           // 1000:7CD2

// Tiles.
void room_select(int room);             // 1000:BED8
int room_normalise_pos(void);           // 1000:71A5
void room_neighbours(void);             // 1000:A101
int tile_get(int row, int col, int room);   // 1000:714E -> tile_type
int tile_has_floor(int type);           // 1000:7770: 0 for the types with nothing to stand on
int tile_edge_class(int type);          // 1000:8117: 1 wall/gate/doortop, 2 mirror, 3 chomper, 4 wall
int tile_at_feet(void);                 // 1000:7855
int tile_above(void);                   // 1000:8159
int tile_in_front(void);                // 1000:7C54
int tile_behind(void);                  // 1000:7CAE
int spikes_state(void);                 // 1000:9F53: the looked-up spikes' state class
void loose_shake(void);                 // 1000:99B1: the looked-up loose floor starts shaking
void loose_row_shake(int row, int room);    // 1000:99DD
void chompers_start_9910(void);         // 1000:9910: the chompers of the character's row start

// The random numbers (the C runtime's rand, seed [4280]).
int prandom(int n);                     // 1CC8:0406
uint32_t rng_clock_seed(void);          // the platform's clock, for the first call of a run
extern uint32_t rng_draws;              // how many draws so far (the host aligns replays with it)

// Sound and damage.
void sound_request(int id);             // 1000:1480
int sound_loaded(int id);               // 1000:1480's test of the resource pointer table DS:5084
int sound_playing(void);                // 1CC8:6723(0, 0): any of the three drivers busy
void sound_stop_all(void);              // 1CC8:667F
void sound_start(int id);               // 1CC8:6698 with the sound's resource: the platform plays it
void sound_volume(int v);               // 1CC8:66D5's effect on the drivers: 0 silent, 0xF full
int take_damage(int amount);            // 1000:7805: 1 when it kills

#endif
