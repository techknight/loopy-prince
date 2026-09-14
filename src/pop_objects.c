// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// See pop_objects.h. Each routine is the original's, cited by address.
//

#include <string.h>

#include "pop_objects.h"
#include "pop_char.h"
#include "pop_kid.h"
#include "pop_vars.h"
#include "pop_room.h"
#include "pop_tables.h"
#include "pop_todo.h"

uint8_t tile_cur_mod, tile_cur_type;

// 1000:9A3E
void tile_cur_load(int index)
{
	tile_cur_mod = cur_mods[index];
	tile_cur_type = cur_tiles[index] & 0x1F;
}

// ---------------------------------------------------------------------------
// Doors
// ---------------------------------------------------------------------------

int door_state(int i)           // 1000:95B3
{
	return pop_level.doors2[i] & 0x1F;
}

int door_state_set(int v, int i)    // 1000:95CA
{
	pop_level.doors2[i] &= 0xE0;
	pop_level.doors2[i] |= (uint8_t) (v & 0x1F);
	return pop_level.doors2[i];
}

int door_tile(int i)            // 1000:95EF
{
	return pop_level.doors1[i] & 0x1F;
}

int door_more(int i)            // 1000:9606
{
	return (pop_level.doors1[i] & 0x80) == 0;
}

int door_room(int i)            // 1000:9623
{
	return ((pop_level.doors1[i] & 0x60) >> 5) + ((pop_level.doors2[i] & 0xE0) >> 3);
}

// ---------------------------------------------------------------------------
// Redraw bookkeeping (what the original repaints; the port's renderer
// reads the same marks to limit its work)
// ---------------------------------------------------------------------------

uint8_t redraw_tiles_36a8[30];          // [36A8] 1000:9107
uint8_t redraw_tiles_60ee[30];          // [60EE] 1000:91BF

// 1000:9107
static void redraw_mark_36a8(int flag, int index)
{
	if (index < 0x1E) {
		if (index < 0)
			redraw_tiles_neg[-(index + 1)] = (uint8_t) flag;
		else
			redraw_tiles_36a8[index] = (uint8_t) flag;
	}
}

// 1000:91BF
static void redraw_mark_60ee(int flag, int index)
{
	if (index < 0x1E && index >= 0)
		redraw_tiles_60ee[index] = (uint8_t) flag;
}

// 1000:8C58: the trob's tile as a screen tile index (0x1E = off screen;
// negative = the row above the screen).
static int trob_screen_index(void)
{
	unsigned i = trob_cur[0];

	if (trob_cur[1] == room_A) {
		if (i > 0x13 && i < 0x1E)
			return 0x13 - (int) i;
	} else if (trob_cur[1] == drawn_room) {
		return (int) i;
	}
	return 0x1E;
}

// 1000:8C9D: the tile to its right.
static int trob_screen_index_right(void)
{
	unsigned i = trob_cur[0];

	if (trob_cur[1] == drawn_room) {
		if (i % 10 != 9)
			return (int) i + 1;
	} else if (trob_cur[1] == room_L) {
		if (i % 10 == 9)
			return (int) i - 9;
	} else if (trob_cur[1] == room_A) {
		if (i > 0x13 && i < 0x1D)
			return 0x12 - (int) i;
	} else if (trob_cur[1] == room_AL && i == 0x1D) {
		return -1;
	}
	return 0x1E;
}

// 1000:8D2C: the tile below its right neighbour (as the drawer's order).
static int trob_screen_index_below_right(void)
{
	unsigned i = trob_cur[0];

	if (trob_cur[1] == drawn_room) {
		if (i % 10 != 9) {
			if (i < 10)
				return -((int) i + 2);
			return (int) i - 9;
		}
	} else if (trob_cur[1] == room_L) {
		if (i == 9)
			return -1;
		if (i % 10 == 9)
			return (int) i - 0x13;
	} else if (trob_cur[1] == room_B) {
		if (i < 9)
			return (int) i + 0x15;
	} else if (trob_cur[1] == room_BL && i == 9) {
		return 0x14;
	}
	return 0x1E;
}

// 1000:8C18
static void redraw_trob_and_right(void)
{
	int i = trob_screen_index();

	redraw_tile_mark(1, i);
	redraw_tile_timer(1, i);
	i = trob_screen_index_right();
	redraw_tile_mark(1, i);
	redraw_tile_timer(1, i);
}

