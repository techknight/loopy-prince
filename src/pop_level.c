// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The level's frame glue around the characters: room changes, guards
// entering and leaving rooms, the guard's decisions, hit points, the
// timer (notes/docs/kid.md "The game frame"). Cited by address.
//

#include <string.h>

#include "pop_kid.h"
#include "pop_char.h"
#include "pop_objects.h"
#include "pop_vars.h"
#include "pop_room.h"
#include "pop_tables.h"
#include "pop_todo.h"
#include "pop_cutscene.h"
#include "pop_render.h"

#define VIDEO_MODE 5                    // [3135]: the port is the VGA game

// ---------------------------------------------------------------------------
// Hit points and the flash
// ---------------------------------------------------------------------------

// 1000:1436: the frame's deltas land.
void hp_apply_1436(void)
{
	int v;

	if (Opp.charid == 1 && current_level == 0xC && guard_hp_delta != 0)
		kid_hp_delta = guard_hp_delta;          // the shadow's wounds are the kid's
	v = kid_hp + kid_hp_delta;
	if (v < 0)
		v = 0;
	if (kid_hp_max < v)
		v = kid_hp_max;
	kid_hp = (int16_t) v;
	v = guard_hp + guard_hp_delta;
	if (v < 0)
		v = 0;
	if (guard_hp_max < v)
		v = guard_hp_max;
	guard_hp = (int16_t) v;
}

// 1000:13BB / 1000:13A7: a life potion: the maximum grows and refills.
static void kid_hp_refill(void)
{
	kid_hp_delta = (int16_t) (kid_hp_max - kid_hp);
}

void kid_hp_max_up(void)
{
	int v = kid_hp_max + 1;

	if (v > 10)
		v = 10;
	kid_hp_max = (int16_t) v;
	kid_hp_refill();
}

// 1000:3B44: a guard's hit points from its skill and the level.
void guard_hp_from_skill_3b44(void)
{
	int v = pop_guard_hp_by_skill[guard_skill] + pop_guard_hp_by_level[current_level];

	guard_hp_max = (int16_t) v;
	guard_hp = (int16_t) v;
	guard_hp_delta = (int16_t) v;
}

// 1000:5780: the flash (palette entry 0) at the frame's end: the
// requested colour for its frames, or red when the kid was hurt.
void hp_flash_5780(void)
{
	int colour;

	if (flags_454e == 0) {
		if (kid_hp_delta >= 0)
			return;
		colour = 0xC;
	} else {
		colour = flags_4f84;
	}
	flash_colour = (int16_t) colour;           // 1000:326B: DAC entry 0 (VGA) / the CGA and EGA equivalents
}

// 1000:579E: the flash ends.
void hp_flash_end_579e(void)
{
	if (flags_454e == 0) {
		if (kid_hp_delta >= 0)
			return;
	} else {
		--flags_454e;
	}
	flash_colour = 0;                           // 1000:32E4: DAC entry 0 back to black
}

// ---------------------------------------------------------------------------
// The guard's decisions (1000:4276)
// ---------------------------------------------------------------------------

// 1000:4206
static void guard_controls_clear(void)
{
	control_shift = 0;
	control_y = 0;
	control_x = 0;
	ctrl_shift = 0;
	ctrl_down = 0;
	ctrl_up = 0;
	ctrl_backward = 0;
	ctrl_forward = 0;
}

static void guard_forward(void)     { control_x = -1; ctrl_forward = -1; }          // 1000:4221
static void guard_back(void)        { ctrl_backward = -1; control_x = 1; }          // 1000:422A
static void guard_up(void)          { control_y = -1; ctrl_up = -1; }               // 1000:4235
static void guard_down(void)        { ctrl_down = -1; control_y = 1; }              // 1000:423E
static void guard_down_back(void)   { ctrl_down = -1; guard_back(); }               // 1000:4253
static void guard_down_forward(void){ ctrl_down = -1; guard_forward(); }            // 1000:425D
static void guard_strike(void)      { control_shift = -1; ctrl_shift = -1; }        // 1000:4267
static void guard_release(void)     { control_shift = 0; }                          // 1000:4270

// 1000:4376: the guard with the sword sheathed sees the kid.
static void guard_sees_kid(void)
{
	int d;

	if (Kid.alive >= 0)
		return;
	d = opp_distance();
	// 1000:438F: `cmp ax, 0FFF8h; jb` on the 16-bit distance: any
	// distance but -8..-1 (the kid just behind) enters the block
	if (Opp.curr_row != Char.curr_row || (uint16_t) d < 0xFFF8) {
		if (sound_flag_456e == 0) {
			if (d < 0)
				return;
		} else {
			sound_flag_456e = 0;
			if (d < 0) {
				if ((uint16_t) d > 0xFFFB)
					return;
				guard_down();
				return;
			}
		}
	}
	if (guard_range != 0 && (current_level != 0xD || counter_3f30 == 0))
		guard_down_forward();
}

