// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// See pop_kid.h. Each routine is the original's, cited by address, with
// its reads and writes in the original's order (notes/docs/kid.md).
//

#include <string.h>

#include "pop_kid.h"
#include "pop_char.h"
#include "pop_vars.h"
#include "pop_room.h"
#include "pop_seqtbl.h"
#include "pop_tables.h"
#include "pop_todo.h"
#include "pop_save.h"
#include "pop_draw.h"
#include "pop_objects.h"
#include "pop_render.h"
#include "pop_text.h"

// ---------------------------------------------------------------------------
// Animated tiles (the parts the kid's routines need)
// ---------------------------------------------------------------------------

// 1000:9457: add or refresh a "trob" (a tile being animated).
void trob_add(int type, int index, int room)
{
	int i;

	if (trob_count > 0x1D)
		pop_fatal("trobs");                 // 1CC8:0C40 with the message at DS:28D5
	trob_cur[1] = (uint8_t) room;
	trob_cur[0] = (uint8_t) index;
	trob_cur[2] = (uint8_t) type;
	i = trob_find();                        // 1000:94C7
	if (i == -1) {
		if (trob_count != 0x1E) {
			i = trob_count++;
			memcpy(trobs[i], trob_cur, 3);
		}
	} else {
		trobs[i][2] = trob_cur[2];
	}
}

// 1000:91DC
void redraw_tile_timer(int flag, int index)
{
	if (index < 0x1E && index >= 0) {
		if (redraw_flags[index] != 0) {
			int v = (int8_t) redraw_timers[index];

			if (v < redraw_priority)
				v = redraw_priority;
			redraw_priority = (int16_t) v;
		}
		redraw_timers[index] = (uint8_t) redraw_priority;
		redraw_flags[index] = (uint8_t) flag;
	}
}

// 1000:9191
void redraw_tile_mark(int flag, int index)
{
	if (index < 0x1E) {
		if (index < 0)
			redraw_tiles_neg[-(index + 1)] = (uint8_t) flag;
		else
			redraw_tiles[index] = (uint8_t) flag;
	}
}

// ---------------------------------------------------------------------------
// The character's geometry (1000:C55C, 1000:786B)
// ---------------------------------------------------------------------------

// 1000:764F
static void clip_reset(void)
{
	clip_44a0 = 0;
	clip_44c0 = 0;
	clip_44ba = 0x140;
	clip_427e = 0xC0;
}

// 1000:757B: y -> row (-1..2 wrapping every 63 rows from y = -60)
int y_to_row(int y)
{
	return ((y + 0x3C) / 0x3F) % 4 - 1;
}

// 1000:C55C: the image and its position from the frame definition.
void char_image_pos(void)
{
	clip_reset();
	frame_load();
	char_direction_copy = Char.direction;
	char_image = cur_frame.image;
	char_slot = (uint8_t) ((cur_frame.sword >> 6) + 2);
	char_x2 = (int16_t) (x_facing((int8_t) cur_frame.dx) * 2 - 0x74);
	char_y_draw = (uint8_t) (cur_frame.dy + Char.y);
	if ((int8_t) (cur_frame.flags ^ (uint8_t) char_direction_copy) >= 0)
		++char_x2;
}

// 1000:786B: the image's extent as columns and rows.
void char_extent(void)
{
	const pop_image_t *img = pop_slot_image(char_slot, char_image + 1);   // the frame's image is 0-based; the set's index 1-based (list_add_sprite adds 1 too)
	static const pop_image_t none;
	int t;

	// Frame 0 (image 0xFF), which the kid's frame becomes as the exit's
	// stairs end, has no image: 786B reads table entry 255 of KID.DAT's 219,
	// heap past the table. The port measures nothing (0 x 0), as the draw
	// lists skip it. (The original measures height 0x8F4E, half width 2678:
	// a span to x 2784, whose columns 7538 then reads from the C runtime's
	// stdio records past its table; at level 8's exit 1000:82ED raises
	// spikes in rooms 4 and 23 in the frames before the level ends.
	// DIFFERENCES.md.)
	if (!img)
		img = &none;
	char_half_width = (int16_t) ((img->w + 1) / 2);
	char_width = (int16_t) img->h;
	char_x_left = (int16_t) (char_x2 / 2 + 0x3A);
	if (Char.direction >= 0)
		char_x_left = (int16_t) (char_x_left - char_half_width);
	char_x_left_coll = char_x_left;
	char_x_right = (int16_t) (char_x_left + char_half_width);
	char_x_right_coll = char_x_right;
	t = char_y_draw - char_width + 1;
	char_top_y = (int16_t) t;
	if (t > 0xBF)
		char_top_y = 0;
	char_top_row = (int16_t) y_to_row(char_top_y);
	t = y_to_row(char_y_draw);
	char_bottom_row = (int16_t) t;
	if (t == -1)
		char_bottom_row = 3;
	t = col_at_7538(char_x_left);               // 1000:7538, not 7526
	char_col_left = (int16_t) (t < 0 ? 0 : t);
	t = col_at_7538(char_x_right);
	char_col_right = (int16_t) (t < 10 ? t : 9);
	if (cur_frame.flags & 0x20) {
		char_x_left_coll += 4;
		char_x_right_coll -= 4;
	}
}

// ---------------------------------------------------------------------------
// Collision data (1000:57B8 and its helpers)
// ---------------------------------------------------------------------------

// 1000:59DA: the left edge of a blocking tile (as an x), 0xFF for none.
int tile_left_edge(int row, int col, int room)
{
	int c = tile_edge_class(tile_get(row, col, room));

	if (c == 0)
		return 0xFF;
	return pop_edge_x_25cc[c] + tile_left_x;
}

// 1000:5A13: the right edge, 0 for none.
int tile_right_edge(int row, int col, int room)
{
	int c = tile_edge_class(tile_get(row, col, room));

	if (c == 0)
		return 0;
	return tile_left_x - pop_edge_x_25d2[c] + 0xD;
}

// 1000:5939: the collision flags of a row across the character's columns.
static void row_collision_scan(uint8_t *flags, int8_t *rooms, int row)
{
	int8_t room = (int8_t) Char.room;
	int col = coll_col_first;

	tile_left_x = (int16_t) (pop_col_to_x[col + 5] + 7);
	for (; col <= coll_col_last; ++col) {
		int l = tile_left_edge(row, col, room);
		int r = tile_right_edge(row, col, room);

		flags[tile_col] = (uint8_t) (((l < char_x_right_coll) ? 0x0F : 0) | ((char_x_left_coll < r) ? 0xF0 : 0));
		rooms[tile_col] = (int8_t) tile_room;
		tile_left_x += 0xE;
	}
}

// 1000:5893: keep the previous frame's scan of the row now current.
static void row_collision_prev(void)
{
	const uint8_t *flags;
	const int8_t *rooms;
	int i;
	int8_t prev = prev_coll_row;

	if (coll_row != prev && coll_row + 3 != prev && coll_row - 3 != prev) {
		if (coll_row + 1 == prev_coll_row || coll_row - 2 == prev_coll_row) {
			rooms = above_row_coll_room;
			flags = above_row_coll_flags;
		} else {
			rooms = below_row_coll_room;
			flags = below_row_coll_flags;
		}
	} else {
		rooms = curr_row_coll_room;
		flags = curr_row_coll_flags;
	}
	for (i = 0; i < 10; ++i) {
		prev_coll_room[i] = rooms[i];
		prev_coll_flags[i] = flags[i];
		below_row_coll_room[i] = -1;
		above_row_coll_room[i] = -1;
		curr_row_coll_room[i] = -1;
	}
}

// 1000:57B8
void get_row_collision_data(void)
{
	int i, c;

	coll_col_left = -1;
	coll_col_right = -1;
	if (Char.action != 7) {
		coll_row = Char.curr_row;
		row_collision_prev();
		prev_coll_row = coll_row;
		c = x_to_col(char_x_right_coll);
		if (c + 2 < 0xC)
			coll_col_last = (int8_t) (x_to_col(char_x_right_coll) + 2);
		else
			coll_col_last = 0xB;
		coll_col_first = (int8_t) (x_to_col(char_x_left_coll) - 1);
		row_collision_scan(curr_row_coll_flags, curr_row_coll_room, coll_row);
		row_collision_scan(below_row_coll_flags, below_row_coll_room, (int8_t) (coll_row + 1));
		row_collision_scan(above_row_coll_flags, above_row_coll_room, (int8_t) (coll_row - 1));
		for (i = 9; i >= 0; --i) {              // 1000:5882 (Ghidra's split of this loop)
			if (curr_row_coll_room[i] >= 0 && prev_coll_room[i] == curr_row_coll_room[i]) {
				if ((prev_coll_flags[i] & 0x0F) == 0 && (curr_row_coll_flags[i] & 0x0F) != 0)
					coll_col_right = (int8_t) i;
				if ((prev_coll_flags[i] & 0xF0) == 0 && (curr_row_coll_flags[i] & 0xF0) != 0)
					coll_col_left = (int8_t) i;
			}
		}
	}
}

// 1000:5E0B: the gate at the looked-up tile is high enough to pass
// under (its modifier / 4 + 6 against the character's height).
int gate_high_enough(void)
{
	return (unsigned) ((cur_mods[tile_index] >> 2) + 6) < (unsigned) char_width;
}