static void redraw_prio_0x21(void)   { redraw_priority = 0x21; redraw_trob_and_right(); }  // 1000:8BC5
static void redraw_prio_0x11(void)   { redraw_priority = 0x11; redraw_trob_and_right(); }  // 1000:8BD0
static void redraw_prio_0x20(void)   { redraw_priority = 0x20; redraw_trob_and_right(); }  // 1000:8BDB

static void redraw_right_36a8(void)  { redraw_mark_36a8(1, trob_screen_index_right()); }   // 1000:8B7E
static void redraw_self_36a8(void)   { redraw_mark_36a8(1, trob_screen_index()); }         // 1000:8B8C

// 1000:8BE6
static void redraw_gate_tiles(void)
{
	int i = trob_screen_index_right();

	redraw_mark_36a8(1, i);
	redraw_mark_60ee(1, i);
	redraw_mark_36a8(1, trob_screen_index_below_right());
}

// 1000:8B9A
static void redraw_prio_0x3f(void)
{
	int i;

	redraw_priority = 0x3F;
	i = trob_screen_index();
	redraw_tile_mark(1, i);
	redraw_tile_timer(1, i);
}

// 1000:9D29: the falling floor's tile and the one after it.
static int redraw_mob_tiles(void)
{
	unsigned room = mob_cur[2];
	unsigned i;

	if (room == (unsigned) drawn_room) {
		redraw_priority = 0x20;
		redraw_tile_mark(1, tile_index);
		redraw_tile_timer(1, tile_index);
		i = tile_index + 1;
		room = i / 10;
		if (i % 10 < 10) {
			redraw_tile_mark(1, (int) i);
			redraw_tile_timer(1, (int) i);
		}
	}
	return (int) room;
}

// ---------------------------------------------------------------------------
// Events
// ---------------------------------------------------------------------------

// 1000:A066: a sound from the trob's tile, when it is on screen.
static void trob_sound(int id)
{
	unsigned i = trob_cur[0], room = trob_cur[1];
	int on = 0;

	if (current_level != 3 || room != 2) {
		if (room == (unsigned) room_L) {
			if (i % 10 != 9)
				goto done;
		} else {
			if (room != (unsigned) drawn_room || i % 10 == 9)
				goto done;
		}
	}
	on = 1;
done:
	if (on)
		sound_request(id);
}

// 1000:9329: a gate's answer to a button event.
static int gate_event(int type, int index)
{
	uint8_t m = cur_mods[index];

	if (type == 0xF) {
		if (m != 0xFF) {
			if (m < 0xBC) {
				cur_mods[index] = (uint8_t) ((m + 3) & 0xFC);
				return 1;
			}
			cur_mods[index] = 0xEE;
		}
	} else if (type == 0xE) {
		if (m < 0xBC)
			return 2;
		cur_mods[index] = 0xFF;
	} else if (m != 0) {
		return 3;
	}
	return -1;
}

// 1000:9396: what a door-list entry's tile does for a button of `type`.
static int door_event(int type, int index, int room, int tile)
{
	int r = -1;

	(void) room;
	if (tile == 4) {
		r = gate_event(type, index);
	} else if (tile == 0x10) {
		r = (int8_t) cur_mods[index] == 0 ? 1 : -1;
	}
	return r;
}

// 1000:93E2: walk a button's door list.
static void door_list_walk(int type, int i)
{
	int room, idx, r;

	do {
		if (pop_level.doors1[i] == 0xFF)     // sic: compared as a word against 0xFFFF, never true for a byte
			return;
		room = door_room(i);
		room_select(room);
		idx = door_tile(i);
		r = (int8_t) door_event(type, idx, room, cur_tiles[idx] & 0x1F);
		if (r >= 0)
			trob_add(r, idx, room);
		r = door_more(i);
		++i;
	} while (r != 0);
}

// 1000:9650: the button at tile_index (looked up already) is pressed:
// its door list runs, the button sinks.
void button_pressed(int door, int type, int with_sound)
{
	int st;

	tile_cur_load(tile_index);
	if (type == 0)
		type = tile_cur_type;
	if (door == -1)
		door = tile_cur_mod;
	st = door_state(door);
	if (st != 0x1F) {
		door_state_set(5, door);
		if (st < 2) {
			trob_add(1, tile_index, tile_room);
			redraw_prio_0x11();
			sound_flag_456e = 1;
			if (with_sound)
				sound_request(3);
		}
		door_list_walk(type, door);
	}
}

