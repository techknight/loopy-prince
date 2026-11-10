// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// See pop_render.h. The object list and its drawing are the original's
// (1000:C49C, C537, C033, 1000:C0AA, C108, C196, C33C; the characters'
// entries from 1000:C404 / 1000:C438 (1000:C3B6 / 1000:C3DD) with 51F6 /
// 52C5's marks and 8385's clipping, the sword 88F8, the blood 882E with
// 1000:87F1's restore, the mirror 541C, the falling floors 1000:9DAB /
// 9DE2 / 1000:9EDB), the frame's flush 1000:BCB7, the hit points
// 1000:13C6; cited inline.
//

#include <string.h>

#include "pop_render.h"
#include "pop_draw.h"
#include "pop_room.h"
#include "pop_char.h"
#include "pop_kid.h"
#include "pop_objects.h"
#include "pop_vars.h"
#include "pop_tables.h"
#include "pop_gfx.h"

#ifdef POP_HOST
#include <stdio.h>
int pop_render_debug;
#define DBG(...) do { if (pop_render_debug) fprintf(stderr, __VA_ARGS__); } while (0)
#else
#define DBG(...) do { } while (0)
#endif

// ---------------------------------------------------------------------------
// The object list (17-byte records at DS:5D9C, count [44AC])
// ---------------------------------------------------------------------------

typedef struct {
	int8_t xhi;             // +0: x / 8 (1000:7664)
	int8_t xlo;             // +1: x % 8
	int16_t y;              // +2
	uint8_t slot;           // +4
	uint8_t image;          // +5
	int8_t direction;       // +6
	uint8_t type;           // +7: 0 the kid, 1 the shadow, 2 a guard, 3 the sword, 4 the mirror's kid, 5 the blood, 0x80 | t a falling floor
	int16_t clip_top;       // +8  [44C0]
	int16_t clip_bottom;    // +A  [427E]
	int16_t clip_left;      // +C  [44A0]
	int16_t clip_right;     // +E  [44BA]
	uint8_t tile;           // +10 [451C]: the tile it belongs to (0x1E none)
} obj_t;

#define OBJ_MAX 50
static obj_t objs[OBJ_MAX];
static int nobjs;                        // [44AC]
static int8_t obj_tile;                  // [451C]

// 1000:7664: a 320-grid x as (x / 8, x % 8) with the sign kept on the
// eighths (the original's odd rounding for negatives is reproduced).
static void split_x(int8_t *hi, int8_t *lo, int x)
{
	POP_DRAW_TAG("split_x");
	if (x < 0) {
		int u = -x;

		*hi = (int8_t) -((u >> 3) + 1);
		*lo = (int8_t) -(((0xFFFF - x) % 8) - 7);
	} else {
		*hi = (int8_t) (x >> 3);
		*lo = (int8_t) (x % 8);
	}
}

// 1000:C537
static void obj_mark(int i)
{
	POP_DRAW_TAG("obj_mark");
	objs[i].tile = (uint8_t) obj_tile;
	if ((uint8_t) obj_tile < 0x1E)
		obj_tiles_3680[obj_tile] = 1;
}

// 1000:C49C: the drawn character as an object.
static void obj_add_char(int type)
{
	POP_DRAW_TAG("obj_add_char");
	obj_t *o;

	if (nobjs >= OBJ_MAX)
		return;                                 // 1CC8:0C40 "ObjTable Overflow" in the original
	o = &objs[nobjs];
	o->type = (uint8_t) type;
	split_x(&o->xhi, &o->xlo, char_x2);
	o->y = char_y_draw;
	o->clip_top = clip_44c0;
	o->clip_bottom = clip_427e;
	o->clip_left = clip_44a0;
	o->clip_right = clip_44ba;
	o->slot = char_slot;
	o->image = char_image;
	o->direction = char_direction_copy;
	obj_mark(nobjs);
	++nobjs;
}

// 1000:726C: a (row, col) as a tile index, 0x1E outside
static int tile_index_of(int row, int col)
{
	int i;

	if (row < 3 && col < 10 && col >= 0)
		i = row < 0 ? -(col + 1) : pop_row_tilebase[row] + col;
	else
		i = 0x1E;
	return i < 0 ? 0x1E : i;
}

