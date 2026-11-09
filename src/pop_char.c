// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// See pop_char.h. Each routine is the original's, cited by address;
// the order of every read and write is kept so the state matches the
// running game byte for byte (notes/docs/kid.md).
//

#include <string.h>
#include <stdlib.h>
#include <stdio.h>

#include "pop_char.h"
#include "pop_vars.h"
#include "pop_room.h"
#include "pop_seqtbl.h"
#include "pop_tables.h"
#include "pop_objects.h"
#include "pop_kid.h"
#include "pop_todo.h"

pop_char_t Char, Kid, Guard, Opp;
uint32_t rng_draws;
pop_frame_t cur_frame;
uint8_t x_in_col;

// ---------------------------------------------------------------------------
// Record copies
// ---------------------------------------------------------------------------

void kid_to_char(void)     { Char = Kid; }        // 1000:7597
void guard_to_char(void)   { Char = Guard; }      // 1000:75C1
void char_to_kid(void)     { Kid = Char; }        // 1000:75AC
void char_to_guard(void)   { Guard = Char; }      // 1000:75D6

void load_kid(void)        // 1000:75EB
{
	kid_to_char();
	Opp = Guard;
}

void load_guard(void)      // 1000:761D
{
	guard_to_char();
	Opp = Kid;
}

// ---------------------------------------------------------------------------
// Rooms and tiles
// ---------------------------------------------------------------------------

// A room number outside the level (the collision scans keep -1 for
// columns not scanned, and stale flags can send 1000:5F1F to look a tile
// up there): the original then reads the bytes before its level record
// (sound pointers) as tiles; the port reads a blank room. The odds that
// the original's garbage names a closed chomper are what this deviates
// by (DIFFERENCES.md "Not confirmed").
static uint8_t blank_tiles[POP_TILES], blank_mods[POP_TILES];

static int room_ok(int room)
{
	return room >= 1 && room <= POP_ROOMS;
}

// room_select 1000:BED8: the tile and modifier arrays of a room.
void room_select(int room)
{
	selected_room = (int16_t) room;
	if (room != 0) {
		if (room_ok(room)) {
			cur_tiles = pop_level.tiles[room];
			cur_mods = pop_level.mods[room];
		} else {
			memset(blank_tiles, 0, sizeof blank_tiles);
			memset(blank_mods, 0, sizeof blank_mods);
			cur_tiles = blank_tiles;
			cur_mods = blank_mods;
		}
	}
}

static int link_of(int room, int dir)
{
	return room_ok(room) ? pop_level.links[room][dir] : 0;
}

// room_normalise_pos 1000:71A5: tile_col / tile_row outside the room ->
// the neighbour through the links (recursing until inside).
int room_normalise_pos(void)
{
	if (tile_col < 0) {
		tile_col += 10;
		if (tile_room != 0)
			tile_room = (int16_t) link_of(tile_room, 0);
	} else if (tile_col < 10) {
		if (tile_row < 0) {
			tile_row += 3;
			if (tile_room != 0)
				tile_room = (int16_t) link_of(tile_room, 2);
		} else if (tile_row < 3) {
			return tile_room;
		} else {
			tile_row -= 3;
			if (tile_room != 0)
				tile_room = (int16_t) link_of(tile_room, 3);
		}
	} else {
		tile_col -= 10;
		if (tile_room != 0)
			tile_room = (int16_t) link_of(tile_room, 1);
	}
	room_normalise_pos();
	return tile_room;
}

// room_neighbours 1000:A101: the rooms around drawn_room.
void room_neighbours(void)
{
	room_BR = 0;
	room_BL = 0;
	room_AR = 0;
	room_AL = 0;
	if (drawn_room == 0) {
		room_B = 0;
		room_A = 0;
		room_R = 0;
		room_L = 0;
		return;
	}
	room_select(drawn_room);
	room_L = pop_level.links[drawn_room][0];
	room_R = pop_level.links[drawn_room][1];
	room_A = pop_level.links[drawn_room][2];
	room_B = pop_level.links[drawn_room][3];
	if (room_A == 0) {
		if (room_L != 0)
			room_AL = pop_level.links[room_L][2];
		if (room_R != 0)
			room_AR = pop_level.links[room_R][2];
	} else {
		room_AL = pop_level.links[room_A][0];
		room_AR = pop_level.links[room_A][1];
	}
	if (room_B == 0) {
		if (room_L != 0)
			room_BL = pop_level.links[room_L][3];
		if (room_R != 0)
			room_BR = pop_level.links[room_R][3];
	} else {
		room_BL = pop_level.links[room_B][0];
		room_BR = pop_level.links[room_B][1];
	}
}