// 1000:96D6: the button under the character breaks (level 12's, and
// the stuck buttons).
void button_breaks(void)
{
	int type, door;

	tile_cur_load(tile_index);
	door = tile_cur_mod;
	type = tile_cur_type;
	if (tile_cur_type == 0xF) {
		cur_tiles[tile_index] = 1;
		cur_mods[tile_index] = 0;
		type = 0xE;
	} else {
		cur_tiles[tile_index] = 5;
	}
	button_pressed(door, type, 1);
}

// 1000:98D2
void torch_flicker_set(int8_t v)
{
	if ((cur_tiles[tile_index] & 0x20) == 0 && (int8_t) cur_mods[tile_index] < 1) {
		cur_mods[tile_index] = (uint8_t) v;
		trob_add(0, tile_index, tile_room);
		redraw_prio_0x20();
	}
}

// 1000:92E0: spikes under a character come out.
void spikes_trigger(int index, int room)
{
	int8_t m = (int8_t) cur_mods[index];

	if (m < 1) {
		if (m == 0) {
			trob_add(1, index, room);
			sound_request(0x31);
		} else if (m != -1) {
			cur_mods[index] = 0x8F;
		}
	}
}

// 1000:9244 / 1000:921B / 1000:9279: the tiles a room starts animating on entry.
void room_tiles_entered(int index, int room, int type)
{
	if (type == 0xA) {                          // 9244: a potion's bubble phase
		cur_mods[index] &= 0xE0;
		cur_mods[index] |= (uint8_t) (prandom(6) + 1);
	} else if (type == 0x13 || type == 0x1E) {  // 921B: a torch's flame
		cur_mods[index] = (uint8_t) prandom(8);
	} else {                                    // 9279: a sword's glint
		cur_mods[index] = (uint8_t) (prandom(0xFF) & 0x1F);
	}
	trob_add(1, index, room);
}

// ---------------------------------------------------------------------------
// Trobs
// ---------------------------------------------------------------------------

// 1000:94C7
int trob_find(void)
{
	int i;

	for (i = 0; i < trob_count; ++i)
		if (trobs[i][0] == trob_cur[0] && trobs[i][1] == trob_cur[1])
			return i;
	return -1;
}

// 1000:8B66: only in the drawn room, else the trob ends.
static int trob_in_drawn_room(void)
{
	if (trob_cur[1] != (unsigned) drawn_room)
		trob_cur[2] = 0xFF;
	return trob_cur[1] == (unsigned) drawn_room;
}

// 1000:9790
static void trob_done(void)
{
	trob_cur[2] = 0xFF;
	redraw_prio_0x20();
}

// 1000:8ED3: spikes
static void trob_spikes(void)
{
	if ((int8_t) trob_cur[2] >= 0) {
		if ((int8_t) tile_cur_mod == -1)
			return;
		if ((tile_cur_mod & 0x80) == 0) {
			++tile_cur_mod;
			if (tile_cur_mod == 5) {
				tile_cur_mod = 0x8F;
			} else if (tile_cur_mod == 9) {
				tile_cur_mod = 0;
				trob_cur[2] = 0xFF;
			}
		} else {
			--tile_cur_mod;
			if ((tile_cur_mod & 0x7F) != 0)
				return;
			tile_cur_mod = 6;
		}
	}
	redraw_prio_0x21();
}

// 1000:8FE3
static void gate_stop(void)
{
	trob_cur[2] = 0xFF;
	trob_sound(7);
}

// 1000:8F22: a gate
static void trob_gate(void)
{
	int8_t st = (int8_t) trob_cur[2];
	int id;

	if (st < 0)
		goto redraw;
	if (st > 2) {
		uint8_t speed, before;

		if (st < 8) {
			++st;
			trob_cur[2] = (uint8_t) st;
		}
		speed = pop_gate_speed[st];
		before = tile_cur_mod;
		tile_cur_mod = (uint8_t) (tile_cur_mod - speed);
		if (speed <= before)
			goto redraw;
		tile_cur_mod = 0;
		trob_cur[2] = 0xFF;
		id = 6;
		goto sound;
	}
	if ((int8_t) tile_cur_mod != -1) {
		tile_cur_mod = (uint8_t) (tile_cur_mod + pop_gate_open_speed[st]);
		if (st != 0) {
			if (tile_cur_mod < 0xBC) {
				if ((tile_cur_mod & 7) != 0)
					goto redraw;
				id = 5;
			} else {
				if (st > 1) {
					tile_cur_mod = 0xFF;
					goto stop;
				}
				tile_cur_mod = 0xEE;
				trob_cur[2] = 0;
				id = 7;
			}
sound:
			sound_request(id);
			goto redraw;
		}
		if (tile_cur_mod != 0) {
			if (tile_cur_mod < 0xBC && (tile_cur_mod & 3) == 3)
				trob_sound(4);
			goto redraw;
		}
	}
stop:
	gate_stop();
redraw:
	redraw_gate_tiles();
}