// 1000:7234: the same with the row above kept negative (-(col + 1)), for
// the marks.
static int tile_index_7234(int row, int col)
{
	if (row < 3 && col < 10 && col >= 0)
		return row < 0 ? -(col + 1) : pop_row_tilebase[row] + col;
	return 0x1E;
}

// 1000:9135 / 9163: the marks of the pieces drawn over a character.
static void mark_45de(int flag, int index)
{
	POP_DRAW_TAG("mark_45de");
	if (index < 0x1E) {
		if (index < 0)
			redraw_tiles_neg[-(index + 1)] = (uint8_t) flag;
		else
			redraw_tiles_45de[index] = (uint8_t) flag;
	}
}

static void mark_4e18(int flag, int index)
{
	POP_DRAW_TAG("mark_4e18");
	if (index < 0x1E) {
		if (index < 0)
			redraw_tiles_neg[-(index + 1)] = (uint8_t) flag;
		else
			redraw_tiles_4e18[index] = (uint8_t) flag;
	}
}

// 1000:91BF
static void mark_60ee(int flag, int index)
{
	POP_DRAW_TAG("mark_60ee");
	if (index < 0x1E && index >= 0)
		redraw_tiles_60ee[index] = (uint8_t) flag;
}

// 1000:8547: the tile the character's picture belongs to.
static void char_obj_tile(void)
{
	POP_DRAW_TAG("char_obj_tile");
	uint8_t f = Char.frame, a = Char.action;
	int row, col;

	if (a == 1) {
		row = char_bottom_row;
		col = char_col_left;
	} else {
		row = Char.curr_row;
		col = Char.curr_col;
	}
	if ((f > 0x86 && f < 0x95) || a == 2 || a == 3 || a == 4 || a == 6)
		--col;
	obj_tile = (int8_t) tile_index_of(row, col);
}

// 1000:853A: a stuck button lifts the picture a line.
static void char_on_button(void)
{
	POP_DRAW_TAG("char_on_button");
	if (tile_at_feet() == 5)
		++Char.y;
}

// 1000:51F6: the foreground of the tiles the character covers is drawn
// again over him each frame: a drawn sword widens the range a column on
// its side; for the kid the range of the frame before is merged in, so
// the tiles he left are cleaned up.
static void mark_tiles_51f6(void)
{
	POP_DRAW_TAG("mark_tiles_51f6");
	int top, left, right, row, col;

	if (Char.sword > 1) {
		if (Char.direction < 0) {
			int v = char_col_left - 1;

			char_col_left = (int16_t) (v < 0 ? 0 : v);
		} else {
			int v = char_col_right + 1;

			char_col_right = (int16_t) (v > 9 ? 9 : v);
		}
	}
	if (Char.charid == 0) {
		top = char_top_row < prev_top_row_4548 ? char_top_row : prev_top_row_4548;
		right = char_col_right > prev_col_right_4528 ? char_col_right : prev_col_right_4528;
		left = char_col_left < prev_col_left_44c8 ? char_col_left : prev_col_left_44c8;
	} else {
		top = char_top_row;
		right = char_col_right;
		left = char_col_left;
	}
	for (row = top; row <= char_bottom_row; ++row)
		for (col = left; col <= right; ++col)
			mark_60ee(1, tile_index_7234(row, col));
	if (Char.charid == 0) {
		prev_top_row_4548 = char_top_row;
		prev_col_right_4528 = char_col_right;
		prev_col_left_44c8 = char_col_left;
	}
}

// 1000:52C5: the frames drawn behind a tile's pieces: hanging / climbing
// (frames 0x4E, 0x4F, 0x89..0x90, the actions 2, 3, 4, 6, and 5 with
// frames 0x66..0x6A) mark the tiles of the character's rows for
// 1000:BF81, the climb itself (0x89..0x90) for 1000:BF06.
static void mark_tiles_52c5(void)
{
	POP_DRAW_TAG("mark_tiles_52c5");
	uint8_t f = Char.frame, a = Char.action;
	void (*mark)(int, int) = mark_45de;

	if (f == 0x4E || f == 0x4F) {
		;
	} else if (f >= 0x89 && f <= 0x90) {
		mark = mark_4e18;
	} else if (a != 2 && a != 3 && a != 4 && a != 6) {
		if (a != 5)
			return;
		if (f < 0x66 || f > 0x6A)
			return;
	}
	for (tile_col = char_col_right; tile_col >= char_col_left; --tile_col) {
		if (a != 2)
			mark(1, tile_index_7234(char_bottom_row, tile_col));
		if (char_top_row != char_bottom_row)
			mark(1, tile_index_7234(char_top_row, tile_col));
	}
}