// 1000:44F8: the guard steps down / turns when the kid is on another row.
static void guard_follow_row(void)
{
	int a = Opp.action;

	if (a == 2 || a == 6)
		return;
	if (tile_edge_class(tile_in_front()) == 0) {
		if (tile_has_floor(tile_type) == 0) {
			int room = tile_room, col = tile_col;

			++tile_row;
			if (tile_get(tile_row, col, room) == 2 || tile_type == 0xB || tile_edge_class(tile_type) != 0
			    || tile_has_floor(tile_type) == 0 || Char.curr_row + 1 != Opp.curr_row)
				goto turn;
		}
		guard_forward();
	} else {
turn:
		flag_3f2e = 0;
		guard_back();
	}
}

// 1000:44CB: forward when there is floor ahead, else back.
static void guard_advance_or_turn(void)
{
	if (tile_has_floor(tile_in_front()) == 0) {
		if (tile_has_floor(tile_two_in_front()) == 0) {
			guard_back();
			return;
		}
	}
	guard_forward();
}

// 1000:461D: block the kid's strike (skill tables DS:F74 / F8C).
static void guard_maybe_block(void)
{
	unsigned f = Opp.frame;

	if (f == 0x98 || f == 0x99 || f == 0xA2) {
		unsigned r = (unsigned) prandom(0xFF);
		unsigned p = guard_block_timer == 0 ? pop_guard_block_prob[guard_skill] : pop_guard_impblock_prob[guard_skill];

		if (!(p < r) && !(p == r))
			guard_up();
	}
}

// 1000:4673: strike (DS:F44 / F5C).
static void guard_maybe_strike(void)
{
	unsigned of = Opp.frame;

	if (of != 0xA9 && of != 0x97) {
		unsigned f = Char.frame;
		unsigned r = (unsigned) prandom(0xFF);
		unsigned p = (f == 0xA1 || f == 0x96) ? pop_guard_restrike_prob[guard_skill] : pop_guard_strike_prob[guard_skill];

		if (!(p < r) && !(p == r))
			guard_strike();
	}
}

// 1000:45F5: advance (DS:FA4).
static void guard_maybe_advance(void)
{
	if (guard_skill == 0 || counter_4296 == 0) {
		if ((unsigned) prandom(0xFF) < pop_guard_advance_prob[guard_skill])
			guard_forward();
	}
}

// 1000:45C1
static void guard_fight_close(int d)
{
	if (d > 9 && d < 0x1D) {
		guard_maybe_block();
		if (guard_notice_timer != 0)
			return;
		if (d > 0xB && d < 0x1D) {
			guard_maybe_strike();
			return;
		}
	}
	guard_maybe_advance();
}

// 1000:4593
static void guard_fight_range(int d)
{
	if (Opp.sword == 2) {
		guard_fight_close(d);
	} else if (guard_notice_timer == 0) {
		if (d < 0x1D)
			guard_strike();
		else
			guard_forward();
	}
}

// 1000:43DC: the guard with the sword drawn.
static void guard_fight(void)
{
	unsigned f = Char.frame, of;
	int d;

	if (f == 0xA6 || f < 0x96)
		return;
	if (guard_range == 1)
		return;
	if (guard_range == 0) {
		if (flag_3f2e != 0) {
			guard_follow_row();
			return;
		}
		if (Char.charid == 4)
			return;
		guard_down_back();
		return;
	}
	of = Opp.frame;
	d = opp_distance();
	if (d > 0xB && of > 0x65 && of < 0x76 && Opp.action == 5)
		return;
	if (d < 0x23) {
		if ((Char.sword > 1 || d > 7) && d > 0xB) {
			guard_fight_range(d);
			return;
		}
		if (Char.direction == Opp.direction)
			guard_back();
		else
			guard_forward();
		return;
	}
	if (guard_notice_timer != 0)
		return;
	if (Char.direction == Opp.direction) {
		guard_advance_or_turn();
	} else {
		int limit;

		if (of < 7 || of > 0xE) {
			if (of < 0x22 || of > 0x2B) {
				guard_advance_or_turn();
				return;
			}
			limit = 0x32;
		} else {
			limit = 0x28;
		}
		if (d < limit)              // JL after SUB: the signed compare
			guard_strike();
	}
}

// 1000:4364
static void guard_decide(void)
{
	if (Char.sword < 2)
		guard_sees_kid();
	else
		guard_fight();
}

// 1000:42EB: the mouse (charid 0x18)
static void mouse_decide(void)
{
	if (Char.direction != NO_GUARD) {
		if (Char.action == 0) {
			if (Char.x > 199)
				guard_leaves();
		} else if (Char.x < 0xA6) {
			seq_start(0x6B);
			seq_step();
		}
	}
}