// 1000:9737: a pressed button rising
static void trob_button(void)
{
	if ((int8_t) trob_cur[2] >= 0) {
		int st = door_state(tile_cur_mod);

		door_state_set(st - 1, tile_cur_mod);
		if (st - 1 < 2) {
			trob_cur[2] = 0xFF;
			redraw_prio_0x11();
		}
	}
}

// 1000:90AA
static int potion_next(int v)
{
	++v;
	if (v > 7)
		v = 1;
	return v;
}

// 1000:8DE9: a potion's bubbles
static void trob_potion(void)
{
	if ((int8_t) trob_cur[2] >= 0) {
		if (trob_in_drawn_room()) {
			uint8_t hi = tile_cur_mod & 0xE0;

			tile_cur_mod = (uint8_t) (potion_next(tile_cur_mod & 0x1F) | hi);
			redraw_self_36a8();
		}
	}
}

// 1000:98B5: a loose floor leaves.
static int loose_leaves(int index)
{
	cur_tiles[index] = 0;
	return pop_loose_fallen_mod[current_level];
}

// 1000:9A0D
static void mob_add(void)
{
	if (mob_count > 0xD)
		pop_fatal("mobs");                  // 1CC8:0C40 with DS:28E4
	memcpy(mobs[mob_count++], mob_cur, 6);
}

// 1000:9852: the creak of a shaking loose floor (a different one each
// time; with a Sound Blaster the sample's rate is also varied).
static void loose_creak(int force)
{
	if (force || pop_loose_sound[tile_cur_mod & 0x7F] != 0) {
		int id;

		do {
			id = prandom(2) + 0x14;
		} while (id == last_creak);
		if (sound_mode_3187 & 1) {
			// With a Sound Blaster the sample's rate is varied: its header
			// (DS:5084's resource, +1) gets 0x2904 + rand(1000). The port
			// keeps the draw (the random sequence is the game's) and the
			// rate for the sound layer.
			creak_rate = (int16_t) (prandom(1000) + 0x2904);
			last_creak = (int16_t) id;
		}
		sound_request(id);
	}
}

// 1000:979A: a loose floor
static void trob_loose(void)
{
	int st = (int8_t) trob_cur[2];

	if (st >= 0) {
		++tile_cur_mod;
		if ((tile_cur_mod & 0x80) == 0) {
			if (tile_cur_mod > 10) {
				uint8_t room = trob_cur[1], idx = trob_cur[0];
				unsigned row = idx / 10;

				tile_cur_mod = (uint8_t) loose_leaves(idx);
				trob_cur[2] = 0xFF;
				mob_cur[0] = (uint8_t) ((idx % 10) << 2);
				mob_cur[1] = (uint8_t) pop_y_rows_2396[row + 1];
				mob_cur[2] = room;
				mob_cur[3] = 0;
				mob_cur[4] = 0;
				mob_cur[5] = (uint8_t) row;
				mob_add();
				goto done;
			}
			loose_creak(0);
		} else {
			if (current_level == 0xD)
				return;
			if (tile_cur_mod > 0x83) {
				tile_cur_mod = 0;
				trob_cur[2] = 0xFF;
			}
			loose_creak(tile_cur_mod == 0);
		}
	}
done:
	redraw_prio_0x20();
}

// 1000:8FF1: the exit door
static void trob_leveldoor(void)
{
	int id;

	if ((int8_t) trob_cur[2] < 0)
		goto redraw;
	if ((int8_t) trob_cur[2] < 3) {
		++tile_cur_mod;
		if (tile_cur_mod > 0x2A) {
			if (event_timer_4294 == 0 || event_timer_4294 == 2) {
				trob_cur[2] = 0xFF;
				sound_stop_all();
				event_timer_4294 = 1;
				if (current_level == 4) {       // the mirror appears
					tile_get(0, 4, 4);
					cur_tiles[tile_index] = 0xD;
				}
			}
			goto redraw;
		}
		leveldoor_sound_25fb = 0;
		id = 0xF;
	} else {
		uint8_t speed, before;

		++trob_cur[2];
		speed = pop_leveldoor_speed[trob_cur[2]];
		before = tile_cur_mod;
		tile_cur_mod = (uint8_t) (tile_cur_mod - speed);
		if (speed <= before) {
			if (trob_cur[2] != 4 || (sound_mode_3187 & 1) == 0)
				goto redraw;
			leveldoor_sound_25fb = 1;
			id = 0xF;
		} else {
			tile_cur_mod = 0;
			trob_cur[2] = 0xFF;
			id = 0xE;
		}
	}
	sound_request(id);
redraw:
	redraw_right_36a8();
}