// 1000:8385: the clip rectangle: behind a wall, a doortop, a mirror.
static void char_clip(void)
{
	POP_DRAW_TAG("char_clip");
	uint8_t f = Char.frame, a = Char.action;
	int room = (int8_t) Char.room, row = Char.curr_row;
	int t, col;

	clip_44a0 = 0;                              // 1000:764F
	clip_44c0 = 0;
	clip_44ba = 0x140;
	clip_427e = 0xC0;
	if (f < 0xE0 || f > 0xE4) {
		t = tile_get(char_top_row, char_col_left, room);
		if ((t == 0x14 || tile_has_floor(tile_type))
		    && ((a == 0 && (f == 0x4F || f == 0x51))
		        || (t = tile_get(char_top_row, char_col_right, room), t == 0x14 || tile_has_floor(tile_type)))) {
			int r = row + 1;

			if (r == 1 || ((unsigned) pop_y_rows_23a4[r] < char_y_draw && pop_y_rows_23a4[r] - 0xF < char_top_y)) {
				char_top_y = pop_y_rows_23a4[r];
				clip_44c0 = pop_y_rows_23a4[r];
			}
		}
		col = col_at_7538(char_x_left_coll - 4);
		t = tile_get(row, col + 1, room);
		if (t == 7 || tile_type == 0xC
		    || ((t = tile_get(row, col, room), t == 7 || tile_type == 0xC) && a != 3
		        && (a != 4 || f != 0x6A) && (a != 5 || f != 0x6B)
		        && (Char.direction >= 0 || (a != 2 && a != 6 && (a != 1 || f < 0x89 || f > 0x8C))))) {
			clip_44ba = (int16_t) (tile_col * 0x20 + 0x20);
		} else {
			int c2 = col_at_7538(char_x_right_coll);    // 1000:7538, not 7526

			t = tile_get(row, c2, room);
			if (t != 0x14) {
				if (tile_type != 0xD)
					return;
				if (Char.direction != 0)
					return;
			}
			t = tile_get(char_top_row, c2, room);
			if (t != 0x14 && tile_type != 0xD)
				return;
			if (room != tile_room)
				return;
			clip_44ba = (int16_t) (tile_col << 5);
		}
	} else {
		clip_44c0 = (int16_t) (clip_4254 + 1);
		clip_44ba = clip_4ea2;
	}
}

// 1000:882E: the blood of a hit.
static void obj_add_blood(void)
{
	POP_DRAW_TAG("obj_add_blood");
	uint8_t f = Char.frame;
	int dx;

	if (f == 0xB2)
		return;
	// 1000:87B4 / 87F1 save and restore the drawing state around this
	obj_tile = -1;
	if (f == 0xB9 || (f > 0x69 && f < 0x6F)) {
		char_y_draw = (uint8_t) (char_y_draw + 4);
		dx = 5;
	} else if (f == 0xB1) {
		dx = -5;
	} else {
		char_y_draw = (uint8_t) (char_y_draw - ((Char.charid == 0) * 4 + 0xB));
		dx = 5;
	}
	if (char_direction_copy < 0)                // 1000:737C
		dx = -dx;
	char_x2 = (int16_t) (char_x2 + dx);
	if (Char.charid == 0) {
		char_slot = 2;
		char_image = 0xDA;
	} else {
		char_slot = 5;
		char_image = 1;
	}
	clip_44a0 = 0;                              // 1000:764F
	clip_44c0 = 0;
	clip_44ba = 0x140;
	clip_427e = 0xC0;
	obj_add_char(5);
}