// 1000:4A3F: a scripted character (the shadow, the demo): pairs of
// (frame count, move) at `script`.
void scripted_moves(const int16_t *script)
{
	int i, move;

	if (script_frame_4ec4 < 0xFE) {
		++script_frame_4ec4;
		i = script_step_480e;
		if (script_frame_4ec4 < script[i * 2])
			i = script_step_480e - 1;
		else
			++script_step_480e;
		move = script[i * 2 + 1];
		if (move == -1) {
			if (flag_4ee6 != 0)
				flag_4ee6 = 0;
		} else if (move == 0) {
			guard_controls_clear();
		} else {
			if (move != 1) {
				if (move == 2) {
					guard_back();
					return;
				}
				if (move == 3) {
					guard_up();
					return;
				}
				if (move == 4) {
					guard_down();
					return;
				}
				if (move != 5) {
					if (move == 6) {
						guard_strike();
						return;
					}
					if (move != 7)
						return;
					guard_release();
					return;
				}
				guard_up();
			}
			guard_forward();
		}
	}
}

// 1000:4B00: the shadow on level 4 (the mirror)
static void shadow_level4(void)
{
	if (Char.room == 4) {
		if (Char.x < 0x50)
			guard_leaves();
		else
			guard_forward();
	}
}

// 1000:4B1A: level 5 (the potion thief)
static void shadow_level5(void)
{
	if (Char.room == 0x18) {
		if (script_frame_4ec4 == 0) {
			tile_get(0, 1, 0x18);
			if (cur_mods[tile_index] < 0x50)
				return;
			script_step_480e = 0;
		}
		scripted_moves(pop_shadow_script_l5);
		if (Char.x < 0xF)
			guard_leaves();
	}
}

// 1000:4B64: level 6 (the shadow on the button)
static void shadow_level6(void)
{
	if (Char.room == 1 && Kid.frame == 0x2B && Kid.x < 0x80) {
		guard_strike();
		guard_forward();
	}
}

// 1000:4B82: level 12 (the merge)
static void shadow_level12(void)
{
	static int d;               // the original reads a stale stack slot when guard_range <= 1: the last value it computed here

	if (Char.room == 0xF && flag_44ea == 0) {
		if (Opp.x > 0x95) {
			shadow_enters_3b00(7, pop_shadow_l12);
			return;
		}
		flag_44ea = 1;
	}
	if (Char.sword < 2) {
		if (Opp.sword < 2 && need_fight != 0) {
			d = opp_distance();
			if (d < 10) {
				flags_4f84 = 0xF;
				flags_454e = 0x12;
				kid_hp_max_up();
				counter_5080 = 0x2A;
				Char.charid = 0;
				char_to_kid();
				guard_leaves();
			} else if (guard_range == 2 && ((Opp.frame > 2 && Opp.frame < 0xF) || (Opp.frame > 0x7E && Opp.frame < 0x85))) {
				guard_forward();
			}
		} else {
			if (guard_range > 1 && (d = opp_distance()) < 0x5A) {
				if (Char.frame != 0xF)
					return;
				guard_down_forward();
				return;
			}
			if (d < 0)          // sic: d is the value of the last comparison's call
				guard_back();
		}
		return;
	}
	if (need_fight != 0 && guard_notice_timer != 0) {
		guard_down();
		return;
	}
	guard_fight();
}

// 1000:431D: the shadow by level
static void shadow_decide(void)
{
	if (current_level == 4)
		shadow_level4();
	else if (current_level == 5)
		shadow_level5();
	else if (current_level == 6)
		shadow_level6();
	else if (current_level == 0xC)
		shadow_level12();
}

// 1000:4276
void guard_controls_4276(void)
{
	int id;

	guard_controls_clear();
	id = (int8_t) Char.charid;
	if (id == 0) {
		guard_decide();                     // 1000:435F
	} else {
		if (guard_block_timer != 0)
			--guard_block_timer;
		if (counter_4296 != 0)
			--counter_4296;
		if (guard_notice_timer != 0)
			--guard_notice_timer;
		if (id == 0x18) {
			mouse_decide();
		} else if (id == 4) {
			Char.sword = 2;                 // 1000:4350: the skeleton always fights
			guard_decide();
		} else if (id == 1) {
			shadow_decide();
		} else if (current_level == 0xD) {
			guard_decide();                 // 1000:435A
		} else {
			guard_decide();
		}
	}
}

// 1000:7ED9: the guard's control step.
void guard_controls_7ed9(void)
{
	if (Char.charid == 0x18) {
		guard_controls_4276();
		return;
	}
	if (Char.alive < 0) {
		if (guard_hp != 0)
			goto go;
		Char.alive = 0;
		guard_dies_8748();
	}
	if (Char.charid == 1)
		guard_leaves();
go:
	guard_controls_4276();
	control_dispatch();
}