// 1000:5B32: is the looked-up tile still in the way (a gate that is
// low, a chomper closed, a mirror the kid runs into)?
int tile_blocks(void)
{
	if (tile_type != 0xA) {
		if (tile_type == 4) {
			if (gate_high_enough())
				goto edge;
		} else if (tile_type == 0x12) {
			if ((int8_t) cur_mods[tile_index] == 2) {
edge:
				tile_left_x = (int16_t) (col_left_x_5bb9(pop_col_to_x[tile_col + 5]) + 7);
				return 1;
			}
		} else {
			if (tile_type != 0xD || Char.charid != 0 || Char.frame < 0x27 || Char.frame > 0x2B || Char.direction >= 0)
				goto edge;
			cur_mods[tile_index] = 0x56;        // the mirror: the shadow leaves
			flag_449a = -1;
		}
	}
	return 0;
}

// 1000:5AF7
static int col_blocks(int col)
{
	int row = Char.curr_row;

	if (row < 0)
		row += 3;
	if (row > 2)
		row -= 3;
	tile_get(row, col, curr_row_coll_room[col]);
	return tile_blocks();
}

// 1000:5DA5
static void bump_sound_impl(void)
{
	sound_flag_456e = 1;
	sound_request(8);
}

// 1000:5C98: bump off the wall (backwards a little, the bump sequence).
static void bump_back(void)
{
	uint8_t action = Char.action;

	Char.x = (uint8_t) x_facing(-4);
	if (action == 4) {
		Char.fall_x = 0;
	} else {
		seq_start(0x2D);
		seq_step();
	}
	bump_sound_impl();                      // 1000:5DA5
}

// 1000:5CD4: into a wall while falling: land (hurt) or bump.
static void bump_fall(int8_t which)
{
	if (Char.sword != 2 && pop_y_land[Char.curr_row] - Char.y > 0xE) {
		bump_back();
		return;
	}
	Char.y = (uint8_t) pop_y_land[Char.curr_row];
	if (Char.fall_y < 0x16) {
		int seq;

		Char.fall_y = 0;
		if (Char.alive == 0)
			return;
		if (Char.sword == 2) {
			if (which == Char.direction) {
				seq_start(0x41);
				seq_step();
				Char.x = (uint8_t) x_facing(1);
				return;
			}
			seq = 0x40;
		} else {
			uint8_t f = Char.frame;

			if (f == 0x18 || f == 0x19 || (f > 0x27 && f < 0x2B) || (f > 0x65 && f < 0x6B))
				seq = 0x2E;
			else
				seq = 0x2F;
		}
		seq_start(seq);
		seq_step();
		bump_sound_impl();
	} else {
		Char.x = (uint8_t) x_facing(-5);
	}
}

// 1000:5BFC: the character hit a wall on `which` side (-1 left of it):
// move by `dx`, then bump or fall-bump by the tile there.
static void bumped(int8_t which, int8_t dx)
{
	if (Char.alive >= 0)
		return;
	if (Char.frame == 0xB1)
		return;
	Char.x = (uint8_t) (Char.x + dx);
	if (which < 0) {
		if (tile_type != 0x14)
			goto after;
		--tile_col;
		tile_get(tile_row, tile_col, tile_room);
	} else {
		if (tile_type != 0xC && tile_type != 7 && tile_type != 0x14)
			goto after;
		++tile_col;
		if (tile_room == 0 && tile_col == 10) {
			tile_room = (int8_t) Char.room;
			tile_col = 0;
		}
		tile_get(tile_row, tile_col, tile_room);
	}
after:
	if (tile_has_floor(tile_type) == 0)
		bump_back();
	else
		bump_fall(which);
}

// 1000:5A86: walking into a wall on the left.
static void bumped_left(void)
{
	if (Char.sword == 2 || Char.direction < 0) {
		if (col_blocks(coll_col_left)) {
			int r = tile_right_edge(tile_row, tile_col, tile_room);

			bumped(0, (int8_t) (r - char_x_left_coll));
		}
	}
}

// 1000:5ABE: on the right.
static void bumped_right(void)
{
	if (Char.sword == 2 || Char.direction == 0) {
		if (col_blocks(coll_col_right)) {
			int l = tile_left_edge(tile_row, tile_col, tile_room);

			bumped(-1, (int8_t) (l - char_x_right_coll));
		}
	}
}

// 1000:5A51
void check_collisions(void)
{
	if (Char.action != 2 && Char.action != 6 && (Char.frame < 0x87 || Char.frame > 0x94)) {
		if (coll_col_right < 0) {
			if (coll_col_left >= 0)
				bumped_left();
		} else {
			bumped_right();
		}
	}
}

// 1000:5FE7: standing between two walls / a gate coming down: pushed out.
void check_bumped(void)
{
	uint8_t f = Char.frame;

	if (Char.action == 7 || f == 0xF || (f > 0x6B && f < 0x6F)) {
		int col;

		tile_at_feet();
		col = tile_col;
		if (tile_type != 4) {
			int room = tile_room;

			--tile_col;
			if (tile_get(tile_row, tile_col, room) != 4)
				return;
		}
		if ((curr_row_coll_flags[tile_col] & prev_coll_flags[tile_col]) == 0xFF && gate_high_enough()) {
			bump_sound_impl();
			Char.x = (uint8_t) (Char.x - ((col <= tile_col) * 10 - 5));
		}
	}
}

// 1000:5F73: the chomper the character is in closes on it.
void chomped(void)
{
	cur_mods[tile_index] |= 0x80;
	if (Char.frame != 0xB2 && Char.room == tile_room) {
		Char.x = (uint8_t) (pop_col_to_x[tile_col + 5] + 7);
		Char.x = (uint8_t) x_facing(-((Char.direction == 0) - 7));
		Char.y = (uint8_t) pop_y_land[Char.curr_row];
		take_damage(100);
		sound_request(0x2E);
		seq_start(0x36);
		seq_step();
	}
}

// 1000:5F1F: a chomper closed on the character
void check_chompers_5f1f(void)
{
	int8_t row = Char.curr_row;
	int col;

	for (col = 0; col < 10; ++col) {
		if ((int8_t) curr_row_coll_flags[col] == -1) {
			if (tile_get(row, col, curr_row_coll_room[col]) == 0x12 && (cur_mods[tile_index] & 0x7F) == 2)
				chomped();
		}
	}
}

// 1000:5386: the knock opcodes shake the loose floors of the row above / below.
void check_knock(void)
{
	if (knock != 0) {
		loose_row_shake(Char.curr_row - (knock > 0), Char.room);   // 1000:99DD
		knock = 0;
	}
}

// 1000:89B2: the opponent's distance in front (999 in another room).
int opp_distance(void)
{
	int d;

	if (Char.room == Opp.room) {
		d = Opp.x - Char.x;
		if (Char.direction < 0)
			d = -d;
		if (d >= 0 && Char.direction != Opp.direction)
			d += 0xD;
	} else {
		d = 999;
	}
	return d;
}

// 1000:552E: the guard's blow lands.
void check_guard_hit(void)
{
	if (guard_range > 1 && Char.sword == 0 && Opp.sword != 0 && Opp.action < 2 && Char.direction != Opp.direction) {
		int d = opp_distance();

		if (d < 0)
			d = -d;
		if (d < 0x10) {
			Char.y = (uint8_t) pop_y_land[Char.curr_row];
			Char.fall_y = 0;
			seq_start(0x2F);
			seq_step();
		}
	}
}

// 1000:642B: impaled on the spikes.
static void impaled_642b(void)
{
	cur_mods[tile_index] = 0xFF;
	Char.y = (uint8_t) pop_y_land[Char.curr_row];
	Char.x = (uint8_t) (pop_col_to_x[tile_col + 5] + 0xA);
	Char.x = (uint8_t) x_facing(8);
	Char.fall_y = 0;
	sound_request(0x30);
	take_damage(100);
	seq_start(0x33);
	seq_step();
}

// 1000:77A0: running or landing onto spikes that are out (or coming
// out): impaled (1000:642B).
void check_spikes_77a0(void)
{
	uint8_t f = Char.frame;

	if (tile_get(Char.curr_row, Char.curr_col, Char.room) == 2) {
		int st = spikes_state();

		if ((st > 1 && ((f > 6 && f < 0xF) || (f > 0x21 && f < 0x28))) || ((f == 0x2B || f == 0x1A) && st != 0))
			impaled_642b();
	}
}

// ---------------------------------------------------------------------------
// Falling and landing
// ---------------------------------------------------------------------------

// 1000:76C4
void fall_speed(void)
{
	if (Char.action == 4) {
		if (leveldoor_open == 0) {
			Char.fall_y = (int8_t) (Char.fall_y + 3);
			if (Char.fall_y > 0x21)
				Char.fall_y = 0x21;
		} else {
			Char.fall_y = (int8_t) (Char.fall_y + 1);
			if (Char.fall_y > 4)
				Char.fall_y = 4;
		}
	}
}

// 1000:76F6
void fall_move(void)
{
	Char.y = (uint8_t) (Char.y + Char.fall_y);
	if (Char.action == 4) {
		Char.x = (uint8_t) x_facing(Char.fall_x);
		frame_and_col();
	}
}