// 1000:8E48: a chomper
static void trob_chomper(void)
{
	if ((int8_t) trob_cur[2] >= 0) {
		uint8_t m = tile_cur_mod;
		uint8_t hi = m & 0x80;
		uint8_t f = (uint8_t) ((m & 0x7F) + 1);

		if (f > 0xF)
			f = 1;
		tile_cur_mod = (uint8_t) (hi | f);
		if (f == 2)
			sound_request(0x2F);
		if ((trob_cur[1] != (unsigned) drawn_room || trob_cur[0] / 10 != (unsigned) Kid.curr_row
		     || (Kid.alive >= 0 && (m & 0x80) == 0)) && (tile_cur_mod & 0x7F) > 5)
			trob_cur[2] = 0xFF;
	}
	if ((tile_cur_mod & 0x7F) < 6)
		redraw_prio_0x3f();
}

// 1000:90CA
static int torch_next(int v)
{
	int r = prandom(0xFF);

	if (r != v) {
		if (r < 9)
			return r;
		r = v;
	}
	++r;
	if (r > 8)
		r = 0;
	return r;
}

// 1000:8DCF: a torch
static void trob_torch(void)
{
	if (trob_in_drawn_room()) {
		tile_cur_mod = (uint8_t) torch_next(tile_cur_mod);
		redraw_right_36a8();
	}
}

// 1000:8E25: a sword's glint
static void trob_sword(void)
{
	if (trob_in_drawn_room()) {
		if (--tile_cur_mod == 0)
			tile_cur_mod = (uint8_t) ((prandom(0xFF) & 0x3F) + 0x28);
		redraw_self_36a8();
	}
}

// 1000:8AAF: one trob's step.
static void trob_step(void)
{
	room_select(trob_cur[1]);
	tile_cur_load(trob_cur[0]);
	switch (tile_cur_type) {
	case 0:    trob_done(); break;
	case 2:    trob_spikes(); break;
	case 4:    trob_gate(); break;
	case 6:
	case 0xF:  trob_button(); break;
	case 0xA:  trob_potion(); break;
	case 0xB:  trob_loose(); break;
	case 0x10: trob_leveldoor(); break;
	case 0x12: trob_chomper(); break;
	case 0x13:
	case 0x1E: trob_torch(); break;
	case 0x16: trob_sword(); break;
	default:   trob_cur[2] = 0xFF; break;
	}
	cur_mods[trob_cur[0]] = tile_cur_mod;
}

// 1000:8A00
void trobs_step(void)
{
	int i, n = 0, any = 0;

	if (trob_count != 0) {
		for (i = 0; i < trob_count; ++i) {
			memcpy(trob_cur, trobs[i], 3);
			trob_step();
			trobs[i][2] = trob_cur[2];
			if ((int8_t) trob_cur[2] < 0)
				any = 1;
		}
		if (any) {
			for (i = 0; i < trob_count; ++i) {
				if ((int8_t) trobs[i][2] >= 0) {
					memcpy(trobs[n], trobs[i], 3);
					++n;
				}
			}
			trob_count = (int16_t) n;
		}
	}
}

// ---------------------------------------------------------------------------
// Mobs (falling floors)
// ---------------------------------------------------------------------------

// 1000:9D84: the floor passes into the row below.
static void mob_next_row(void)
{
	++mob_cur[5];
	if (mob_cur[5] > 2) {
		mob_cur[1] = (uint8_t) (mob_cur[1] + 0x40);
		mob_cur[5] = 0;
		mob_cur[2] = pop_level.links[mob_cur[2]][3];
	}
}