// 1000:8748: a guard's death sound (and level 13's / the attract's flags).
void guard_dies_8748(void)
{
	int id;

	if (current_level == 0) {
		demo_flag_4e6c = 1;
		script_frame_4ec4 = 0;
		script_step_480e = 0;
		return;
	}
	if (current_level == 0xD) {
		flags_4f84 = 0xF;
		flags_454e = 0x12;
		hp_msg_pending = 1;
		event_timer_4294 = 2;
		id = 0x2B;
	} else {
		if (Char.charid == 1)
			return;
		id = 0x25;
	}
	sound_request(id);
}

// 1000:8794: the guard is gone (from a fall, a merge, the mouse).
void guard_leaves(void)
{
	Char.direction = NO_GUARD;
	Char.alive = 0;
	Char.action = 0;
	hud_hitpoints_draw(guard_hp, 0);
	guard_hp = 0;
}

// 1000:6077: the guard run into a gate or a wall in front: pushed back.
void guard_check_6077(void)
{
	int d;

	if (flag_4e6e != 0)
		return;
	if (Char.action != 1)
		return;
	if (Char.alive >= 0)
		return;
	if (Char.sword > 1) {
		if (tile_at_feet() != 0x14 && tile_type != 7 && (tile_type != 4 || gate_high_enough() == 0)) {
			int room, col;

			if (Char.direction < 0)
				return;
			room = tile_room;
			col = tile_col - 1;
			tile_col = (int16_t) col;
			if (tile_get(tile_row, col, room) != 7) {
				if (tile_type != 4)
					return;
				if (gate_high_enough() == 0)
					return;
			}
		}
		char_image_pos();
		char_extent();
		if (tile_blocks() != 0) {
			d = dist_to_edge_622f((int8_t) tile_type);
			if (d < 0 && d > -0xD) {
				Char.x = (uint8_t) x_facing(-d);
				seq_start(0x41);
				seq_step();
				frame_and_col();
			}
		}
	}
}

// 1000:622F
int dist_to_edge_622f(int8_t type)
{
	int c = tile_edge_class(type);

	if (c == 0)
		return 99;
	if (Char.direction < 0)
		return pop_edge_x_25cc[c] + tile_left_x - char_x_right_coll;
	return pop_edge_x_25d2[c] + char_x_left_coll - tile_left_x - 0xD;
}

// 1000:6164: a chomper closing on the guard.
static int guard_chomped(void)
{
	if (tile_type == 0x12 && (cur_mods[tile_index] & 0x7F) == 2) {
		int col = tile_col;
		int l;

		tile_left_x = (int16_t) (pop_col_to_x[col + 5] + 7);
		l = tile_left_edge(tile_row, col, tile_room);
		if (l < char_x_right_coll && char_x_left_coll < tile_right_edge(tile_row, tile_col, tile_room)) {
			chomped();
			return 1;
		}
	}
	return 0;
}

// 1000:613D
void guard_after_613d(void)
{
	tile_at_feet();
	if (guard_chomped() == 0) {
		int room = tile_room;

		++tile_col;
		tile_get(tile_row, tile_col, room);
		guard_chomped();
	}
}

// 1000:8987: the guard's control tree (with the sword sheathed).
void guard_ai(void)
{
	if (Char.frame == 0xA6 && ctrl_down < 0) {
		if (ctrl_forward < 0) {
			draw_sword();
		} else {
			ctrl_down = 1;
			seq_start(0x50);
		}
	}
}

// ---------------------------------------------------------------------------
// Rooms and guards entering
// ---------------------------------------------------------------------------

// 1000:7234: a (row, col) as a guard-table position, 30 for none.
static int guard_pos(int row, int col)
{
	if (row < 3 && col < 10 && col >= 0) {
		if (row < 0)
			return -(col + 1);
		return pop_row_tilebase[row] + col;
	}
	return 0x1E;
}

// 1000:3DF5: the guard leaves the room: back into the level's table.
static void guard_to_level(void)
{
	if (Guard.direction != NO_GUARD && Guard.charid != 1 && Guard.charid != 0x18) {
		int r = Guard.room;

		pop_level.guard[0][r] = (uint8_t) guard_pos(Guard.curr_row, 0);
		pop_level.guard[6][r] = (uint8_t) guard_colour;
		pop_level.guard[2][r] = Guard.x;
		pop_level.guard[1][r] = (uint8_t) Guard.direction;
		pop_level.guard[4][r] = (uint8_t) guard_skill;
		if (Guard.alive < 0) {
			pop_level.guard[5][r] = 0;
		} else {
			pop_level.guard[3][r] = (uint8_t) Guard.curr_seq;
			pop_level.guard[5][r] = (uint8_t) (Guard.curr_seq >> 8);
		}
		Guard.direction = NO_GUARD;
		hud_hitpoints_draw(guard_hp, 0);
		guard_hp = 0;
	}
}