// get_tile 1000:714E: the type of (row, col) of a room, following the
// links out of the room; 0x14 (wall) outside every room.
int tile_get(int row, int col, int room)
{
	tile_room = (int16_t) room;
	tile_col = (int16_t) col;
	tile_row = (int16_t) row;
	tile_room = (int16_t) room_normalise_pos();
	if (tile_room == 0) {
		tile_type = 0x14;
	} else {
		room_select(tile_room);
		tile_index = (uint8_t) (pop_row_tilebase[tile_row] + tile_col);
		tile_type = (int8_t) (cur_tiles[tile_index] & 0x1F);
	}
	return tile_type;
}

// 1000:7770: 0 for empty, bigpillar top, tapestry top, wall and the
// lattice pieces (the types with nothing to stand on).
int tile_has_floor(int t)
{
	if (t != 9) {
		if (t < 10) {
			if (t != 0)
				return 1;
		} else if (t != 0xC && t != 0x14) {
			if (t < 0x1A)
				return 1;
			if (t > 0x1D)
				return 1;
		}
	}
	return 0;
}

// 1000:8117: which edge table entry a blocking tile uses.
int tile_edge_class(int t)
{
	if (t == 4 || t == 7 || t == 0xC)
		return 1;
	if (t == 0xD)
		return 2;
	if (t == 0x12)
		return 3;
	if (t == 0x14)
		return 4;
	return 0;
}

int tile_at_feet(void)      // 1000:7855
{
	return tile_get(Char.curr_row, Char.curr_col, Char.room);
}

int tile_above(void)        // 1000:8159
{
	int8_t room = (int8_t) Char.room, col = Char.curr_col, row = Char.curr_row;

	row_above = (int8_t) (row - 1);
	return tile_get((int8_t) (row - 1), col, room);
}

int tile_in_front(void)     // 1000:7C54
{
	int8_t room = (int8_t) Char.room;

	col_front = (int8_t) (pop_dir_front[Char.direction + 1] + Char.curr_col);
	return tile_get(Char.curr_row, col_front, room);
}

int tile_behind(void)       // 1000:7CAE
{
	int8_t room = (int8_t) Char.room;

	col_behind = (int8_t) (pop_dir_behind[Char.direction + 1] + Char.curr_col);
	return tile_get(Char.curr_row, col_behind, room);
}

// 1000:9F53: the looked-up spikes' modifier as a class: 1 armed / out
// (bit 7), 2 coming out (1..4), 0 otherwise (0 retracted, -1 none).
int spikes_state(void)
{
	int8_t m = (int8_t) cur_mods[tile_index];

	if (m != 0 && m != -1) {
		if (m < 0)
			return 1;
		if (m < 5)
			return 2;
	}
	return 0;
}

// ---------------------------------------------------------------------------
// Positions
// ---------------------------------------------------------------------------

// 1000:735B
int x_facing(int dx)
{
	// the whole sum (AX), not a byte: off the room's left edge the foot's
	// x goes negative and its column comes from before 7538's table (the
	// callers that set Char.x keep the byte themselves)
	if (Char.direction < 0)
		dx = -dx;
	return dx + Char.x;
}

// The byte at DS:23B0 + off, from the tables that lie there in the
// original, one after another: y_land (DS:23B0, 4 words), x -> column
// (DS:23B8), x -> x within the column (DS:24B8), col_to_x (DS:25B8, 20
// bytes). Outside them: 0 (not modelled).
static uint8_t ds_23b0(int off)
{
	if (off < 0)
		return 0;
	if (off < 8)
		return (uint8_t) ((uint16_t) pop_y_land[off / 2] >> ((off & 1) * 8));
	off -= 8;
	if (off < 256)
		return (uint8_t) pop_x_to_col[off];
	off -= 256;
	if (off < 256)
		return pop_x_in_col[off];
	off -= 256;
	if (off < 20)
		return pop_col_to_x[off];
	return 0;
}

// 1000:7538 through 1000:7526 (x - 7)
// 1000:7538: the column of a 280-grid x read straight from the tables
// (DS:23B8, and DS:24B8 into [4814]); 1000:7526 is the same 7 to the
// left. The original indexes them with the whole x, so an x off either end
// reads the neighbouring tables: a guard leaving at x 2 (x - 7 = -5) gets
// DS:23B3, y_land's high byte, 0 (level 4 of the whole-game run; the port
// had wrapped to the table's end, 13).
int col_at_7538(int x)
{
	x_in_col = ds_23b0(8 + 256 + x);
	return (int8_t) ds_23b0(8 + x);
}