// 1000:80A9: the tile above (tile_above_type) and the one at the feet
// allow a climb / hang here.
static int can_climb_here(void)
{
	int8_t m = (int8_t) cur_mods[tile_index];

	if (tile_above_type != 0x14
	    && (tile_above_type != 0xC || Char.direction < 0)
	    && tile_has_floor(tile_above_type) == 0
	    && (tile_type != 0xB || m == 0)
	    && (tile_type != 7 || Char.direction >= 0)
	    && tile_has_floor(tile_type) != 0)
		return 1;
	return 0;
}

// 1000:819D: the tile above and in front.
static int tile_above_front(void)
{
	int8_t room = (int8_t) Char.room;
	int8_t col = (int8_t) (pop_dir_front[Char.direction + 1] + Char.curr_col);

	col_front = col;
	row_above = (int8_t) (Char.curr_row - 1);
	return tile_get((int8_t) (Char.curr_row - 1), col, room);
}

// 1000:8174: the tile above and behind.
static int tile_above_behind(void)
{
	int8_t room = (int8_t) Char.room;
	int8_t col = (int8_t) (pop_dir_behind[Char.direction + 1] + Char.curr_col);

	col_behind = col;
	row_above = (int8_t) (Char.curr_row - 1);
	return tile_get((int8_t) (Char.curr_row - 1), col, room);
}

// 1000:7C78: the tile two columns in front.
int tile_two_in_front(void)
{
	int8_t room = (int8_t) Char.room;

	col_front = (int8_t) (pop_dir_front[Char.direction + 1] * 2 + Char.curr_col);
	return tile_get(Char.curr_row, col_front, room);
}

// 1000:7C05: is there something to grab above?
static int can_grab_above(void)
{
	tile_above_type = (int8_t) tile_above();
	tile_above_front();
	return can_climb_here();
}

// 1000:7C15: pushed out of a wall in front.
static void adjust_x_off_wall(void)
{
	int d = char_dist_to_front();

	if (d < 8) {
		if (tile_in_front() != 0x14) {
			d += 4;
			goto set;
		}
	}
	d = 6 - d;
set:
	Char.x = (uint8_t) x_facing(d);
	frame_and_col();
	tile_at_feet();
}

// 1000:7B61: grab a ledge on the way down.
static void grab_ledge(void)
{
	if (control_shift < 0 && Char.fall_y < 0x20 && Char.alive < 0
	    && pop_y_land[Char.curr_row] <= Char.y + 0x19) {
		uint8_t saved_x = Char.x;

		Char.x = (uint8_t) x_facing(-8);
		frame_and_col();
		if (can_grab_above() == 0) {
			Char.x = saved_x;
		} else {
			Char.x = (uint8_t) x_facing(char_dist_to_front());
			Char.y = (uint8_t) pop_y_land[Char.curr_row];
			Char.fall_y = 0;
			seq_start(0xF);
			seq_step();
			grab_timer = 0xC;
			sound_request(9);
			fell_sound_pending = 0;
		}
	}
}

// 1000:6400: a fatal landing. (Ghidra splits 6304's tail as 1000:63DC and
// 1000:640E: the hurt and fatal landings' sound, sequence and step.)
static void land_dead(void)
{
	take_damage(100);
	sound_request(0);
	seq_start(0x16);
	seq_step();
	Char.fall_y = 0;
}

// 1000:6304: landed after a fall.
static void land(void)
{
	int seq;

	fell_sound_pending = 0;
	Char.y = (uint8_t) pop_y_land[Char.curr_row];
	if (tile_at_feet() == 2) {
spikes:
		if (spikes_state() != 0) {
			impaled_642b();
			return;
		}
	} else {
		if (tile_has_floor(tile_in_front()) == 0 && char_dist_to_front() < 3)
			Char.x = (uint8_t) x_facing(-3);
		chompers_start_9910();
		if (Char.alive >= 0) {
			land_dead();
			return;
		}
		if ((char_dist_to_front() > 0xB && tile_behind() == 2) || tile_at_feet() == 2)
			goto spikes;
	}
	if (Char.fall_y < 0x16) {
soft:
		if (Char.charid < 2 && Char.sword != 2) {
			seq = 0x11;
		} else {
			Char.sword = 2;
			seq = 0x3F;
		}
		if (Char.charid == 0) {
			sound_request(0x11);
			sound_flag_456e = 1;
		}
	} else {
		if (Char.fall_y < 0x21) {
			if (Char.charid == 1)
				goto soft;
			if (Char.charid == 2)
				goto hard;
			if (take_damage(1) == 0) {
				sound_request(0x10);
				sound_flag_456e = 1;
				seq = 0x14;
				goto go;
			}
		} else {
hard:
			take_damage(100);
		}
		sound_request(0);
		seq = 0x16;
	}
go:
	seq_start(seq);
	seq_step();
	Char.fall_y = 0;
}

// 1000:7A01: stepping off an edge: the fall sequence by what the
// character was doing.
static void start_fall(void)
{
	uint8_t f = Char.frame;
	int seq;

	Char.sword = 0;
	++Char.curr_row;                        // 1000:89FB
	chompers_start_9910();
	landed_frame_4292 = f;
	if (f != 9) {
		if (f == 0xD) {
			seq = 0x13;
			goto go;
		}
		if (f == 0x1A) {
			seq = 0x12;
			goto go;
		}
		if (f == 0x2C) {
			seq = 0x15;
			goto go;
		}
		if (f > 0x50 && f < 0x56) {
			seq = 0x13;
			Char.x = (uint8_t) x_facing(5);
			frame_and_col();
			goto go;
		}
		if (f > 0x95 && f < 0xB4) {
			if (Char.charid == 2) {
				if (Char.curr_row == 3 && Char.curr_col == 0xA) {
					guard_leaves();             // 1000:8794
					return;
				}
				if (Char.fall_x < 0) {
					seq = 0x52;
					if (Char.direction < 0 && char_dist_to_front() < 8)
						Char.x = (uint8_t) x_facing(-5);
				} else {
					flag_3f2e = 0;
					seq = 0x53;
				}
			} else {
				flag_3f2e = 1;
				if (Char.direction < 0 && char_dist_to_front() < 8)
					Char.x = (uint8_t) x_facing(-5);
				seq = 0x51;
			}
			goto go;
		}
	}
	seq = 7;
go:
	seq_start(seq);
	seq_step();
	frame_and_col();
	if (tile_at_feet() == 0x14) {
		adjust_x_off_wall();
	} else if (tile_in_front() == 0x14) {
		if ((uint8_t) landed_frame_4292 == 0x2C && char_dist_to_front() < 6) {
			seq_start(0x68);
			seq_step();
		} else {
			Char.x = (uint8_t) x_facing(-1);
		}
		frame_and_col();
	}
}

// 1000:795D: no floor under a frame that needs one: fall.
static void check_floor(void)
{
	if (cur_frame.flags & 0x40) {
		if (tile_at_feet() == 0x14)
			adjust_x_off_wall();
		if (tile_has_floor(tile_type) == 0) {
			if (current_level == 0xC && counter_5080 < 0 && Char.curr_row == 0
			    && (Char.room == 2 || (Char.room == 0xD && tile_col > 5))) {
				// level 12: the floor materialises under the kid
				pop_level.tiles[selected_room][tile_index] = 1;
				redraw_tile_timer(1, tile_index);
				redraw_tile_mark(1, tile_index);
				++tile_index;
				redraw_tile_timer(1, tile_index);
				redraw_tile_mark(1, tile_index);
			} else {
				start_fall();
			}
		}
	}
}

// 1000:62A4: in the air.
static void in_air(void)
{
	if (fell_sound_pending == 0 && Char.fall_y > 0x1E) {
		sound_request(1);
		fell_sound_pending = 1;
	}
	if (Char.y < (unsigned) pop_y_land[Char.curr_row]) {
		grab_ledge();
	} else {
		if (tile_at_feet() == 0x14)
			adjust_x_off_wall();
		if (tile_has_floor(tile_type) == 0)
			++Char.curr_row;                // 1000:89FB
		else
			land();
	}
}

// 1000:7715
void check_fall_and_land(void)
{
	uint8_t action = Char.action, f = Char.frame;

	if (action == 6)
		return;
	if (action == 5) {
		if (f != 0x6D)
			return;
	} else {
		if (action == 4) {
			in_air();
			return;
		}
		if (action == 3) {
			if (f < 0x66 || f > 0x69)
				return;
			grab_ledge();
			return;
		}
		if (action == 2)
			return;
	}
	check_floor();
}

// ---------------------------------------------------------------------------
// The control tree (1000:6487)
// ---------------------------------------------------------------------------

// 1000:7F54: the movement controls are consumed.
static int controls_consume(void)
{
	ctrl_down = 0;
	ctrl_up = 0;
	ctrl_forward = 0;
	ctrl_backward = 0;
	return 1;
}

// 1000:61C4: the distance to the edge of the blocking tile looked up
// last, in the facing direction; -1 for none.
static int dist_to_edge(int8_t type)
{
	int c;

	if (type != 4 || gate_high_enough()) {
		tile_left_x = (int16_t) (pop_col_to_x[tile_col + 5] + 7);
		c = tile_edge_class(type);
		if (c != 0) {
			if (Char.direction < 0)
				return pop_edge_x_25d2[c] + char_x_left_coll - tile_left_x - 0xD;
			return pop_edge_x_25cc[c] + tile_left_x - char_x_right_coll;
		}
	}
	return -1;
}