// 1000:9BE5: the floor lands: debris on the tile, buttons pressed.
static void mob_lands(void)
{
	int t = tile_get(mob_cur[5], mob_cur[0] >> 2, mob_cur[2]);
	int type = 0;

	if (t != 0xA) {
		if (t < 0xB) {
			if (t == 0)
				return;
			if (t < 3)
				goto debris;
			if (t != 6)
				return;
		} else {
			if (t != 0xF) {
				if (t != 0x13 && t != 0x1E)
					return;
				goto debris;
			}
			cur_tiles[tile_index] = 0xE;
			type = 0xE;
		}
		button_pressed(-1, type, 1);
		t = tile_get(mob_cur[5], mob_cur[0] >> 2, mob_cur[2]);
	}
debris:
	if (t == 0x13 || t == 0x1E)
		cur_tiles[tile_index] = 0x1E;
	else
		cur_tiles[tile_index] = 0xE;
	redraw_mob_tiles();
	if (tile_col != 0)
		redraw_tile_mark(1, tile_index - 1);
}

// 1000:9CC8: the floor takes a loose floor below with it.
static void mob_takes_loose(void)
{
	uint8_t idx = tile_index;

	cur_mods[idx] = (uint8_t) loose_leaves(idx);
	mob_cur[3] = (uint8_t) ((int8_t) mob_cur[3] >> 1);
	memcpy(mobs[mob_index], mob_cur, 6);
	mob_cur[1] = (uint8_t) (mob_cur[1] + 6);
	mob_next_row();
	mob_add();
	memcpy(mob_cur, mobs[mob_index], 6);
	redraw_mob_tiles();
}

// 1000:9B23: the fall.
static void mob_fall(void)
{
	int8_t speed = (int8_t) mob_cur[3];

	if (speed >= 0) {
		if (speed < 0x1D) {
			speed = (int8_t) (speed + 3);
			mob_cur[3] = (uint8_t) speed;
		}
		mob_cur[1] = (uint8_t) (mob_cur[1] + speed);
		if (mob_cur[2] == 0) {
			if (mob_cur[1] > 0xD1)
				mob_cur[3] = 0xFE;
		} else if (mob_cur[1] < 0xE2 && (unsigned) pop_y_rows_238c[mob_cur[5] + 1] <= mob_cur[1]) {
			int t = tile_get(mob_cur[5], mob_cur[0] >> 2, mob_cur[2]) & 0xFF;

			mob_tile_5b3a = (int16_t) t;
			if (t == 0xB)
				mob_takes_loose();
			if (mob_tile_5b3a == 0 || mob_tile_5b3a == 0xB) {
				mob_next_row();
			} else {
				sound_request(2);
				loose_row_shake(mob_cur[5], mob_cur[2]);
				mob_cur[1] = (uint8_t) pop_y_rows_238c[mob_cur[5] + 1];
				mob_cur[3] = 0xFE;
				mob_lands();
			}
		}
	}
}

// 1000:9B0C
static void mob_step(void)
{
	if (mob_cur[4] == 0)
		mob_fall();
	if ((int8_t) mob_cur[3] < 1)
		++mob_cur[3];
}

// 1000:9FD0: the kid hit by a falling floor.
static void kid_hit_by_mob(void)
{
	uint8_t f = Char.frame;

	if ((current_level == 0xD || f < 5 || f > 0xE) && (Char.action < 2 || Char.action == 7)) {
		Char.y = (uint8_t) pop_y_land[Char.curr_row];
		if (take_damage(1) == 0) {
			if (f != 0x6D) {
				if (tile_behind() == 0)
					Char.x = (uint8_t) x_facing(-2);
				seq_start(0x34);
			}
		} else {
			seq_start(0x16);
			if (f == 0xB1)
				Char.x = (uint8_t) x_facing(-0xC);
		}
	}
}

// 1000:9F8E
static void mob_hits_kid(void)
{
	kid_to_char();
	if (Char.room == mob_cur[2] && (mob_cur[0] >> 2) == (unsigned) Char.curr_col
	    && mob_cur[1] < Char.y && (unsigned) (Char.y - 0x1E) < mob_cur[1]) {
		kid_hit_by_mob();
		char_to_kid();
	}
}

// 1000:9A60
void mobs_step(void)
{
	int i, n = 0;

	mob_index = 0;
	while (mob_index < mob_count) {
		memcpy(mob_cur, mobs[mob_index], 6);
		mob_step();
		mob_hits_kid();
		memcpy(mobs[mob_index], mob_cur, 6);
		++mob_index;
	}
	for (i = 0; i < mob_count; ++i) {
		if ((int8_t) mobs[i][3] != -1) {
			memcpy(mobs[n], mobs[i], 6);
			++n;
		}
	}
	mob_count = (int16_t) n;
}