int x_to_col(int x)         // 1000:7526
{
	return col_at_7538(x - 7);
}

int char_foot_x(void)       // 1000:733D
{
	return x_facing((int8_t) (cur_frame.dx - (cur_frame.flags & 0x1F)));
}

int dist_to_col_front(int x)    // 1000:7CDC
{
	int v;

	x_to_col(x);
	v = x_in_col;
	if (Char.direction == 0)
		v = 0xD - v;
	return v;
}

int char_dist_to_front(void)    // 1000:7CD2
{
	return dist_to_col_front(char_foot_x());
}

// ---------------------------------------------------------------------------
// Sequences and frames
// ---------------------------------------------------------------------------

void seq_start(int id)      // 1000:627E
{
	Char.curr_seq = pop_seq_start[id];
}

// 1000:72A2: cur_frame from Char.frame and Char.charid.
void frame_load(void)
{
	unsigned f = Char.frame;
	int off = 0;
	int8_t id = (int8_t) Char.charid;
	const uint8_t *src;
	static const uint8_t blank[5];

	if (id == 2) {
guard:
		if (f > 0x65 && f < 0x6B)
			off = 0x46;
		// a frame outside the table's reach (a stale record) reads the
		// bytes after it in the original; the port reads nothing
		if (f + off < POP_FRAMES_GUARD_FIRST || f + off - POP_FRAMES_GUARD_FIRST >= (unsigned) (sizeof pop_frames_guard / 5))
			src = blank;
		else
			src = pop_frames_guard[f + off - POP_FRAMES_GUARD_FIRST];
	} else if (id < 3) {
		if (id != 0) {
			if (id != 1)
				return;
			if (f > 0x95 && f < 0xBE) {
				src = pop_frames_guard[f - POP_FRAMES_GUARD_FIRST];
				goto copy;
			}
		}
		src = f < sizeof pop_frames_kid / 5 ? pop_frames_kid[f] : blank;
	} else {
		if (id == 4)
			goto guard;
		if (id < 5)
			return;
		if (id < 7) {
			src = f < sizeof pop_frames_other / 5 ? pop_frames_other[f] : blank;
			goto copy;
		}
		if (id != 0x18)
			return;
		src = f < sizeof pop_frames_kid / 5 ? pop_frames_kid[f] : blank;
	}
copy:
	memcpy(&cur_frame, src, 5);
}

void char_col_update(void)  // 1000:7295
{
	Char.curr_col = (int8_t) x_to_col(char_foot_x());
}

void frame_and_col(void)    // 1000:728C
{
	frame_load();
	char_col_update();
}

// 1000:99B1: a loose floor the character stepped on starts shaking.
void loose_shake(void)
{
	if ((int8_t) cur_mods[tile_index] == 0 && current_level != 0xD) {
		cur_mods[tile_index] = 0x80;
		trob_add(1, tile_index, tile_room);          // 1000:9457
	}
}

// 1000:99DD: every loose floor of a row of a room shakes.
void loose_row_shake(int row, int room)
{
	int col;

	for (col = 0; col < 10; ++col)
		if (tile_get(row, col, room) == 0xB)
			loose_shake();
}

// 1000:9997: the next chomper's phase: three less, or seven more once
// below six (0xF, 0xC, 9, 6, 3, 0xA, 7, 4, 1, 8, ...).
static uint8_t chomper_phase_9997(uint8_t v)
{
	uint8_t d = (uint8_t) (v - 3);

	return d < 6 ? (uint8_t) (v + 7) : d;
}

// 1000:92A4: a chomper at rest (modifier 0, or past its fifth frame)
// takes the phase and a trob.
static void chomper_start_92a4(uint8_t mod, int tile, int room)
{
	if (cur_mods[tile] == 0 || cur_mods[tile] > 5) {
		cur_mods[tile] = mod;
		trob_add(1, tile, room);
	}
}

// 1000:9910: the chompers of the character's row start their cycles
// when it arrives on the row (a room entered, a landing, a climb), each
// three steps behind the one before.
void chompers_start_9910(void)
{
	uint8_t phase = 0xF;
	int i, tile;

	if ((uint8_t) Char.curr_row >= 3)
		return;
	room_select((int8_t) Char.room);
	tile = pop_row_tilebase[Char.curr_row];
	for (i = 0; i < 10; ++i, ++tile) {
		tile_cur_load(tile);
		if (tile_cur_type == 0x12 && ((tile_cur_mod & 0x7F) == 0 || (tile_cur_mod & 0x7F) > 5)) {
			chomper_start_92a4((uint8_t) (phase | (tile_cur_mod & 0x80)), tile, (int8_t) Char.room);
			phase = chomper_phase_9997(phase);
		}
	}
}