// 1000:88F8: the sword the frame holds (DS:1824: image, dx, dy per
// sword frame index).
static void obj_add_sword(void)
{
	POP_DRAW_TAG("obj_add_sword");
	uint8_t f = Char.frame;
	unsigned k;

	if (!(((f > 0xE4 && f < 0xEE) || Char.sword != 0) || (Char.charid == 2 && Char.alive < 0)))
		return;
	k = cur_frame.sword & 0x3F;
	DBG("  sword: frame %02x k %u image %d\n", f, k, k ? (int8_t) pop_sword_table[k * 3] : -2);
	if (k == 0)
		return;
	char_image = pop_sword_table[k * 3];
	if ((int8_t) char_image == -1)
		return;
	char_x2 = (int16_t) pop_x_scale_c716(char_x2);
	{
		int dx = (int8_t) pop_sword_table[k * 3 + 1];

		if (char_direction_copy < 0)
			dx = -dx;
		char_x2 = (int16_t) (char_x2 + dx);
	}
	char_y_draw = (uint8_t) (char_y_draw + (int8_t) pop_sword_table[k * 3 + 2]);
	char_slot = 0;
	DBG("  sword obj: x2 %d ydraw %d clip l %d t %d r %d b %d\n", char_x2, char_y_draw, clip_44a0, clip_44c0, clip_44ba, clip_427e);
	obj_add_char(3);
}

// 1000:C404 / C438: a character's objects.
static void obj_add_character(int guard)
{
	POP_DRAW_TAG("obj_add_character");
	int type;

	if (guard)
		guard_to_char();
	else
		kid_to_char();
	frame_and_col();
	char_image_pos();
	char_on_button();
	char_extent();
	char_obj_tile();
	mark_tiles_51f6();
	mark_tiles_52c5();
	char_clip();
	DBG("char %s frame %02x x %02x y %02x dir %d room %d row %d col %d | top_row %d bottom_row %d col_l %d col_r %d xl %d xr %d | clip l %d t %d r %d b %d | x2 %d ydraw %d img %d slot %d\n",
	    guard ? "guard" : "kid", Char.frame, Char.x, Char.y, Char.direction, Char.room, Char.curr_row, Char.curr_col,
	    char_top_row, char_bottom_row, char_col_left, char_col_right, char_x_left_coll, char_x_right_coll,
	    clip_44a0, clip_44c0, clip_44ba, clip_427e, char_x2, char_y_draw, char_image, char_slot);
	if (guard) {
		if (Char.charid == 1) {
			if (current_level == 4 && Char.room == 4)
				clip_44a0 = 0x89;               // the mirror's edge
			type = 1;
		} else {
			type = 2;
		}
	} else {
		type = 0;
	}
	obj_add_char(type);
	if ((guard ? guard_hp_delta : kid_hp_delta) < 0)
		obj_add_blood();                        // 1000:C3B6 / C3DD: on a hit this frame
	// the blood changed the drawing state; the sword wants the character's
	if (guard)
		guard_to_char();
	else
		kid_to_char();
	frame_and_col();
	char_image_pos();
	char_on_button();
	char_extent();
	char_obj_tile();
	char_clip();
	if (guard && Char.charid == 1 && current_level == 4 && Char.room == 4)
		clip_44a0 = 0x89;
	obj_add_sword();
}

// 1000:54DF: the reflection's record from the kid's.
static void mirror_kid(void)
{
	POP_DRAW_TAG("mirror_kid");
	int8_t x = (int8_t) (pop_col_to_x[Char.curr_col + 5] + 0xA);
	int d = char_dist_to_front();

	if (Char.direction >= 0)
		d = ~d + 0xE;
	mirror_dist_3f16 = (int8_t) (d - 2);
	Char.x = (uint8_t) (x * 2 - Char.x);
	Char.direction = (int8_t) ~Char.direction;
}

// 1000:548E: the shadow steps out of the mirror (level 4; the kid jumped
// into it, 1000:5B32 set [449A]): the kid's reflection becomes the guard
// record, a shadow (charid 1) with the kid's full hit points; the kid is
// left with one. The original does it here, in the draw.
static void shadow_from_mirror(void)
{
	POP_DRAW_TAG("shadow_from_mirror");
	kid_to_char();
	frame_load();
	mirror_kid();
	flag_449a = 0;
	Char.charid = 1;
	sound_request(0x2D);
	char_to_guard();
	guard_hp = kid_hp_max;
	guard_hp_max = kid_hp_max;
	kid_hp = 1;
	hud_kid_draw(kid_hp_max, 1);
	hud_hitpoints_draw(guard_hp_max, guard_hp);
}