// 1000:5E30: what is in front and how far: the distance, with
// [6781] = 1 an edge to jump from / 0 a wall to stop at / 2 nothing.
static int8_t edge_kind;                // [6781]

static int check_ahead(void)
{
	int8_t t;
	int d;

	char_col_update();
	char_image_pos();
	char_extent();
	t = (int8_t) tile_at_feet();
	if (tile_edge_class(t) != 0) {
		tile_col = Char.curr_col;
		d = dist_to_edge(t);
		if (d >= 0)
			goto got;
	}
	t = (int8_t) tile_in_front();
	if (t != 0xC || Char.direction < 0) {
		if (tile_edge_class(t) != 0) {
			tile_col = col_front;
			d = dist_to_edge(t);
			if (d >= 0) {
got:
				if (d < 0xE) {
					edge_kind = 1;
					goto done;
				}
				goto wall;
			}
		}
		if (t != 0xB) {
			if (t == 6 || t == 0x16 || t == 0xA) {
				d = char_dist_to_front();
				if (d != 0) {
					edge_kind = 0;
					goto done;
				}
			} else if (tile_has_floor(t) == 0) {
				goto none;
			}
wall:
			edge_kind = 2;
			d = 0xB;
			goto done;
		}
	}
none:
	edge_kind = 0;
	d = char_dist_to_front();
done:
	tile_type = t;
	return d;
}

// 1000:6A9D: the standing jump
static void standing_jump(void)
{
	ctrl_forward = 1;
	ctrl_up = 1;
	seq_start(3);
}

// 1000:6825: step forward (a small step)
static void step_forward(void)
{
	seq_start(0x32);
	ctrl_down = (int8_t) controls_consume();
}

// 1000:69B6: pick up (sword, potion) or step
static void pick_up_or_step(void)
{
	if (Char.frame == 0x6D) {
		if (tile_type == 0x16) {
			pickup_start(-1);              // 1000:81DE
			seq_start(0x5B);
		} else {
			pickup_start(cur_mods[tile_index] >> 5);
			seq_start(0x4E);
			// Here 69B6 also notes the potion on the copy-protection
			// level (current_level 0xF); the port never loads that level
			// (level_to_load, DIFFERENCES.md), so it is not carried.
		}
	} else {
		int d = check_ahead();

		if (edge_kind != 2)
			Char.x = (uint8_t) x_facing(d);
		if (Char.direction >= 0)
			Char.x = (uint8_t) x_facing((tile_type == 0xA) - 2);
		step_forward();
	}
}

// 1000:6968: shift with something to pick up in front / underfoot
static int try_pick_up(void)
{
	if (tile_at_feet() == 0xA || tile_type == 0x16) {
		if (tile_has_floor(tile_behind()) == 0)
			return 0;
		Char.x = (uint8_t) x_facing(-0xE);
		frame_and_col();
	}
	if (tile_in_front() != 0xA && tile_type != 0x16)
		return 0;
	pick_up_or_step();
	return 1;
}

// 1000:6E95: draw the sword
void draw_sword(void)
{
	int seq = 0x37;

	ctrl_shift = (int8_t) controls_consume();
	ctrl_forward = ctrl_shift;
	if (Char.charid == 0) {
		sound_request(0x13);
		need_fight = 0;
	} else if (Char.charid != 1) {
		seq = 0x5A;
	}
	Char.sword = 2;
	seq_start(seq);
}

// 1000:6920: start running, or the running jump
static void start_run(void)
{
	int d;

	ctrl_shift = 1;
	ctrl_forward = 1;
	d = check_ahead();
	if (d == 0) {
		if (edge_kind == 1 || Char.repeat == 0) {
			d = 0x27;
		} else {
			Char.repeat = 0;
			d = 0x2C;
		}
	} else {
		Char.repeat = 1;
		d += 0x1C;
	}
	seq_start(d);
}

// 1000:6887: forward from standing: run, or the start-run sequence
static void forward_from_standing(void)
{
	int d = check_ahead();

	if (edge_kind == 1 && tile_type != 0x12 && d < 8) {
		if (ctrl_forward < 0)
			start_run();
	} else {
		seq_start(1);
	}
}

// 1000:6836: turn around, or draw the sword on a guard behind
static void turn(void)
{
	int seq = 5;

	ctrl_backward = (int8_t) controls_consume();
	if (have_sword != 0 && guard_range > 1) {
		if (opp_distance() < 1 && char_dist_to_front() > 1) {
			Char.sword = 2;
			need_fight = 0;
			seq = 0x59;
		}
	}
	seq_start(seq);
}

// 1000:673F: down: crouch, or climb down over the edge
static void down_from_standing(void)
{
	int d;

	ctrl_down = 1;
	if (tile_has_floor(tile_in_front()) == 0 && char_dist_to_front() < 3) {
		Char.x = (uint8_t) x_facing(5);
		frame_and_col();
		return;
	}
	if (tile_has_floor(tile_behind()) == 0 && char_dist_to_front() > 7) {
		tile_above_type = (int8_t) tile_behind();
		tile_at_feet();
		if (can_climb_here() != 0
		    && (Char.direction >= 0 || tile_at_feet() != 4 || (cur_mods[tile_index] >> 2) > 5)) {
			d = char_dist_to_front();
			Char.x = (uint8_t) x_facing(d - 9);
			seq_start(0x44);
			return;
		}
	}
	step_forward();
}

// 1000:67EC: the level door: walk in
static void enter_level_door(void)
{
	Char.x = (uint8_t) (pop_col_to_x[tile_col + 5] + 0xA);
	Char.direction = -1;
	seq_start(0x46);
}

// 1000:6B5E: climb up from standing (or into a wall)
static void climb_up(void)
{
	int d, e;

	ctrl_up = (int8_t) controls_consume();
	d = check_ahead();
	if (d < 4 && edge_kind == 1)
		Char.x = (uint8_t) x_facing(d - 3);
	e = climb_x_81c6(0);
	d = char_foot_x();
	tile_get(Char.curr_row - 1, x_to_col(d + e - 6 + 7), (int8_t) Char.room);
	if (tile_type != 0x14 && tile_has_floor(tile_type) == 0)
		seq_start(0x1C);
	else
		seq_start(0xE);
}

// 1000:6D20: jump up
static void jump_up(void)
{
	int d = char_dist_to_front();

	if (d < 4) {
		if (check_ahead() < 4 && edge_kind != 1) {
			Char.x = (uint8_t) x_facing(d);
			seq_start(8);
			return;
		}
	}
	Char.x = (uint8_t) x_facing(d - 4);
	seq_start(0x18);
}

// 1000:6AF3: up with a ledge behind / in front
static void up_with_ledge(void)
{
	int d = char_dist_to_front();

	if (d < 6) {
		climb_up();
	} else if (tile_has_floor(tile_behind()) == 0) {
		up_6b3f();                              // 1000:6B3F
	} else {
		Char.x = (uint8_t) x_facing(d - 0xE);
		frame_and_col();
		jump_up();
	}
}

// 1000:6AAE: up from standing
static void up_from_standing(void)
{
	ctrl_up = (int8_t) controls_consume();
	tile_above_type = (int8_t) tile_above();
	tile_above_front();
	if (can_climb_here() == 0) {
		tile_above_type = (int8_t) tile_above_behind();
		tile_above();
		if (can_climb_here() == 0)
			climb_up();
		else
			up_with_ledge();
	} else {
		jump_up();
	}
}

// 1000:66FA: forward: the level door, else run or step
static void forward_or_door(void)
{
	if ((tile_at_feet() == 0x10 || tile_in_front() == 0x10 || tile_behind() == 0x10)
	    && pop_level.start_room != drawn_room && event_timer_4294 != 0) {   // [59B4] is the level record's start room
		enter_level_door();
		return;
	}
	if (control_x < 0)
		standing_jump();
	else
		up_from_standing();
}

// 1000:65D0: standing
static void control_standing(void)
{
	if (ctrl_shift < 0 && control_shift < 0 && try_pick_up() != 0)
		return;
	if (Char.charid != 0 && ctrl_down < 0 && ctrl_forward < 0) {
draw:
		draw_sword();
		return;
	}
	if (have_sword == 0) {
plain:
		if (control_shift < 0) {
			if (ctrl_backward >= 0) {
				if (ctrl_up >= 0) {
					if (ctrl_down >= 0) {
						if (control_x >= 0)
							return;
						if (ctrl_forward < 0)
							start_run();
						return;
					}
					goto down;
				}
				goto up;
			}
			goto back;
		}
	} else if (need_fight == 0 || control_shift < 0) {
		if (guard_range > 1) {
			int d = opp_distance();

			if (d < -10 || d > 0x59)
				goto plain;
			fight_flag_5b3e = 1;
			if (d < 0 && d > -7)
				goto back;
			if (Opp.charid != 1 || (Opp.action != 3 && (Opp.frame < 0x6B || Opp.frame > 0x75)))
				goto draw;
		}
		need_fight = 0;
		goto plain;
	}
	if (ctrl_forward < 0) {
		if (keyboard_mode_2a6e == 0 || ctrl_up >= 0) {
fwd:
			forward_from_standing();
			return;
		}
	} else {
		if (ctrl_backward < 0) {
back:
			turn();
			return;
		}
		if (ctrl_up >= 0) {
			if (ctrl_down < 0) {
down:
				down_from_standing();
				return;
			}
			if (control_x >= 0)
				return;
			goto fwd;
		}
		if (keyboard_mode_2a6e == 0 || ctrl_forward >= 0) {
up:
			forward_or_door();
			return;
		}
	}
	standing_jump();
}

