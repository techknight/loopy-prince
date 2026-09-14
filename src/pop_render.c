// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// See pop_render.h. The object list and its drawing are the original's
// (1000:C49C, C537, C033, C0AA, C108, C196, C33C; the characters' entries
// from 1000:C404 / C438 with 8385's clipping, the sword 88F8, the blood
// 882E, the mirror 541C, the falling floors 9DE2 / 9EDB), cited inline.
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
static uint8_t obj_tile_mark[30];        // [3680]: a tile with objects
static int8_t obj_tile;                  // [451C]

// 1000:7664: a 320-grid x as (x / 8, x % 8) with the sign kept on the
// eighths (the original's odd rounding for negatives is reproduced).
static void split_x(int8_t *hi, int8_t *lo, int x)
{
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
	objs[i].tile = (uint8_t) obj_tile;
	if ((uint8_t) obj_tile < 0x1E)
		obj_tile_mark[obj_tile] = 1;
}

// 1000:C49C: the drawn character as an object.
static void obj_add_char(int type)
{
	obj_t *o;

	if (nobjs >= OBJ_MAX)
		return;                                 // 1CC8:0C40 "Objects Overflow" in the original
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

// 1000:8547: the tile the character's picture belongs to.
static void char_obj_tile(void)
{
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
	if (tile_at_feet() == 5)
		++Char.y;
}

// 1000:8385: the clip rectangle: behind a wall, a doortop, a mirror.
static void char_clip(void)
{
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
		col = pop_x_to_col[(char_x_left_coll - 4) & 0xFF];
		t = tile_get(row, col + 1, room);
		if (t == 7 || tile_type == 0xC
		    || ((t = tile_get(row, col, room), t == 7 || tile_type == 0xC) && a != 3
		        && (a != 4 || f != 0x6A) && (a != 5 || f != 0x6B)
		        && (Char.direction >= 0 || (a != 2 && a != 6 && (a != 1 || f < 0x89 || f > 0x8C))))) {
			clip_44ba = (int16_t) (tile_col * 0x20 + 0x20);
		} else {
			int c2 = pop_x_to_col[(char_x_right_coll - 7) & 0xFF];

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

// 1000:C716: the character's x from its 280-wide grid to the screen's 320.
static int x_scale_c716(int x)
{
	return (int) (((long) x * 0x140) / 0x118);
}

// 1000:88F8: the sword the frame holds (DS:1824: image, dx, dy per
// sword frame index).
static void obj_add_sword(void)
{
	uint8_t f = Char.frame;
	unsigned k;

	if (!(((f > 0xE4 && f < 0xEE) || Char.sword != 0) || (Char.charid == 2 && Char.alive < 0)))
		return;
	k = cur_frame.sword & 0x3F;
	if (k == 0)
		return;
	char_image = pop_sword_table[k * 3];
	if ((int8_t) char_image == -1)
		return;
	char_x2 = (int16_t) x_scale_c716(char_x2);
	{
		int dx = (int8_t) pop_sword_table[k * 3 + 1];

		if (char_direction_copy < 0)
			dx = -dx;
		char_x2 = (int16_t) (char_x2 + dx);
	}
	char_y_draw = (uint8_t) (char_y_draw + (int8_t) pop_sword_table[k * 3 + 2]);
	char_slot = 0;
	obj_add_char(3);
}

// 1000:C404 / C438: a character's objects.
static void obj_add_character(int guard)
{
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
	// 1000:51F6 and 52C5 mark tiles for the partial redraw: not needed
	char_clip();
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
	int8_t x = (int8_t) (pop_col_to_x[Char.curr_col + 5] + 0xA);
	int d = char_dist_to_front();

	if (Char.direction >= 0)
		d = ~d + 0xE;
	mirror_dist_3f16 = (int8_t) (d - 2);
	Char.x = (uint8_t) (x * 2 - Char.x);
	Char.direction = (int8_t) ~Char.direction;
}

// 1000:541C: the kid's reflection in a mirror.
static void obj_add_mirror(void)
{
	if (flag_449a == -1) {
		// 1000:548E: the shadow steps out of the mirror (level 4): the
		// guard record becomes the reflection; state work, done in the
		// frame (pop_level.c) -- here nothing to draw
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

// 1000:9DE2 / 9EDB: a falling floor as an object.
static void obj_add_mob(const uint8_t *m)
{
	unsigned y = m[1], room = m[2];
	int row, col;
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
	// 1000:9135 / 91BF mark the tiles beside it for the redraw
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

// 1000:C033 / C0AA: the objects of one tile, sorted, drawn.
static int order[OBJ_MAX];
static int norder;

static void draw_object(int i);

static void draw_tile_objects(int tile)
{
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
		draw_object(order[i]);
}

// The sprite blit with the entry's clip rectangle and direction
// (list_add_sprite 1000:B206 / list_draw_sprite 1000:B4D8).
static void sprite(int mode, int y, int xlo, int xhi, int image, int slot, int direction, const obj_t *o)
{
	const pop_set_t *set = pop_slots[slot].set;
	const pop_image_t *img;
	int x = xhi * 8 + xlo;
	int flip = 0;

	if (!set || image <= 0 || image > set->count)
		return;
	img = &set->img[image - 1];
	if (img->h == 0)
		return;
	if (direction == 0 && pop_slot_faces_left[slot]) {
		flip = 1;                               // list_add_sprite: mode |= 0x80
		if (set->flip)
			img = &set->flip[image - 1];
	}
	if (pop_slot_faces_left[slot]) {
		pop_clip_set(o->clip_left, o->clip_top, o->clip_right, o->clip_bottom);   // 1CC8:35AE
		if (slot != 0)
			x = x_scale_c716(x);
	}
	if (flip)
		x -= img->w;                            // the flipped image hangs left of x
	pop_blit(mode, x, y - img->h + 1, img, pop_slots[slot].bank);
	pop_clip_reset();                           // 1CC8:3614
}

// 1000:C196 (with 1000:C33C's unpacking of the entry)
static void draw_object(int i)
{
	const obj_t *o = &objs[i];
	int type = o->type;
	int mode = 0x10;
	int xlo = o->xlo, xhi = o->xhi, y = o->y, image = o->image + 1, slot = o->slot;

	if (type == 0 || type == 4) {
		if ((int8_t) o->image == -1)
			return;
		if (counter_5080 != 0 && counter_5080 % 2 == 0)
			goto shadow;
		if (type == 0 && counter_5080 == 2)
			sound_request(0x29);
	} else if (type == 1) {
shadow:
		sprite(2, y, xlo, xhi, image, slot, o->direction, o);
		sprite(3, y, xlo + 1, xhi, image, slot, o->direction, o);
		return;
	} else if (type == 3) {
		mode = 0x10;
		if (pop_guard_type_by_level[current_level] == 2 && Kid.direction != o->direction)
			mode = 0x4F;                        // the skeleton's sword in white
	} else if (type == 2 || type == 5) {
		mode = 0x10;
	} else if (type == 0x80) {
		// a falling floor: its three pieces (DS:2822 / 283A / 282E by state)
		obj_t t = *o;

		t.direction = -1;
		sprite(0x10, y - 3, xlo, xhi, pop_loose_top[o->image] + 0, 6, -1, &t);
		sprite(0, y, xlo, xhi, pop_loose_front[o->image] + 0, 6, -1, &t);
		sprite(0x10, y - 1, xlo, xhi + 4, pop_loose_back[o->image] + 0, 6, -1, &t);
		return;
	} else {
		return;
	}
	sprite(mode, y, xlo, xhi, image, slot, o->direction, o);
}

// ---------------------------------------------------------------------------
// The frame
// ---------------------------------------------------------------------------

// 1000:12A5: the kid's hit points, bottom left (empty then full).
static void hud_kid(int max, int hp)
{
	int i;

	for (i = hp; i < max; ++i)
		pop_blit(0, i * 7, 0xC2, pop_slot_image(2, 0xD8 + 1), pop_slots[2].bank);
	for (i = 0; i < hp; i++)
		pop_blit(0, i * 7, 0xC2, pop_slot_image(2, 0xD9 + 1), pop_slots[2].bank);
}

// 1000:1314: the guard's, bottom right, for a guard that shows them.
void hud_hitpoints_draw(int max, int hp)
{
	int id = (int8_t) Guard.charid, i;

	if (id == 4 || id == 0x18 || (id == 1 && current_level != 0xC))
		return;
	for (i = hp; i < max; ++i)
		pop_blit(9, 0x13A - i * 7, 0xC2, pop_slot_image(5, 1), pop_slots[5].bank);
	for (i = 0; i < hp; ++i)
		pop_blit(0, 0x13A - i * 7, 0xC2, pop_slot_image(5, 1), pop_slots[5].bank);
}

static void sprites_between(void)
{
	int tile;

	// 1000:BBD2's tile scan runs rows 2, 1, 0 then the row above; the
	// objects of each tile go out when its tile is reached (1000:A2DD ->
	// C033), which the flat list order reproduces tile by tile.
	for (tile = 20; tile < 30; ++tile)
		draw_tile_objects(tile);
	for (tile = 10; tile < 20; ++tile)
		draw_tile_objects(tile);
	for (tile = 0; tile < 10; ++tile)
		draw_tile_objects(tile);
	for (tile = -1; tile >= -10; --tile)
		draw_tile_objects(tile);
	draw_tile_objects(0x1E);
}

void pop_render_frame(void)
{
	int i;

	nobjs = 0;
	memset(obj_tile_mark, 0, sizeof obj_tile_mark);
	// 1000:BBC4: the falling floors (9DAB), the characters (C39E: the
	// mirror 541C, the kid C3B6, the guard C3DD)
	for (i = 0; i < mob_count; ++i)
		obj_add_mob(mobs[i]);
	obj_add_mirror();
	if (Kid.room != 0 && (int8_t) Kid.room == drawn_room)
		obj_add_character(0);
	if (Guard.direction != NO_GUARD && (int8_t) Guard.room == drawn_room)
		obj_add_character(1);
	pop_room_sprites_hook = sprites_between;
	pop_room_draw(drawn_room);
	pop_room_sprites_hook = 0;
	// the hit points (1000:12A5 at the level's start, 13C6 on changes)
	hud_kid(kid_hp_max, kid_hp);
	if (Guard.direction != NO_GUARD)
		hud_hitpoints_draw(guard_hp_max, guard_hp);
}