// 1000:541C: the kid's reflection in a mirror.
static void obj_add_mirror(void)
{
	POP_DRAW_TAG("obj_add_mirror");
	if (flag_449a == -1) {
		shadow_from_mirror();
		return;
	}
	if (tile_at_feet() == 0xD) {
		kid_to_char();
		frame_load();
		mirror_kid();
		if (mirror_dist_3f16 >= 0) {
			unsigned yl;

			char_image_pos();
			clip_44a0 = 0;
			clip_44c0 = 0;
			clip_44ba = 0x140;
			clip_427e = 0xC0;
			yl = (unsigned) pop_y_rows_23a6[Char.curr_row];
			if (yl < char_y_draw) {
				clip_44c0 = (int16_t) yl;
				clip_44a0 = (int16_t) (Char.curr_col * 0x20 + 9);
				obj_add_char(4);
			}
		}
	}
}

// 1000:9DE2 / 9EDB: a falling floor as an object; the tile to its right
// (this row and the row the floor's top is in) gets its pieces drawn
// over the floor and its foreground again (1000:9135 / 91BF).
static void obj_add_mob(const uint8_t *m)
{
	POP_DRAW_TAG("obj_add_mob");
	unsigned y = m[1], room = m[2];
	int row, row2, col, t;
	obj_t *o;

	if (room == (unsigned) drawn_room) {
		if (y > 0xD1)
			return;
	} else if (room == (unsigned) room_B) {
		int a = (int8_t) y;

		if (a < 0)
			a = -a;
		if (a > 0x11)
			return;
		y = (uint8_t) (y - 0x40);
	} else if (room == (unsigned) room_A) {
		if (y < 0xAE)
			return;
		y = y - 0xBD;
	} else {
		return;
	}
	col = m[0] >> 2;
	row = y_to_row((int) y);
	obj_tile = (int8_t) tile_index_of(row, col);
	t = tile_index_7234(row, col + 1);
	mark_45de(1, t);
	mark_60ee(1, t);
	row2 = y_to_row((int) y - 0x12);
	if (row2 != row) {
		t = tile_index_7234(row2, col + 1);
		mark_45de(1, t);
		mark_60ee(1, t);
	}
	if (nobjs >= OBJ_MAX)
		return;
	o = &objs[nobjs];
	o->type = (uint8_t) (m[4] | 0x80);
	o->xhi = (int8_t) m[0];                 // the column * 4: x = column * 32
	o->xlo = 0;
	o->y = (int16_t) y;
	o->slot = 6;
	o->image = 10;
	o->clip_top = 0;
	o->clip_left = 0;
	o->clip_right = 0x28;
	o->direction = -1;
	obj_mark(nobjs);
	++nobjs;
}

// 1000:C108: does object b draw after object a? (the kid last within a
// tile; falling floors by y; else by y)
static int obj_after(int b, int a)
{
	const obj_t *oa = &objs[a], *ob = &objs[b];

	if (oa->type == 1)
		return 1;
	if (ob->type == 1)
		return 0;
	if (oa->type == 0x80 && ob->type == 0x80)
		return oa->y < ob->y;
	return ob->y < oa->y;
}