// 1000:6807: frame 0x30 (a step's end?): forward with no shift -> the jump
static void control_frame_30(void)
{
	if (control_shift >= 0 && control_x < 0 && control_y >= 0)
		seq_start(0x2B);
}

// 1000:6A77: the first running frames: up + forward -> standing jump
static void control_run_start(void)
{
	if (control_y < 0 && control_x < 0)
		standing_jump();
}

// 1000:6A8A: frames 0x43..0x45
static void control_43(void)
{
	if (control_x < 0 || ctrl_forward < 0)
		standing_jump();
}

// 1000:6D6F: the running jump
static void running_jump(void)
{
	int col, x, i;

	if (Char.frame > 6) {
		x = x_facing(4);
		col = x_to_col(x);
		for (i = 0; i < 2; ++i) {
			col += pop_dir_front[Char.direction + 1];
			tile_get(Char.curr_row, col, (int8_t) Char.room);
			if (tile_type == 2 || tile_has_floor(tile_type) == 0) {
				int d = dist_to_col_front(x);
				int a = i * 0xE + d - 0xE;

				// 1000:6DE7: `cmp ax, 0FFF8h; jc` is a 16-bit unsigned
				// test: within 8 of the edge (a in -8..-1) the jump
				// goes; else it waits (a < 0x80) or, a long way past
				// (a >= 0x80), takes off 3 back
				if ((uint16_t) a < 0xFFF8) {
					if (a < 0x80)
						return;
					a = -3;
				}
				Char.x = (uint8_t) x_facing(a + 4);
				break;
			}
		}
		ctrl_up = (int8_t) controls_consume();
		seq_start(4);
	}
}

// 1000:68C1: running
static void control_running(void)
{
	int seq;

	if (control_x == 0 && (Char.frame == 7 || Char.frame == 0xB)) {
		ctrl_forward = (int8_t) controls_consume();
		seq = 0xD;
	} else if (control_x < 1) {
		if (control_y < 0) {
			if (ctrl_up >= 0)
				return;
			running_jump();
			return;
		}
		if (ctrl_down >= 0)
			return;
		ctrl_down = 1;
		seq = 0x1A;
	} else {
		ctrl_backward = (int8_t) controls_consume();
		seq = 6;
	}
	seq_start(seq);
}

// 1000:6C57: hanging: climb up
static void hang_climb_up(void)
{
	int seq = 0xA;

	ctrl_shift = (int8_t) controls_consume();
	ctrl_up = ctrl_shift;
	tile_above();
	if (((tile_type == 0xD || tile_type == 0x12) && Char.direction == 0)
	    || (tile_type == 4 && Char.direction != 0 && (cur_mods[tile_index] >> 2) < 6))
		seq = 0x49;
	seq_start(seq);
}

// 1000:6CBE: hanging: let go
static void hang_drop(void)
{
	int seq;

	ctrl_down = (int8_t) controls_consume();
	if (tile_has_floor(tile_behind()) == 0 && tile_has_floor(tile_at_feet()) == 0) {
		seq = 0x17;
	} else {
		if (tile_at_feet() == 0x14 || (Char.direction < 0 && (tile_type == 7 || tile_type == 0xC)))
			Char.x = (uint8_t) x_facing(-7);
		seq = 0xB;
	}
	seq_start(seq);
}

// 1000:6BE0: hanging (frames 0x57..0x63)
static void control_hanging(void)
{
	if (Char.alive < 0) {
		if (grab_timer == 0 && control_y < 0) {
			hang_climb_up();
			return;
		}
		if (control_shift < 0) {
			if (Char.action != 6
			    && (tile_at_feet() == 0x14 || (Char.direction == -1 && (tile_type == 7 || tile_type == 0xC)))) {
				if (grab_timer == 0)
					sound_request(8);
				seq_start(0x19);
				return;
			}
			if (tile_has_floor(tile_above()) != 0)
				return;
		}
	}
	hang_drop();
}

// 1000:655F: crouching (frame 0x6D)
static void control_crouched(void)
{
	int seq;

	if (level1_start_state == 0 || current_level != 1) {
		level1_start_state = 0;
		if (ctrl_shift < 0 && try_pick_up() != 0)
			return;
		if (control_y == 1) {
			if (ctrl_forward >= 0)
				return;
			ctrl_forward = 1;
			seq = 0x4F;
		} else {
			seq = 0x31;
		}
		seq_start(seq);
	} else if (sound_playing() == 0) {
		// level 1's start: crouched until the music ends, then the sound
		if (level1_start_state == 1) {
			sound_request(0x19);
			level1_start_state = 2;
		} else {
			level1_start_state = 0;
		}
	}
}

// 1000:7028: the fight: strike
static void fight_strike(void)
{
	int8_t f = (int8_t) Char.frame;
	int seq;

	if (f == -99 || f == -0x62 || f == -0x56 || f == -0x55 || f == -0x5B) {
		seq = Char.charid == 0 ? 0x4B : 0x3A;
	} else {
		if (f != -0x6A && f != -0x5F)
			return;
		seq = 0x42;
	}
	ctrl_shift = 1;
	seq_start(seq);
}

// 1000:7087: the fight: parry
static void fight_parry(void)
{
	int8_t f = (int8_t) Char.frame, of = (int8_t) Opp.frame;
	int id = (int8_t) Char.charid;
	int seq = 0x3E;
	int step = 0;

	if (f == -0x62 || f == -0x56 || f == -0x55 || f == -0x58 || f == -0x5B) {
		if (opp_distance() > 0x1F && id != 0) {
			fight_retreat();
			return;
		}
		if (id == 0) {
			if (of == -0x58)
				return;
			if (of != -0x69 && of != -0x68 && of != -0x5E && of == -0x67)
				step = 1;
		} else if (of != -0x68) {
			return;
		}
	} else {
		if (f != -0x59)
			return;
		seq = 0x3D;
	}
	ctrl_up = 1;
	seq_start(seq);
	if (step)
		seq_step();
}

// 1000:6E5B: the fight: advance
static void fight_advance(void)
{
	int8_t f = (int8_t) Char.frame;

	if (f == -0x62 || f == -0x56 || f == -0x55) {
		ctrl_forward = 1;
		seq_start(Char.charid == 0 ? 0x56 : 0x38);
	}
}

// 1000:6E2D: the fight: retreat
void fight_retreat(void)
{
	int8_t f = (int8_t) Char.frame;

	if (f == -0x62 || f == -0x56 || f == -0x55) {
		ctrl_backward = 1;
		seq_start(0x39);
	}
}

// 1000:6F53: the fight controls proper
static void fight_controls(void)
{
	int8_t f = (int8_t) Char.frame;
	int id = (int8_t) Char.charid;
	int seq;

	if (f == -0x5F && ctrl_shift >= 0) {
		seq = 0x39;
	} else {
		if (ctrl_shift < 0) {
			if (id == 0)
				counter_4296 = 0xF;
			fight_strike();
			if (ctrl_shift == 1)
				return;
		}
		if (ctrl_down >= 0) {
			if (ctrl_up < 0) {
				fight_parry();
				return;
			}
			if (ctrl_forward < 0) {
				fight_advance();
				return;
			}
			if (ctrl_backward >= 0)
				return;
			fight_retreat();
			return;
		}
		if (f != -0x62 && f != -0x56 && f != -0x55)
			return;
		ctrl_down = 1;
		Char.sword = 0;
		if (id == 0) {
			need_fight = 1;
			guard_notice_timer = 9;
			fight_flag_5b3e = 0;
			seq = 0x5D;
		} else if (id == 1) {
			seq = 0x5C;
		} else {
			seq = 0x57;
		}
	}
	seq_start(seq);
}

// 1000:6EDF: with the sword drawn
static void control_with_sword(void)
{
	if (Char.action > 1)
		return;
	if (tile_at_feet() == 0xB || guard_range > 1) {
		int d = opp_distance();

		// 1000:6F04: `cmp ax, 5Ah; jnc` on the 16-bit distance: a guard
		// behind the kid (d < 0) is not within 0x5A; he is fought only
		// from -4..-1 (6F15), else the kid turns (sequence 0x3C)
		if ((uint16_t) d < 0x5A)
			goto fight;
		if (d < 0) {
			if ((uint16_t) d > 0xFFFB)
				goto fight;
			seq_start(0x3C);
			return;
		}
	}
	if (Char.charid == 0 && Char.alive < 0)
		fight_flag_5b3e = 0;
	if (Char.charid < 2) {
		if (Char.frame != 0xAB)
			return;
		Char.sword = 0;
		seq_start(0x5C);
		return;
	}
fight:
	fight_controls();
}