// The sequence interpreter 1000:739C.
void seq_step(void)
{
	for (;;) {
		uint8_t b = pop_seq_code[Char.curr_seq++];

		switch (b) {
		case 0xF1:
			++next_level;
			break;
		case 0xF2: {
			int8_t n = (int8_t) pop_seq_code[Char.curr_seq++];
			int id;

			if (n != 0) {
				if (n == 1) {
					id = 0x17;
				} else if (n == 2) {
					id = 8;
				} else if (n == 3) {
					id = 0x12;
				} else {
					if (n != 4 || sound_flag_3188 == 0)
						break;
					if (current_level == 4) {
						id = 0x20;
					} else {
						if (current_level == 0xD || current_level == 0xF)
							break;
						id = 0x29;
					}
					sound_request(id);
					break;
				}
				sound_request(id);
			}
			sound_flag_456e = 1;
			break;
		}
		case 0xF3:
			if (pop_seq_code[Char.curr_seq++] == 1)
				potion_effect();                // 1000:85B7
			break;
		case 0xF4:
			knock = -1;
			break;
		case 0xF5:
			knock = 1;
			break;
		case 0xF6:
			break;
		case 0xF7:
			if (leveldoor_open == 0) {
				Char.curr_seq += 2;
				break;
			}
			/* fall through */
		case 0xFF:
			Char.curr_seq = (uint16_t) (pop_seq_code[Char.curr_seq] | (pop_seq_code[Char.curr_seq + 1] << 8));
			break;
		case 0xF8:
			Char.fall_x = (int8_t) pop_seq_code[Char.curr_seq++];
			Char.fall_y = (int8_t) pop_seq_code[Char.curr_seq++];
			break;
		case 0xF9:
			Char.action = pop_seq_code[Char.curr_seq++];
			break;
		case 0xFA:
			Char.y = (uint8_t) (Char.y + (int8_t) pop_seq_code[Char.curr_seq++]);
			break;
		case 0xFB:
			Char.x = (uint8_t) x_facing((int8_t) pop_seq_code[Char.curr_seq++]);
			break;
		case 0xFC:
			++Char.curr_row;                        // 1000:89FB
			chompers_start_9910();                     // 1000:9910
			break;
		case 0xFD:
			--Char.curr_row;
			chompers_start_9910();
			break;
		case 0xFE:
			Char.direction = (int8_t) ~Char.direction;
			break;
		default:
			Char.frame = b;
			if ((int8_t) b == -0x47)
				Char.frame = 0xB9;
			return;
		}
	}
}

// ---------------------------------------------------------------------------
// The random numbers
// ---------------------------------------------------------------------------

// prandom 1CC8:0406: the C runtime's rand over the 32-bit seed at
// DS:4280 (seed * 214013 + 2531011, the high word modulo n + 1). The
// first call of a run seeds from the clock ([2A54] clear); the room
// drawer and the level start seed it themselves (pop_room.c), so the
// clock seed only ever covers what runs before the first room is drawn.
int prandom(int n)
{
	if (rng_seeded == 0) {
		rng_seed = rng_clock_seed();
		rng_seeded = 1;
	}
	rng_seed = rng_seed * 214013u + 2531011u;
	++rng_draws;
#ifdef POP_HOST
	if (getenv("POP_TRACE_RNG"))
		fprintf(stderr, "rng %p\n", __builtin_return_address(0));
#endif
	return (int) (((rng_seed >> 16) & 0xFFFF) % (uint32_t) (n + 1));
}

// ---------------------------------------------------------------------------
// Sound and damage
// ---------------------------------------------------------------------------

// 1000:1480: the sound of the frame is the highest priority asked for
// (a lower number wins), among the sounds present.
void sound_request(int id)
{
	if ((sound_pending < 0 || pop_sound_prio[id] <= pop_sound_prio[sound_pending])
	    && (pop_sound_flag[id] != 0 || sound_loaded(id)))
		sound_pending = (int16_t) id;
}

// 1000:7805: amount off the current character's hit points through the
// frame's delta ([61E0] the kid's, [4E36] the guard's); 1 when it kills.
int take_damage(int amount)
{
	if (Char.charid == 0) {
		if (amount < kid_hp) {
			kid_hp_delta = (int16_t) -amount;
			return 0;
		}
		kid_hp_delta = (int16_t) -kid_hp;
	} else {
		if (amount < guard_hp) {
			guard_hp_delta = (int16_t) -amount;
			return 0;
		}
		guard_hp_delta = (int16_t) -guard_hp;
	}
	return 1;
}