// 1000:C196 (with 1000:C33C's unpacking of the entry into the drawing
// state): the object into the sprite list, peeled.
static void queue_object(int i)
{
	POP_DRAW_TAG("queue_object");
	const obj_t *o = &objs[i];
	int type = o->type;
	int mode = 0x10;
	int xlo = o->xlo, xhi = o->xhi, y = o->y, image = o->image + 1, slot = o->slot;

	char_direction_copy = o->direction;         // 1000:C33C
	clip_44c0 = o->clip_top;
	clip_427e = o->clip_bottom;
	clip_44a0 = o->clip_left;
	clip_44ba = o->clip_right;
	if (type == 0 || type == 4) {
		if ((int8_t) o->image == -1)
			return;
		if (counter_5080 != 0 && counter_5080 % 2 == 0)
			goto shadow;
	} else if (type == 1) {
shadow:
		// 1000:C1FF: the kid flashing after the merge (and the shadow):
		// the flash's last even step plays sound 0x29 (level 12)
		if (counter_5080 == 2)
			sound_request(0x29);
		pop_list_add_sprite(1, 2, y, xlo, xhi, image, slot);
		pop_list_add_sprite(1, 3, y, xlo + 1, xhi, image, slot);
		return;
	} else if (type == 3) {
		mode = 0x10;
		if (pop_guard_type_by_level[current_level] == 2 && Kid.direction != o->direction)
			mode = 0x4F;                        // the skeleton's sword in white
	} else if (type == 2 || type == 5) {
		mode = 0x10;
	} else if (type == 0x80) {
		// a falling floor: its three pieces (DS:2822 / 283A / 282E by state)
		pop_list_add_sprite(1, 0x10, y - 3, xlo, xhi, pop_loose_top[o->image] + 0, 6);
		pop_list_add_sprite(1, 0, y, xlo, xhi, pop_loose_front[o->image] + 0, 6);
		pop_list_add_sprite(1, 0x10, y - 1, xlo, xhi + 4, pop_loose_back[o->image] + 0, 6);
		return;
	} else {
		return;
	}
	pop_list_add_sprite(1, mode, y, xlo, xhi, image, slot);
}

// 1000:C033 / C0AA: the objects of one tile, sorted, queued.
static int order[OBJ_MAX];
static int norder;

static void queue_tile_objects(int tile)
{
	POP_DRAW_TAG("queue_tile_objects");
	int i, swapped;

	if (nobjs == 0)
		return;
	norder = 0;
	for (i = nobjs - 1; i >= 0; --i)
		if ((int8_t) objs[i].tile == tile)
			order[norder++] = i;
	if (norder == 0)
		return;
	do {
		swapped = 0;
		for (i = 0; i < norder - 1; ++i) {
			if (obj_after(order[i + 1], order[i])) {
				int t = order[i];

				order[i] = order[i + 1];
				order[i + 1] = t;
				swapped = 1;
			}
		}
	} while (swapped);
	for (i = 0; i < norder; ++i)
		queue_object(order[i]);
}

// ---------------------------------------------------------------------------
// The hit points (drawn at once, below the play area)
// ---------------------------------------------------------------------------

// 1000:12A5: the kid's, bottom left: the empty ones (the kid set's image
// 0xDA, the slot entry at +0x36A) then the full (0xD9, at +0x366).
void hud_kid_draw(int max, int hp)
{
	POP_DRAW_TAG("hud_kid_draw");
	int i;

	for (i = hp; i < max; ++i)
		pop_blit(0, i * 7, 0xC2, pop_slot_image(2, 0xDA), pop_slots[2].bank);
	for (i = 0; i < hp; i++)
		pop_blit(0, i * 7, 0xC2, pop_slot_image(2, 0xD9), pop_slots[2].bank);
}

// 1000:1314: the guard's, bottom right, for a guard that shows them.
void hud_hitpoints_draw(int max, int hp)
{
	POP_DRAW_TAG("hud_hitpoints_draw");
	int id = (int8_t) Guard.charid, i;

	if (id == 4 || id == 0x18 || (id == 1 && current_level != 0xC))
		return;
	for (i = hp; i < max; ++i)
		pop_blit(9, 0x13A - i * 7, 0xC2, pop_slot_image(5, 1), pop_slots[5].bank);
	for (i = 0; i < hp; ++i)
		pop_blit(0, 0x13A - i * 7, 0xC2, pop_slot_image(5, 1), pop_slots[5].bank);
}

// 1000:13C6: on a change, and the last point blinking with the clock.
static void hud_13c6(void)
{
	POP_DRAW_TAG("hud_13c6");
	if (kid_hp_delta != 0)
		hud_kid_draw(kid_hp_max, kid_hp);
	if (kid_hp == 1 && current_level != 0xF) {
		int b = (remaining_frames & 1) == 0;

		hud_kid_draw(b, !b);
	}
	if (guard_hp_delta != 0)
		hud_hitpoints_draw(guard_hp_max, guard_hp);
	if (guard_hp == 1) {
		int b = (remaining_frames & 1) == 0;

		hud_hitpoints_draw(b, !b);
	}
}