// 1000:6487
void control_dispatch(void)
{
	uint8_t f = Char.frame;

	if (Char.alive < 0) {
		int action = Char.action;

		if (action == 5 || action == 4) {
			controls_consume();
		} else if (Char.sword == 2) {
			control_with_sword();
		} else if ((int8_t) Char.charid < 2) {
			if (f == 0xF || (f > 0x31 && f < 0x35)) {
				control_standing();
			} else if (f == 0x30) {
				control_frame_30();
			} else if (f < 4) {
				control_run_start();
			} else if (f < 0x43 || f > 0x45) {
				if (f < 0xF) {
					control_running();
				} else if (f < 0x57 || f > 99) {
					if (f == 0x6D)
						control_crouched();
				} else {
					control_hanging();
				}
			} else {
				control_43();
			}
		} else {
			guard_ai();                         // 1000:8987
		}
	} else if (f == 0xF || f == 0xA6 || f == 0x9E || f == 0xAB) {
		seq_start(0x47);
	}
}

// ---------------------------------------------------------------------------
// Controls per frame (1000:7E25 and its helpers)
// ---------------------------------------------------------------------------

// 1000:7F85 / 1000:7F66
static void controls_restore(void)
{
	ctrl_forward = saved_ctrl_forward;
	ctrl_backward = saved_ctrl_backward;
	ctrl_up = saved_ctrl_up;
	ctrl_down = saved_ctrl_down;
	ctrl_shift = saved_ctrl_shift;
}

static void controls_save(void)
{
	saved_ctrl_forward = ctrl_forward;
	saved_ctrl_backward = ctrl_backward;
	saved_ctrl_up = ctrl_up;
	saved_ctrl_down = ctrl_down;
	saved_ctrl_shift = ctrl_shift;
}

// 1000:8003: the edges.
static void edge(int8_t *ctrl, int pressed)
{
	if (*ctrl >= 0) {
		if (pressed) {
			if (*ctrl == 0)
				*ctrl = -1;
		} else {
			*ctrl = 0;
		}
	}
}

static void controls_edges(void)
{
	edge(&ctrl_forward, control_x < 0);
	edge(&ctrl_backward, control_x == 1);
	edge(&ctrl_up, control_y < 0);
	edge(&ctrl_down, control_y == 1);
	edge(&ctrl_shift, control_shift < 0);
}

// 1000:7F30: left/right become forward/backward for a character facing right.
static void controls_swap(void)
{
	int8_t t;

	control_x = (int8_t) -control_x;
	t = ctrl_forward;
	ctrl_forward = ctrl_backward;
	ctrl_backward = t;
}

// 1000:7F14
static void control_facing(void)
{
	if (Char.direction < 0) {
		control_dispatch();
	} else {
		controls_swap();
		control_dispatch();
		controls_swap();
	}
}

// 1000:7E9D: the attract demo's controls: the script DS:1034 while the
// sword is sheathed, the guard's decisions at skill 10 while it is out;
// after the level-3 shadow's switch ([4E6C]) the moves are spent and
// the kid walks left.
static void demo_controls(void)
{
	if (demo_flag_4e6c == 0) {
		if (Char.sword == 0) {
			scripted_moves(pop_demo_script);
		} else {
			guard_skill = 10;
			guard_controls_4276();
			guard_skill = 11;
		}
	} else {
		ctrl_shift = (int8_t) controls_consume();
		control_x = -1;
		ctrl_forward = -1;
	}
}

// 1000:09D0's level-0 branch: the demo's kid reached room 0x18: back to
// the title (1000:0417 with [44B2] = 0).
static void level0_end(void)
{
	start_level_arg = 0;
	level_restart_0417 = 1;
}

// 1000:7E25
void read_controls(void)
{
	int key;

	if (Char.alive < 0 && kid_hp == 0)
		Char.alive = 0;
	if (grab_timer != 0)
		--grab_timer;
	if (current_level == 0) {
		demo_controls();                        // 1000:7E9D
		control_dispatch();                     // 1000:6487
		key = pop_demo_key();                   // 1CC8:0E31: any key starts the game, Ctrl-L loads one
		if (key == 0xC) {
			if (!load_game())
				return;
		} else if (key == 0) {
			return;
		} else {
			start_level_arg = 1;
		}
		level_restart_0417 = 1;
		return;
	}
	controls_restore();
	input_read();                               // 1000:1650
	controls_edges();
	control_facing();
	controls_save();
}

// ---------------------------------------------------------------------------
// The kid's frame
// ---------------------------------------------------------------------------

// 1000:85B7: the sequence opcode F3 1: the thing picked up takes
// effect (dead_5170 counts the kind down: -1 the sword, then 0 a red
// potion, 1 a big one, 2 feather fall, 3 the inverted screen, 4 poison,
// 5 the open-door potion).
void potion_effect(void)
{
	if (Char.charid == 0 && dead_5170 != 0) {
		if (dead_5170 == -1) {
			have_sword = -1;
			sound_request(0x25);
			flags_4f84 = 0xE;
			flags_454e = 8;
		} else {
			int v = --dead_5170;

			if (v == 0) {
				if (kid_hp != kid_hp_max) {
					sound_stop_all();
					sound_request(0x21);
					kid_hp_delta = 1;
					flags_4f84 = 4;
					flags_454e = 2;
				}
			} else if (v == 1) {
				sound_stop_all();
				sound_request(0x1E);
				flags_4f84 = 4;
				flags_454e = 4;
				kid_hp_max_up();
			} else if (v == 2) {
				leveldoor_open = 1;             // 1000:17BB: feather fall
				flags_4f84 = 2;
				flags_454e = 3;
				sound_stop_all();
				sound_request(0x27);
			} else if (v == 3) {
				flags_5082 = (int16_t) ~flags_5082;     // 1000:17AC: the screen inverts
				need_redraw_4e06 = 1;
			} else if (v == 4) {
				sound_stop_all();
				sound_request(0xD);
				if (current_level == 0xF)
					kid_hp_delta = (int16_t) -((kid_hp_max + 1) >> 1);
				else
					kid_hp_delta = -1;
			} else if (v == 5) {
				tile_get(0, 0, 8);
				button_pressed(-1, 0, 0);
			}
		}
	}
}

// 1000:7D0C: fell out of the level
static void check_fell_out(void)
{
	if (Char.alive < 0 && Char.room == 0) {
		take_damage(100);
		Char.alive = 0;
		text_show_c781(1);
		Char.frame = 0xB9;
	}
}

// 1000:86F9: a dead frame
static int is_dead_frame(void)
{
	uint8_t f = Char.frame;

	return (f >= 0xB1 && f <= 0xB2) || f == 0xB9;
}

// 1000:7D36
void kid_death_step(void)
{
	check_fell_out();
	read_controls();
	if (Char.alive >= 0 && is_dead_frame()) {
		if (frozen_frames != 0) {
			sound_stop_all();
			kid_to_char();
			kid_hp_delta = kid_hp_max;
			seq_start(2);
			Char.x = (uint8_t) (Char.x + 8);
			seq_step();
			frame_and_col();
			kid_start_finish();             // 1000:4F02
		}
		if (sound_playing() == 0 || saved_state_451e == 5) {   // the death music has ended

			hp_msg_pending = 0;
			if (Char.alive < 0 || Char.alive > 5) {
				if (Char.alive == 6) {
					if (sound_flag_3188 != 0 && current_level != 0 && current_level != 0xF)
						death_music_8715();
				} else {
					if (Char.alive != 7)
						return;
					if (sound_playing() != 0)
						return;
					if (remaining_minutes == 0)
						time_up_35ff();
					if (current_level == 0 || current_level == 0xF) {
						text_frames = 0x24;
						text_frames2 = 0x24;
					} else {
						text_frames = 0x120;
						text_frames2 = 0x120;
						text_show_c758(0xAA4, 0);
					}
				}
			}
			++Char.alive;
		}
	}
}

// 1000:88BD: level 12: the shadow dies with the kid
static void check_shadow_dies(void)
{
	if (current_level == 0xC && (Opp.charid | Char.charid) == 1 && Char.alive < 0 && Opp.alive >= 0) {
		flags_4f84 = 0xF;
		flags_454e = 5;
		take_damage(100);
	}
}

// 1000:1063
void kid_frame(void)
{
	load_kid();
	frame_and_col();
	check_shadow_dies();
	kid_death_step();
	if (flags_5082 != 0 && Char.alive >= 0) {
		flags_5082 = 0;
		need_redraw_4e06 = 1;
	}
	if (level_end == 0) {
		if (Char.room != 0) {
			seq_step();
			fall_speed();
			fall_move();
			char_image_pos();
			frame_and_col();
			char_extent();
			check_guard_hit();
			get_row_collision_data();
			check_collisions();
			check_bumped();
			check_fall_and_land();
			check_press_823a();
			check_spikes_span_82ed();
			if (frozen_frames == 0) {
				check_spikes_77a0();
				check_chompers_5f1f();
			}
			check_knock();
		}
		char_to_kid();
	}
}