// 1000:3E9E: the guard follows the kid into the next room.
static void guard_follows(void)
{
	pop_level.guard[0][Kid.room] = 0xFF;
	pop_level.guard[0][Guard.room] = 0xFF;
	guard_to_char();
	room_change_dir(leave_dir_4ee8);
	char_to_guard();
}

// room_change_dir 1000:3F86: the character crosses to the room in a
// direction (0 L, 1 R, 2 up, 3 down); returns the direction it came from.
int room_change_dir(int dir)
{
	int from;

	Char.room = pop_level.links[Char.room][dir];
	if (dir == 0) {
		Char.x = (uint8_t) (Char.x - 0x74);
		from = 1;
	} else if (dir == 1) {
		Char.x = (uint8_t) (Char.x + 0x74);
		from = 0;
	} else if (dir == 2) {
		Char.y = (uint8_t) (Char.y - 0x43);
		Char.curr_row = (int8_t) y_to_row(Char.y);
		from = 3;
	} else {
		Char.y = (uint8_t) (Char.y + 0x43);
		Char.curr_row = (int8_t) y_to_row(Char.y);
		from = 2;
	}
	return from;
}

// 1000:41D3 / 1000:4165 / 1000:4143 / 1000:4180 / 1000:41AE: the per-level
// room-exit events.
static void exit_left_events(void)
{
	if (event_timer_4294 != 0 && event_timer_4294 != 0x4D && current_level == 4 && Char.curr_row == 0 && Char.room == 0xB) {
		sound_request(0x19);                    // 41D3
		event_timer_4294 = 0x4D;
	}
	if (current_level == 3 && Char.room == 7) {  // 4165
		demo_flag_4e6c = 1;
		flag_4806 = kid_hp_max;
	}
	if (event_timer_4294 == 2) {                // 4143
		tile_get(0, 0, 0x18);
		button_pressed(-1, 0, 0);
	}
}

static void exit_right_events(void)
{
	if (current_level == 0xC && Char.room == 0x12) {    // 4180
		tile_get(0, 1, 0xF);
		cur_tiles[tile_index] = 1;
	}
	if (current_level == 0xD && event_timer_4294 == 0 && Char.room == 3) {    // 41AE
		sound_request(0x1D);
		counter_3f30 = 0x1C;
	}
}

// 1000:4004: has the kid left the room? Returns the direction taken
// (0 L, 1 R, 2 up, 3 down) or -1. Ghidra splits off the switch on the
// direction (1000:4044) and the -1 return (1000:407D).
static int room_leave_check(void)
{
	int y = Char.y, action = Char.action;
	unsigned f = Char.frame;
	int dir;

	if (action == 5 || action == 4 || action == 3 || (int8_t) y >= 10 || (int8_t) y < -0x10) {
		if (y >= 0xD3) {
			dir = 3;
		} else {
			if ((f >= 0x87 && f < 0x96) || (f >= 0x6E && f < 0x78) || (f >= 0x96 && f < 0xA3) || (f >= 0xA6 && f < 0xA9) || action == 7)
				return -1;
			if (Char.direction != 0) {
				if (char_x_left <= 0x36)
					dir = 0;
				else if (char_x_left >= 0xC6)
					dir = 1;
				else
					return -1;
			} else {
				tile_get(Char.curr_row, 9, Char.room);
				if (tile_type != 7 && tile_type != 0xC && char_x_right >= 0xC9) {
					dir = 1;
				} else if (char_x_right <= 0x39) {
					dir = 0;
				} else {
					return -1;
				}
			}
		}
		if (dir == 0) {                         // 1000:410C
			exit_left_events();
		} else if (dir == 1) {                  // 1000:4124
			exit_right_events();
		} else if (dir == 3) {                  // 1000:412E
			if (current_level == 6 && Char.room == 1)
				return -2;
		}
		room_change_dir(dir);
		return dir;
	}
	room_change_dir(2);
	return 2;
}

// 1000:3EC7: the kid crossing into another room; the guard's fate.
void room_change_3ec7(void)
{
	if (room_change_delay_5d9a != 0) {
		--room_change_delay_5d9a;
		return;
	}
	kid_to_char();
	char_image_pos();
	char_extent();
	leave_dir_4ee8 = (int16_t) room_leave_check();
	if (leave_dir_4ee8 < 0)
		return;
	char_to_kid();
	next_room_request = (int8_t) Char.room;
	if (Guard.direction == NO_GUARD)
		return;
	if (Guard.alive < 0 && Guard.sword == 2
	    && (pop_level.guard[0][Kid.room] > 0x1D || pop_level.guard[5][Kid.room] != 0)) {
		if (leave_dir_4ee8 == 0) {
			if (Guard.x < 0x5B)
				goto follows;
		} else if (leave_dir_4ee8 == 1) {
			if (!(Guard.x < 0xA5))
				goto follows;
		} else if (leave_dir_4ee8 == 2) {
			if (Guard.curr_row < 0)
				goto follows;
		} else {
			if (!(Guard.curr_row < 3))
				goto follows;
		}
	}
	guard_to_level();                           // 1000:3DF5
	return;
follows:
	guard_follows();                            // 1000:3E9E
}

