// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The level flow: starting a level (1000:4C70, 1000:4CCC and the code
// after its music wait at 1000:4DD8 / 1000:4F9E), the level loop's
// exits (1000:5170's two returns) and the next level (the loop head at
// 1000:4DEE). notes/docs/frame.md, levelflow.md.
//

#include <string.h>

#include "pop_game.h"
#include "pop_kid.h"
#include "pop_char.h"
#include "pop_objects.h"
#include "pop_vars.h"
#include "pop_room.h"
#include "pop_render.h"
#include "pop_draw.h"
#include "pop_tables.h"
#include "pop_todo.h"
#include "pop_cutscene.h"

static int16_t cutscene_done_for;      // the level whose cutscene ran, so the second call loads it

// 1000:5597: every guard's x from its position, its sequence cleared.
static void guards_place(void)
{
	int r;

	for (r = 1; r < 0x19; ++r) {
		if (pop_level.guard[0][r] < 0x1E) {
			pop_level.guard[2][r] = (uint8_t) (pop_col_to_x[pop_level.guard[0][r] % 10 + 5] + 0xE);
			pop_level.guard[5][r] = 0;
		}
	}
}

// 1000:5DB5
static void collision_reset(void)
{
	memset(prev_coll_room, 0xFF, 10);
	memset(curr_row_coll_room, 0xFF, 10);
	memset(below_row_coll_room, 0xFF, 10);
	memset(above_row_coll_room, 0xFF, 10);
	prev_coll_row = -1;
}

// 1000:7FE2
static void controls_reset(void)
{
	ctrl_44b0 = 0;
	ctrl_4285 = 0;
	ctrl_4808 = 0;
	ctrl_425c = 0;
	ctrl_44b1 = 0;
	saved_ctrl_shift = 0;
	saved_ctrl_down = 0;
	saved_ctrl_up = 0;
	saved_ctrl_backward = 0;
	saved_ctrl_forward = 0;
}

// 1000:4F02: the kid's record finished from the start position.
void kid_start_finish(void)
{
	Char.y = (uint8_t) pop_y_land[Char.curr_row];
	Char.alive = -1;
	Char.charid = 0;
	fell_sound_pending = 0;
	knock = 0;
	flags_5082 = 0;
	leveldoor_open = 0;
	flag_507e = 0;
	Char.fall_y = 0;
	Char.fall_x = 0;
	need_fight = 0;
	Char.sword = 0;
	flag_3f2e = 0;
	seq_step();
	if (current_level == 7 && Char.room == 0x11)
		room_change_dir(3);
	char_to_kid();
}

// level_start_pos 1000:4E1B
static void kid_start(void)
{
	int seq;

	if (current_level == 3 && demo_flag_4e6c != 0) {
		pop_level.start_dir = 0xFF;
		pop_level.start_room = 2;
		pop_level.start_pos = 6;
		tile_get(0, 4, 7);
		cur_tiles[tile_index] = 0;
	}
	Char.room = pop_level.start_room;
	next_room_request = (int8_t) pop_level.start_room;
	Char.curr_col = (int8_t) (pop_level.start_pos % 10);
	Char.curr_row = (int8_t) (pop_level.start_pos / 10);
	Char.x = (uint8_t) (pop_col_to_x[Char.curr_col + 5] + 0xE);
	Char.direction = (int8_t) ~pop_level.start_dir;
	if (loaded_game_5a78 == 0) {
		int hp = current_level == 0 ? 4 : flag_4806;

		kid_hp = (int16_t) hp;
		kid_hp_max = (int16_t) hp;
	}
	if (current_level == 1) {
		tile_get(0, 2, 5);
		button_pressed(-1, 0, 0);
		seq = 7;
	} else if (current_level == 0xD) {
		seq = 0x54;
	} else {
		seq = 5;
	}
	seq_start(seq);
	kid_start_finish();
}

// 1000:4F5E: an exit door in the start room starts closed and opening?
// (its modifier 0x2B, a trob of type 3).
static void leveldoor_start(void)
{
	int i;

	room_select(Kid.room);
	for (i = 0; i < 0x1E; ++i) {
		if ((cur_tiles[i] & 0x1F) == 0x10) {
			cur_mods[i] = 0x2B;                 // 1000:976F
			trob_add(3, i, Kid.room);
			return;
		}
	}
}