// 1000:1103
void guard_frame(void)
{
	if (Guard.direction != NO_GUARD) {
		load_guard();
		frame_and_col();
		check_shadow_dies();
		guard_controls_7ed9();
		if ((int8_t) Char.room == drawn_room) {
			seq_step();
			if (Char.x > 0x2B && Char.x < 0xD3) {
				fall_speed();
				fall_move();
				char_image_pos();
				frame_and_col();
				char_extent();
				guard_check_6077();
				check_fall_and_land();
				check_press_823a();
				check_spikes_span_82ed();
				check_spikes_77a0();
				guard_after_613d();
			}
		}
		char_to_guard();
	}
}

// 1000:53B5: the per-frame counters.
static void frame_counters(void)
{
	if (counter_5080 > 0) {
		if (--counter_5080 == 0)
			--counter_5080;
	}
	if (counter_3f30 > 0)
		--counter_3f30;
	if (frozen_frames > 0)
		--frozen_frames;
	if (leveldoor_open != 0) {
		if (sound_playing() == 0)
			leveldoor_open = 0;
	}
	if (current_level == 8 && Kid.room == 0x10 && event_timer_4294 != 0) {
		if (++event_timer_4294 == 0x96)
			mouse_appears_573e();
	}
}

// 1000:09D0
void game_frame(void)
{
	mobs_step();                                // 1000:9A60
	trobs_step();                               // 1000:8A00
	skeleton_wakes_491f();                      // 1000:491F
	guard_range_55dd();                         // 1000:55DD
	kid_frame();
	if (level_end == 0) {
		guard_frame();
		if (frozen_frames == 0) {
			shadow_dance_481a();                // 1000:481A
			char_entered_47d4();                // 1000:47D4
		}
		if (Kid.frame == 0xA7 || Guard.frame == 0xA7)      // 1000:1516
			sound_request(10);
		hp_apply_1436();                        // 1000:1436
		room_change_3ec7();                     // 1000:3EC7
		room_enter_1178();                      // 1000:1178
		guard_gone_3d69();                      // 1000:3D69
		if (current_level == 0) {
			if (Kid.room == 0x18) {
				level0_end();
				return;
			}
		} else if (current_level == 6) {
			if (leave_dir_4ee8 == -2) {
				Kid.y = 0xFF;           // [4558]: the kid falls into level 7 from above
				sound_stop_all();
				++next_level;
			}
		} else if (current_level == 0xC && Kid.room == 0x17) {
			++next_level;
			sound_stop_all();
			loaded_game_5a78 = 1;   // the hit points carry into level 13
		}
		timer_c5bc();                           // 1000:C5BC (at 1000:0A8A)
		if (current_level < 0xD && remaining_minutes == 0)     // 1000:0A8F
			time_up_35ff();
	}
}

int pop_level_leaving;

// The level loop's body (1000:5170), from the countdown to the spin.
int pop_level_frame(void)
{
	guard_hp_delta = 0;
	kid_hp_delta = 0;
	frame_counters();
	game_frame();
	if (level_end != 0)
		return 1;
	// 1000:5170 tests this right after game_frame: another level and no
	// sound playing, it returns before the frame's drawing (whose sound
	// start, 14BF, would otherwise be heard first: level 6's fall then
	// counted twice, to level 8)
	if (next_level != current_level && sound_playing() == 0) {
		pop_level_leaving = 1;
		return 0;
	}
	hp_flash_5780();                            // 1000:5780
	room_redraw_0aa3();                         // 1000:0AA3
	hp_flash_end_579e();                        // 1000:579E
	return 0;
}

// ---------------------------------------------------------------------------
// Small ones
// ---------------------------------------------------------------------------

// 1000:5BB9: a column's x when the looked-up tile is in the room to the
// left or right of the drawn one.
int col_left_x_5bb9(int x)
{
	if (tile_room != drawn_room) {
		if (tile_room == room_L || tile_room == room_BL)
			x -= 0x8C;
		else if (tile_room == room_R || tile_room == room_BR)
			x += 0x8C;
	}
	return x;
}

// 1000:81C6
int climb_x_81c6(int a)
{
	if (Char.direction >= 0)
		a = -a;
	return a;
}

// 1000:6B3F: up with nothing to climb: the jump sequence 0x10
void up_6b3f(void)
{
	int d;

	tile_above();
	d = char_dist_to_front();
	Char.x = (uint8_t) x_facing(d - 10);
	seq_start(0x10);
}

// 1000:81DE: a pick-up starts (the sword: -1; a potion: its kind).
void pickup_start(int what)
{
	dead_5170 = (int16_t) what;
	pickup_room_44c6 = tile_room;
	pickup_index_44f8 = tile_index;
	ctrl_shift = 1;
	cur_tiles[tile_index] = 1;
	cur_mods[tile_index] = 0;
	redraw_priority = 0x23;
	redraw_tile_timer(1, tile_index);
	redraw_tile_mark(1, tile_index);
}

// 1000:8715: the death's tune.
void death_music_8715(void)
{
	int id;

	if (Guard.charid == 1)
		id = 0x20;
	else if (fight_flag_5b3e == 0)
		id = 0x18;
	else
		id = 0x1C;
	sound_request(id);
}

// 1000:573E: level 8's mouse.
void mouse_appears_573e(void)
{
	kid_to_char();
	Char.charid = 0x18;
	Char.x = 200;
	Char.curr_row = 0;
	Char.y = (uint8_t) pop_y_land[0];
	Char.alive = -1;
	Char.direction = -1;
	guard_hp = 1;
	seq_start(0x69);
	seq_step();
	char_to_guard();
}

// 1000:C758: a message replaces the text line (1CC8:3790 clears the
// text area, 1CC8:3DE7 prints it; pop_text.c); 1000:C781 clears it,
// with the timers when asked.
void text_show_c758(int msg, int n)
{
	text_msg = (int16_t) msg;
	pop_text_message(msg, n);
}

void text_show_c781(int clear_timers)
{
	text_msg = 0;
	pop_text_band_clear();
	if (clear_timers != 0) {
		text_frames = 0;
		text_frames2 = 0;
	}
}

// 1000:35FF: the time ran out: the "time has run out" scene (1000:20BD
// stops the sound; 1CC8:1781 / 1000:3638 draw it) and the title.
void time_up_35ff(void)
{
	if (quiz_passed_12a == 0)
		game_over_35ff = 1;
	start_level_arg = 0;
	level_restart_0417 = 1;
}

// ---------------------------------------------------------------------------
// The tile under the character (1000:823A) and the spikes it spans (1000:82ED)
// ---------------------------------------------------------------------------

// 1000:823A: buttons and loose floors under the feet (or above a
// hanging kid).
void check_press_823a(void)
{
	uint8_t f = Char.frame, a = Char.action;

	if ((f < 0x57 || f > 99) && (f < 0x87 || f > 0x8C)) {
		if (a != 7 && a != 5 && a > 1)
			return;
		if (f == 0x4F && tile_above() == 0xB) {
			torch_flicker_set(1);           // 1000:98D2(1): the loose floor above shakes
		} else {
			if ((cur_frame.flags & 0x40) == 0)
				return;
			tile_at_feet();
		}
	} else {
		tile_above();
	}
	if (tile_type == 0xF || tile_type == 6) {
		if (Char.alive < 0)
			button_pressed(-1, 0, 1);       // 1000:9650
		else
			button_breaks();                // 1000:96D6
	} else if (tile_type == 0xB) {
		sound_flag_456e = 1;
		torch_flicker_set(1);
	}
}

// 1000:82ED: spikes under the columns the image spans come out.
void check_spikes_span_82ed(void)
{
	int right = x_to_col(char_x_right), col;

	if (right >= 0) {
		int8_t room = (int8_t) Char.room;

		for (col = x_to_col(char_x_left); col <= right; ++col) {
			int row = Char.curr_row;
			int again;

			do {
				again = 0;
				if (tile_get(row, col, room) == 2) {
					spikes_trigger(tile_index, tile_room);      // 1000:92E0
				} else if (tile_has_floor(tile_type) == 0 && tile_room != 0 && room == tile_room) {
					++row;
					again = 1;
				}
			} while (again);
		}
	}
}

// 1000:0AA3: the room is redrawn (this port composes it from the state:
// only what the routine changes is here) and the message timers run.
void room_redraw_0aa3(void)
{
	if (redraw_all_4ed2 == 0) {
		if (room_changed_4f86 != 0) {
			drawn_room = next_room_request;
			// 1000:18FE on the palace levels (the wall shades, in
			// pop_room_draw), then 1000:4FF3(1)
			pop_render_room(1);
		} else if (need_redraw_4e06 != 0) {
			need_redraw_4e06 = 0;
			pop_render_room(0);                 // 1000:4FF3(0): no clear, the tiles cover
		} else {
			pop_render_frame();                 // 1000:BBC4 / BCB7
		}
	} else {
		pop_render_room(0);                     // 1000:4FF3(0)
		redraw_all_4ed2 = 0;
	}
	play_pending_sound_14bf();                  // 1000:14BF
	if (text_frames2 == 1) {
		if (text_frames == 0x24 || text_frames == 0x120) {
			start_level_arg = 0;
			level_restart_0417 = 1;             // 1000:0417: back to the title / the level
			return;
		}
		text_show_c781(1);
	} else {
		if (text_frames2 == 0)
			return;
		if (text_frames == 0x4A4)
			return;
		--text_frames2;
		if (text_frames != 0x120)
			return;
		if ((unsigned) text_frames2 > 0x47)
			return;
		if ((unsigned) text_frames2 % 0xC < 4) {
			if ((unsigned) text_frames2 % 0xC != 3)
				return;
			text_show_c758(0xAA4, 0);           // the death message blinks
			// 1CC8:6698: the tune restarts
			return;
		}
		text_show_c781(0);
	}
}