// 1000:3B00: the shadow appears in the room (a 7-byte record prefix and a sequence).
void shadow_enters_3b00(int seq, const uint8_t *rec)
{
	memcpy(&Char, rec, 7);
	seq_start(seq);
	Char.charid = 1;
	script_frame_4ec4 = 0;
	guard_skill = 3;
	guard_hp_max = 4;
	guard_hp = 4;
	guard_hp_delta = 4;
	char_to_guard();
}

// guard_init_room 1000:3C12: the room's guard from the level's table.
void guard_init_room(void)
{
	int r = drawn_room;
	uint8_t pos = pop_level.guard[0][r];

	if (pos < 0x1E) {
		Char.room = (uint8_t) drawn_room;
		Char.curr_row = (int8_t) (pos / 10);
		Char.y = (uint8_t) pop_y_land[Char.curr_row];
		Char.x = pop_level.guard[2][r];
		Char.curr_col = (int8_t) x_to_col(Char.x);
		Char.direction = (int8_t) pop_level.guard[1][r];
		if (VIDEO_MODE == 5 && pop_guard_type_by_level[current_level] == 0)
			guard_colour = pop_level.guard[6][r];
		else
			guard_colour = 0;
		if (current_level == 3)
			Char.charid = 4;
		else
			Char.charid = 2;
		if (pop_level.guard[5][r] == 0) {
			if (Char.charid == 4) {
				Char.sword = 2;
				seq_start(0x3F);
			} else {
				Char.sword = 0;
				seq_start(0x4D);
			}
		} else {
			Char.curr_seq = (uint16_t) (pop_level.guard[3][r] + pop_level.guard[5][r] * 0x100);
		}
		seq_step();
		guard_skill = pop_level.guard[4][r];
		if (guard_skill > 0xB)
			guard_skill = 3;
		if (Char.frame == 0xB9 || Char.frame == 0xB1 || Char.frame == 0xB2) {
			Char.alive = 1;
			hud_hitpoints_draw(guard_hp, 0);
			guard_hp = 0;
		} else {
			Char.alive = -1;
			guard_block_timer = 0;
			guard_notice_timer = 0;
			sound_flag_456e = 0;
			guard_hp_from_skill_3b44();
		}
		Char.fall_y = 0;
		Char.fall_x = 0;
		Char.action = 1;
		char_to_guard();
	}
}

// 1000:3B64: the room's guard or shadow on entering it.
static void room_guard_enter(void)
{
	need_fight = 0;
	if (current_level == 0xC) {
		if (counter_5080 != 0 || drawn_room != 0xF)
			goto guard;
		Char.room = (uint8_t) drawn_room;
		if (tile_get(0, 1, 0xF) == 0x16)
			return;
		flag_44ea = 0;
		shadow_enters_3b00(7, pop_shadow_l12);
	} else if (current_level == 6) {
		Char.room = (uint8_t) drawn_room;
		if (Char.room == 1) {
			if (event_timer_4294 != 0x4D) {
				sound_request(0x19);
				event_timer_4294 = 0x4D;
			}
			shadow_enters_3b00(2, pop_shadow_l6);
		} else {
			goto guard;
		}
	} else if (current_level == 5 && (Char.room = (uint8_t) drawn_room) == 0x18) {
		if (tile_get(0, 3, 0x18) != 0xA)
			return;
		shadow_enters_3b00(2, pop_shadow_l5);
	} else {
guard:
		guard_init_room();
	}
}

// 1000:0C03: the room's animated tiles start.
static void room_tiles_start(void)
{
	int i;

	for (i = 0; i < 0x1E; ++i) {
		tile_cur_load(i);
		if (tile_cur_type == 0xA || tile_cur_type == 0x13 || tile_cur_type == 0x16 || tile_cur_type == 0x1E)
			room_tiles_entered(i, drawn_room, tile_cur_type);
	}
}

// 1000:11C4: level 13's torches above rooms 0x17 and 0x10 flicker.
static void room_torches_13(void)
{
	if (current_level == 0xD && (drawn_room == 0x17 || drawn_room == 0x10)) {
		tile_room = room_A;
		room_select(room_A);
		tile_index = 0x16;
		do {
			torch_flicker_set((int8_t) -(prandom(0xFF) & 0xF));
			++tile_index;
		} while (tile_index < 0x1C);
	}
}