// ---------------------------------------------------------------------------
// The frame
// ---------------------------------------------------------------------------

// 1000:C39E: the mirror, the kid, the guard; the clip reset; the hit points.
static void objects_c39e(void)
{
	POP_DRAW_TAG("objects_c39e");
	obj_add_mirror();
	if (Kid.room != 0 && (int8_t) Kid.room == drawn_room)
		obj_add_character(0);
	if (Guard.direction != NO_GUARD && (int8_t) Guard.room == drawn_room)
		obj_add_character(1);
	clip_44a0 = 0;                              // 1000:764F
	clip_44c0 = 0;
	clip_44ba = 0x140;
	clip_427e = 0xC0;
	hud_13c6();
}

// The port's: the peel store overflowed last frame (pop_draw.c), so some
// sprite's background was not kept. The original stops with "Peels
// OverFlow" past 0x32 peels; the port's store is sized far above what a
// frame holds, and should it ever fill, the next frame starts with the
// room drawn afresh on a cleared play area, as on entry (DIFFERENCES.md).
// Only the picture: the original's redraw flag [4E06] and the room-change
// state are left alone.
static int peels_lost;

void pop_render_frame(void)
{
	POP_DRAW_TAG("pop_render_frame");
	int i;

	if (peels_lost) {
		peels_lost = 0;
		if (blind_4eb2 == 0) {
			pop_peel_restore();                 // what was kept, the text line's rows among it
			pop_room_draw(drawn_room, 1);       // the play area afresh; the lists below draw over it
		}
	}
	// 1000:0AA3: the list counts cleared; 1000:BBC4: the falling floors
	// (9DAB), the characters (C39E), the tile scan (BBD2)
	pop_list_clear();
	nobjs = 0;
	for (i = 0; i < mob_count; ++i)
		obj_add_mob(mobs[i]);
	objects_c39e();
	pop_room_objects_hook = queue_tile_objects;
	pop_room_scan_marked(drawn_room);
	pop_room_objects_hook = 0;
	// 1000:BCB7: (blind: the play area cleared first) the peels back,
	// then the lists
	if (blind_4eb2 != 0)
		pop_canvas_clear(POP_PLAY_H);
	pop_peel_restore();
	pop_page_set(POP_PLAY_H);                   // the page DS:1098: 192 rows
	pop_list_flush(POP_LIST_BACK);
	pop_list_flush(POP_LIST_SPRITE);
	pop_list_flush(POP_LIST_FORE);
	pop_page_set(POP_SCREEN_H);
	if (pop_peel_overflow) {
		pop_peel_overflow = 0;
		peels_lost = 1;
	}
}

void pop_render_cutscene_frame(void (*extras)(void))
{
	int k;

	pop_list_clear();
	nobjs = 0;
	for (k = 0; k < 2; ++k) {
		if (k == 0)
			kid_to_char();
		else
			guard_to_char();
		if (Char.frame != 0) {
			char_image_pos();
			obj_tile = 0x1E;
			obj_add_char(0);
		}
	}
	pop_room_objects_hook = queue_tile_objects;
	pop_room_scan_marked(0);
	pop_room_objects_hook = 0;
	if (extras)
		extras();
	pop_peel_restore();
	pop_list_flush(POP_LIST_BACK);
	pop_list_flush(POP_LIST_SPRITE);
	pop_list_flush(POP_LIST_FORE);
}

void pop_render_room(int clear)
{
	POP_DRAW_TAG("pop_render_room");
	room_changed_4f86 = 0;                      // 1000:4FF3
	pop_room_draw(drawn_room, clear);
	if (blind_4eb2 != 0) {
		room_change_delay_5d9a = 2;             // 1000:5163: nothing else
		return;
	}
	pop_render_frame();
	// the room's guard colours (guard_init_room 1000:3C12 picks the
	// level record's per-room palette number): PRINCE.DAT resource 10's
	// palette [5A7A] - 1 into DAC bank 8 (dac_write 1CC8:7B4F, 16 entries
	// at 0x80)
	if (guard_colour > 0 && guard_colour <= 7) {
		int i;

		for (i = 0; i < 16; ++i)
			pop_dac[16 * 8 + i] = pop_pal10[guard_colour - 1][i];
	}
	room_change_delay_5d9a = 2;
}