// 1000:14BF: the frame's requested sound starts, if it may cut the
// current one.
// DS:25EC[id]: whether a new sound may cut the one playing. The exit
// door's routine writes entry 15's at run time (1000:903C / 9093: the
// closing rumble may be cut by the slam once the door is four steps
// down), so that one is the variable, not the table's initial 0.
static int sound_interruptible(int id)
{
	return id == 0xF ? leveldoor_sound_25fb != 0 : pop_sound_interrupt[id] != 0;
}

void play_pending_sound_14bf(void)
{
	if (sound_pending >= 0) {
		if (sound_playing() == 0
		    || (sound_interruptible(saved_state_451e) && pop_sound_prio[sound_pending] <= pop_sound_prio[saved_state_451e])) {
			saved_state_451e = sound_pending;
			sound_start(sound_pending);
		}
	}
	sound_pending = -1;
}

// ---------------------------------------------------------------------------
// The hotkeys (1000:05A1), after the controls are read
// ---------------------------------------------------------------------------

// `key` is the keyboard's code (input.md: the Ctrl letters, Esc, Space,
// L), 0 for none; the pad has none but the pause overlay sends the
// same codes. The parts that need the title, the save file or the
// cheats are stubs for now (level flow, R18).
void hotkeys_05a1(int key)
{
	if (start_level_arg == 0 && (key != 0 || control_shift != 0)) {
		// the attract: any key starts the game; Ctrl-L loads one (and
		// nothing happens when there is none to load)
		if (key == 0xC) {
			if (!load_game())
				return;
		} else {
			start_level_arg = 1;
		}
		level_restart_0417 = 1;
		return;
	}
	if (remaining_minutes != 0 && Kid.alive > 6 && (control_shift != 0 || key == 0xD))
		key = 1;                                // dead: Shift or Enter restart the level
	if (key == 0)
		return;
	if (key == 0x12) {                          // Ctrl-R: the title (1000:070C)
		start_level_arg = 0;
		if (quiz_after_level_12e != -1)
			quiz_after_level_12e = 2;
		level_restart_0417 = 1;
		return;
	}
	if (key > 0x12) {
		hotkeys_07a5(key);
		return;
	}
	if (key == 1) {                             // Ctrl-A: restart the level
		if (current_level != 0xF) {
			sound_stop_all();
			level_end = 1;
		}
	} else if (key == 7) {                      // Ctrl-G: save (1000:06B0; Ghidra's 1000:06AD starts mid-instruction)
		// the original allows levels 3..13 (current_level > 2 && < 0xE);
		// the port any level of the game, 1..14 (DIFFERENCES.md "Save
		// file"), never the demo's 0 or the quiz's 15
		if (current_level >= 1 && current_level <= 14)
			save_game_1f13();
	} else if (key == 0xA) {                    // Ctrl-J: the joystick (1CC8:1574 finds none here)
		text_show_c758(0xB56, 0);               // "JOYSTICK NOT FOUND"
		text_frames = 0x18;
		text_frames2 = 0x18;
	} else if (key == 0xB) {                    // Ctrl-K: the keyboard (1000:06F5)
		keyboard_control = 0;
		keyboard_mode_2a6e = 1;
		text_show_c758(0xB6A, 0);               // "KEYBOARD MODE"
		text_frames = 0x18;
		text_frames2 = 0x18;
	}
}

// 1000:0984: the cheat keys above 'T'.
static void cheats_0984(int key)
{
	int args[3];

	switch (key) {
	case 0x57:                                  // W (1000:08CC -> 17BB): the level door opens
		leveldoor_open = 1;
		flags_4f84 = 2;
		flags_454e = 3;
		sound_stop_all();
		sound_request(0x27);
		break;
	case 0x63:                                  // c (1000:0809): the rooms right, above, below
		args[0] = room_R;
		args[1] = room_A;
		args[2] = room_B;
		pop_text_message_fmt((const char *) pop_cheat_msgs, args, 3);
		text_frames = 0x18;
		text_frames2 = 0x18;
		break;
	case 0x68:                                  // h (1000:08D3): the room to the left
		hud_hitpoints_draw(10, 0);
		next_room_request = (int8_t) room_L;
		break;
	case 0x6A:                                  // j (1000:08E7): to the right
		hud_hitpoints_draw(10, 0);
		next_room_request = (int8_t) room_R;
		break;
	case 0x6B:                                  // k (1000:08B5): the guard dies
		guard_hp_delta = (int16_t) -guard_hp;
		Guard.alive = 0;
		break;
	case 0x6E:                                  // n (1000:0907): below
		hud_hitpoints_draw(10, 0);
		next_room_request = (int8_t) room_B;
		break;
	case 0x72:                                  // r (1000:0898): the dead kid rises
		if (Kid.alive > 0) {
			frozen_frames = 0x14;
			Kid.alive = -1;
			text_show_c781(1);
		}
		break;
	case 0x75:                                  // u (1000:08F7): above
		hud_hitpoints_draw(10, 0);
		next_room_request = (int8_t) room_A;
		break;
	default:
		break;
	}
}

// 1000:07CA: the cheat keys ("improved" on the command line, [12C]),
// reached after every key on the levels but 15. The port carries them
// for the host's scripted walks; the pad has no keys for them
// (DIFFERENCES.md).
static void cheats_07ca(int key)
{
	int args[4];

	switch (key) {
	case 0x54:                                  // T: a hit point more
		sound_request(0x1E);
		flags_4f84 = 4;
		flags_454e = 4;
		kid_hp_max_up();
		break;
	case 0x2B:                                  // + (1000:0892): a minute more
		++remaining_minutes;
		text_frames = 0;
		text_frames2 = 0;
		hp_msg_pending = 1;
		break;
	case 0x2D:                                  // - (1000:0877): a minute less
		if (remaining_minutes > 1)
			--remaining_minutes;
		text_frames = 0;
		text_frames2 = 0;
		hp_msg_pending = 1;
		break;
	case 0x42:                                  // B (1000:0917): the room drawn or not
		blind_4eb2 = (int16_t) (blind_4eb2 == 0);
		if (blind_4eb2 == 0)
			redraw_all_4ed2 = 1;
		break;
	case 0x43:                                  // C: the diagonal rooms
		args[0] = room_AL;
		args[1] = room_AR;
		args[2] = room_BL;
		args[3] = room_BR;
		pop_text_message_fmt((const char *) pop_cheat_msgs + 12, args, 4);
		text_frames = 0x18;
		text_frames2 = 0x18;
		break;
	case 0x49:                                  // I (1000:08C5 -> 17AC): the page flip toggled, a redraw
		flags_5082 = (int16_t) ~flags_5082;
		need_redraw_4e06 = 1;
		break;
	case 0x53:                                  // S (1000:0940): a hit point back
		if (kid_hp != kid_hp_max) {
			sound_request(0x21);
			kid_hp_delta = 1;
			flags_4f84 = 4;
			flags_454e = 2;
		}
		break;
	default:
		if (key > 0x54)
			cheats_0984(key);
		break;
	}
}

// 1CC8:66D5: the volume [3188] (at most 0xF); on a change the drivers'
// volume calls, the speaker gated.
void sound_volume_66d5(int v)
{
	int before = sound_flag_3188;

	if (v > 0xF)
		v = 0xF;
	sound_flag_3188 = (int16_t) v;
	if (v != before)
		sound_volume(v);
}

// 1000:066C: Esc asks for the pause, unless a cutscene runs; the input
// read holds there (1000:1650, the platform's input_read).
void pause_066c(void)
{
	if (in_cutscene_44c4 == 0)
		pause_507a = 1;
}

// 1000:07A5: the other keys; then the cheat keys and the key's message
// (1000:0679's tail, reached from every branch).
void hotkeys_07a5(int key)
{
	int msg = 0;

	if (key == 0x13) {                          // Ctrl-S: sound on / off
		sound_volume_66d5((sound_flag_3188 == 0) * 0xF);
		msg = sound_flag_3188 != 0 ? 0xB1E : 0xB28;     // "SOUND ON" / "SOUND OFF"
	} else if (key == 0x16) {                   // Ctrl-V: the version
		msg = 0x112;
	} else if (key == 0x1B) {                   // Esc: pause
		pause_066c();
	} else if (key == 0x20) {                   // Space: the time left (1000:0690)
		hp_msg_pending = 1;
	} else if (key == 0x4C && (current_level < 4 || cheats != 0)) {     // L: the next level
		if (current_level == 0xE) {
			next_level = 1;
		} else if (current_level != 0xF) {
			next_level = (int16_t) (current_level + 1);
			if (cheats == 0 && remaining_minutes > 0xF) {
				remaining_minutes = 0xF;
				remaining_frames = 0x2CF;
			}
		}
		sound_stop_all();
	}
	if (cheats != 0 && current_level != 0xF)
		cheats_07ca(key);
	if (msg != 0) {
		text_show_c758(msg, 0);
		text_frames = 0x18;
		text_frames2 = 0x18;
	}
}