// 1000:1178: the kid is in another room now.
void room_enter_1178(void)
{
	if (next_room_request != 0 && next_room_request != drawn_room) {
		drawn_room = next_room_request;
		room_neighbours();
		if (current_level == 0xE && drawn_room == 5)
			pop_cutscene_request(POP_CUTSCENE_ENDING);  // 1000:333A: the ending (the platform runs it)
		room_changed_4f86 = 1;
		kid_to_char();
		room_tiles_start();
		chompers_start_9910();
		room_torches_13();
		room_guard_enter();
	}
}

// 1000:3D69: a guard that fell below the room ([44D8], his y, past 0xD2)
// is taken off; level 3's skeleton goes on to room 3, level 12's shadow
// merges.
void guard_gone_3d69(void)
{
	if (Guard.direction != NO_GUARD && Guard.y > 0xD2) {
		if (Guard.charid == 1) {
			if (Guard.action == 4) {
				guard_to_char();
				guard_leaves();
				char_to_guard();
			}
		} else if (Guard.charid == 4 && (Guard.room = pop_level.links[Guard.room][3]) == 3) {
			Guard.x = 0x85;
			Guard.curr_row = 1;
			Guard.direction = 0;
			Guard.alive = -1;
			guard_to_level_3df5();
		} else {
			guard_dies_8748();
			pop_level.guard[0][drawn_room] = 0xFF;
			Guard.direction = NO_GUARD;
			hud_hitpoints_draw(guard_hp, 0);
			guard_hp = 0;
		}
	}
}

void guard_to_level_3df5(void)
{
	guard_to_level();
}

// 1000:47D4: a character that just entered the room (action 0x63).
void char_entered_47d4(void)
{
	if (Guard.action == 0x63) {
		if (Kid.action == 0x63)
			Kid.action = 1;
		guard_to_char();
		char_entered_46cd();
		char_to_guard();
		guard_notice_timer = pop_guard_refresh[guard_skill];
	} else if (Kid.action == 0x63) {
		kid_to_char();
		char_entered_46cd();
		char_to_kid();
	}
}

// 1000:46CD: it lands in the new room (from a fall between rooms).
void char_entered_46cd(void)
{
	int id;

	if (Char.alive >= 0)
		return;
	if (Char.sword == 2) {
		if (Char.charid != 4 && take_damage(1) != 0)
			goto fell;
		seq_start(0x4A);
	} else {
		take_damage(100);
		seq_start(0x55);
fell:
		if (tile_behind() == 0 && char_dist_to_front() > 3) {
			Char.x = (uint8_t) x_facing(char_dist_to_front() - 0x14);
			frame_and_col();
			++Char.curr_row;
			seq_start(0x51);
			goto sound;
		}
		seq_start(0x55);
		if (Char.charid != 0 && Char.direction < 0 && (tile_type == 4 || tile_at_feet() == 4)) {
			Char.x = (uint8_t) (pop_col_to_x[tile_col - (tile_type != 4) + 5] + 7);
			Char.x = (uint8_t) x_facing(10);
		}
	}
	Char.y = (uint8_t) pop_y_land[Char.curr_row];
	Char.fall_y = 0;
sound:
	id = Char.charid == 0 ? 0xD : 0xC;
	sound_request(id);
	seq_step();
}

// 1000:4856: the mirror levels' shadow dance: the kid's strikes hit the
// shadow (and back).
static void shadow_exchange(void)
{
	unsigned f = Char.frame;

	if (Char.sword == 2 && Char.curr_row == Opp.curr_row && (f == 0x99 || f == 0x9A)) {
		int d = opp_distance();

		if (d < 0 || d > 0x1C || (Opp.frame != 0xA1 && Opp.frame != 0x96)) {
			if (Char.frame == 0x9A) {
				int limit = Opp.sword < 2 ? 8 : 0xC;

				d = opp_distance();
				if (limit <= d && d < 0x1D)
					Opp.action = 99;
			}
		} else {
			Opp.frame = 0xA1;
			if (Char.charid != 0)
				guard_block_timer = 4;
			seq_start(0x45);
			seq_step();
		}
		if (Char.frame == 0x9A && Opp.frame != 0xA1 && Opp.action != 99)
			sound_request(0xB);
	}
}

// 1000:481A
void shadow_dance_481a(void)
{
	unsigned f = Kid.frame;

	if (f != 0 && (f < 0xDB || f > 0xE4)) {
		load_guard();
		shadow_exchange();
		char_to_guard();            // 1000:7636
		Kid = Opp;
		load_kid();
		shadow_exchange();
		char_to_kid();              // 1000:7604
		Guard = Opp;
	}
}

// 1000:571D: the tile of the kid's row at x.
static int kid_row_tile_at(int x)
{
	return tile_get(Kid.curr_row, x_to_col(x), Kid.room);
}