// 1000:C6BC: "LEVEL n" for 0x18 frames at a level's start (not on a
// loaded game, not on the demo level nor the last ones), then the time
// message follows ([451A]).
static void level_message_c6bc(void)
{
	int n = current_level;

	if (n != 0 && n < 0xE && loaded_game_5a78 == 0) {
		if (n == 0xD)
			n = 0xC;
		text_frames = 0x18;
		text_frames2 = 0x18;
		text_level_no = (int16_t) n;
		text_show_c758(0xA9A, n);           // "LEVEL %d"
		hp_msg_pending = 1;
	}
	loaded_game_5a78 = 0;
}

// 1000:4C70: a new game's first level.
void pop_game_new(int level)
{
	text_frames2 = 0;
	text_frames = 0;
	hp_msg_pending = 0;
	demo_flag_4e6c = 0;
	flags_5082 = 0;
	frozen_frames = 0;
	if (loaded_game_44ae == 0) {
		remaining_minutes = 0x3C;
		remaining_frames = 0x2CF;
		flag_4806 = 3;
	}
	level1_start_state = (int16_t) (level == 1);
	pop_level_begin(level);
}

// The loop head of 1000:4CCC (1000:4DEE): which level really loads
// (the copy-protection quiz is skipped: DIFFERENCES.md).
static int level_to_load(int level)
{
	if (level == quiz_after_level_12e && quiz_passed_12a == 0)
		level = 0xF;
	else if (level == 0x10) {
		level = quiz_after_level_12e;
		quiz_after_level_12e = -1;
	}
	if (level == 0xF) {
		// The quiz: not carried. Treat it as passed and go on to the
		// level it guarded.
		level = quiz_after_level_12e;
		quiz_after_level_12e = -1;
	}
	return level;
}

// 1000:4CCC up to the music wait, then 1000:4DD8 / 4F9E: the level is
// loaded and its first room drawn; the frame loop follows.
void pop_level_begin(int level)
{
	level = level_to_load(level);
	if (quiz_passed_12a != 0 && level > 2) {
		// the unregistered copy stops after level 2: not the port's case
	}
	if (level != current_level) {
		// 1000:3638(1, the routine, level > 2): the cutscene first; the
		// platform runs it and calls here again (pop_cutscene.h)
		if (pop_cutscene_for_level[level * 2] != 0 && !pop_cutscene_skip && cutscene_done_for != level) {
			cutscene_done_for = (int16_t) level;
			pop_cutscene_request(level);
			return;
		}
		cutscene_done_for = 0;
		pop_level_load(level);                 // load_level 1000:0E70: the sets and palettes
		pop_level_slots();
		next_level = (int16_t) level;
		current_level = (int16_t) level;
	}
	pop_level_load(level);                     // load_level_data 1000:1027: the fresh record
	guards_place();
	collision_reset();
	controls_reset();
	drawn_room = 0;
	mob_count = 0;
	trob_count = 0;
	sound_pending = -1;
	fight_flag_5b3e = 0;
	grab_timer = 0;
	guard_range = 0;
	counter_5080 = 0;
	flags_454e = 0;
	event_timer_4294 = 0;
	flag_4e6e = 0;
	script_step_480e = 0;
	script_frame_4ec4 = 0;
	guard_hp = 0;
	kid_hp_delta = 0;
	Guard.charid = 2;
	Guard.direction = NO_GUARD;
	kid_start();
	have_sword = (int16_t) (level != 1);
	leveldoor_start();
	// the music wait (1000:4DB9): the level's tune plays out with the
	// key callback polled; then sound_stop_all, then the first draw:
	sound_stop_all();
	// 1000:4F9E
	next_room_request = (int8_t) Kid.room;
	room_enter_1178();
	// 1000:18FE on the palace levels (in pop_room_draw); the whole screen
	// cleared (1CC8:3790 on DS:2A70, 320x200); the level's message; the
	// room's first draw, 1000:4FF3(0); the kid's hit points, 1000:12A5
	pop_canvas_clear(POP_SCREEN_H);
	level_message_c6bc();
	pop_render_room(1);                    // 1000:4FCC: 4FF3(0)... after the whole screen's clear at 4F9E
	hud_kid_draw(kid_hp_max, kid_hp);
	// [34C8] = 5 and a spin: the frame driver's first period
}

// The level loop's exits: 1 = the level ended ([44CA]: restart it),
// 2 = another level (next_level != current_level, once no sound plays).
int pop_level_exit(void)
{
	if (level_end != 0) {
		level_end = 0;
		return 1;
	}
	if (next_level != current_level && sound_playing() == 0) {
		sound_stop_all();
		flag_4806 = kid_hp_max;                // 1000:51E3: the hit points carry over
		demo_flag_4e6c = 0;
		return 2;
	}
	return 0;
}