// 1000:55DD: the kid-guard range: 0 far, 1 something between, 2 clear.
void guard_range_55dd(void)
{
	unsigned kf = Kid.frame;
	int lo, hi, t;

	if (Guard.charid == 0x18)
		return;                                 // 1000:5718
	if ((Guard.charid == 1 && current_level != 0xC) || kf == 0 || (kf > 0xDA && kf < 0xE5)
	    || Guard.direction == NO_GUARD || Kid.alive >= 0 || Guard.alive >= 0
	    || Kid.room != Guard.room || Kid.curr_row != Guard.curr_row) {
		guard_range = 0;
		return;
	}
	guard_range = 2;
	hi = pop_col_to_x[Kid.curr_col + 5] + 7;
	lo = pop_col_to_x[Guard.curr_col + 5] + 7;
	if (hi < lo) {
		t = lo;
		lo = hi;
		hi = t;
	}
	if (kid_row_tile_at(lo) == 0x12)
		lo += 0xE;
	if (kid_row_tile_at(hi) == 4)
		hi -= 0xE;
	if (hi < lo)
		return;
	for (;;) {
		if (hi < lo)
			return;
		if (kid_row_tile_at(lo) == 0x14 || tile_type == 7 || tile_type == 0xC) {
			guard_range = 0;                    // 1000:563F
			return;
		}
		if (tile_type == 0xB || tile_type == 0x12 || (tile_type == 4 && cur_mods[tile_index] < 0x70))
			guard_range = 1;
		else if (tile_has_floor(tile_type) == 0)
			guard_range = 1;
		lo += 0xE;
	}
}

// 1000:491F: level 3's skeleton wakes when the kid crosses room 1's
// 'V' guard slot... (the exact trigger: guard slot free, the level
// event timer, the kid on rows 2/3 of room 1 at column 5's edge).
void skeleton_wakes_491f(void)
{
	if (current_level == 3 && Guard.direction == NO_GUARD && drawn_room == 1 && event_timer_4294 != 0
	    && (Kid.curr_col == 2 || Kid.curr_col == 3)) {
		tile_get(1, 5, drawn_room);
		if (tile_type == 0x15) {
			cur_tiles[tile_index] = 1;
			redraw_priority = 0x18;
			redraw_tile_mark(1, tile_index);
			redraw_tile_timer(1, tile_index);
			++tile_index;
			redraw_tile_mark(1, tile_index);
			redraw_tile_timer(1, tile_index);
			Char.room = (uint8_t) drawn_room;
			Char.curr_row = 1;
			Char.y = (uint8_t) pop_y_land[1];
			Char.curr_col = 5;
			Char.x = (uint8_t) (pop_col_to_x[5 + 5] + 0xE);
			Char.direction = -1;
			seq_start(0x58);
			seq_step();
			sound_request(0x2C);
			guard_skill = 2;
			Char.alive = -1;
			guard_hp = 3;
			guard_hp_max = 3;
			Char.fall_y = 0;
			Char.fall_x = 0;
			guard_notice_timer = 0;
			need_fight = 0;
			Char.sword = 2;
			Char.charid = 4;
			char_to_guard();
		}
	}
}

// 1000:C5BC: the minutes.
void timer_c5bc(void)
{
	if (Kid.alive < 0 && remaining_minutes != 0 && current_level < 0xE
	    && (current_level != 0xD || event_timer_4294 == 0) && current_level < 0xF) {
		if (--remaining_frames == 0) {
			remaining_frames = 0x2CF;
			if (--remaining_minutes != 0 && (remaining_minutes < 5 || remaining_minutes % 5 == 0))
				hp_msg_pending = 1;
		} else if (remaining_minutes == 1 && remaining_frames % 0xC == 0) {
			hp_msg_pending = 1;
			text_frames2 = 0;
		}
	}
	if (hp_msg_pending == 0)
		return;
	if (text_frames2 != 0)
		return;
	text_frames = 0x18;
	text_frames2 = 0x18;
	if (remaining_minutes < 1) {
		text_show_c758(0xA88, 0);               // "TIME HAS EXPIRED!"
	} else if (remaining_minutes == 1) {
		unsigned secs = ((unsigned) remaining_frames + 1) / 0xC;

		if (secs != 1) {
			text_level_no = (int16_t) secs;
			text_show_c758(0xA68, (int) secs);  // "%d SECONDS LEFT"
		} else {
			text_show_c758(0xA5A, 0);           // "1 SECOND LEFT"
			text_frames = 0xC;
			text_frames2 = 0xC;
		}
	} else {
		text_level_no = remaining_minutes;
		text_show_c758(0xA78, remaining_minutes);   // "%d MINUTES LEFT"
	}
	hp_msg_pending = 0;
}
