// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The level record and the room drawer, as the original does it: every
// routine named here is the one the code reproduces (notes/docs/
// room_draw.md, levels.md). The structure follows tools/pop_room.py,
// which the host harness compares this against.
//

#include <string.h>

#include "pop_room.h"
#include "pop_char.h"
#include "pop_vars.h"
#include "pop_draw.h"
#include "pop_levels.h"
#include "pop_tables.h"
#include "pop_gfx.h"
#include "pop_objects.h"

pop_level_t pop_level;
uint16_t pop_dac[256];

// ---------------------------------------------------------------------------
// The level (levels.md)
// ---------------------------------------------------------------------------

void pop_level_load(int n)
{
	POP_DRAW_TAG("pop_level_load");
	const uint8_t *b = pop_level_data[n];
	pop_level_t *L = &pop_level;
	int r, i;

	memset(L, 0, sizeof *L);
	L->number = (uint8_t) n;
	L->palace = pop_level_type[n];
	for (r = 1; r <= POP_ROOMS; ++r) {
		memcpy(L->tiles[r], b + (r - 1) * POP_TILES, POP_TILES);
		memcpy(L->mods[r], b + 0x2D0 + (r - 1) * POP_TILES, POP_TILES);
		memcpy(L->links[r], b + 0x7A0 + (r - 1) * 4, 4);
	}
	memcpy(L->doors1, b + 0x5A0, 256);
	memcpy(L->doors2, b + 0x6A0, 256);
	L->rooms = b[0x800];
	if (L->rooms > POP_ROOMS)
		L->rooms = POP_ROOMS;        // the count byte says 25 on some levels
	L->start_room = b[0x840];
	L->start_pos = b[0x841];
	L->start_dir = b[0x842];
	for (i = 0; i < 7; ++i)
		for (r = 1; r <= POP_ROOMS; ++r)
			L->guard[i][r] = b[0x846 + i * 24 + r];  // guard_init_room 1000:3C12 indexes each 24-byte array by the room number itself (room 24's byte is the next array's first)

	// level_fixup_all 1000:BA03 / level_fixup_tile 1000:BA5A.
	for (r = 1; r <= L->rooms; ++r) {
		uint8_t *tiles = L->tiles[r];
		uint8_t *mods = L->mods[r];
		int left = L->links[r][0], right = L->links[r][1];
		int pos;

		for (pos = 0; pos < POP_TILES; ++pos) {
			int t = tiles[pos] & 0x1F;

			if (t == 4) {
				mods[pos] = mods[pos] == 1 ? 0xBC : 0;
			} else if (t == 10) {
				mods[pos] = (uint8_t) (mods[pos] << 5);
			} else if (t == 11) {
				mods[pos] = 0;
			} else if (t == 0x14) {
				uint8_t m = (uint8_t) (mods[pos] << 7);
				int lw, rw;

				if (pos % 10 == 0)
					lw = left ? (L->tiles[left][pos + 9] & 0x1F) == 0x14 : 1;
				else
					lw = (tiles[pos - 1] & 0x1F) == 0x14;
				if (pos % 10 == 9)
					rw = right ? (L->tiles[right][pos - 9] & 0x1F) == 0x14 : 1;
				else
					rw = (tiles[pos + 1] & 0x1F) == 0x14;
				if (lw)
					m |= 2;
				if (rw)
					m |= 1;
				mods[pos] = m;
			}
		}
	}
}

static uint8_t patch_enabled[8];

// Bank 0 as the BIOS leaves it in mode 13h: the sixteen EGA colours
// (6-bit). Never written as a bank by the game (1000:02FE sets entries
// 6 and 12), so the cutscenes' stars (1000:378B, colours 7, 8, 15) and
// the text (15) show in it too.
void pop_dac_bank0_ega(void)
{
	static const uint8_t ega[16][3] = {
		{ 0, 0, 0 }, { 0, 0, 42 }, { 0, 42, 0 }, { 0, 42, 42 },
		{ 42, 0, 0 }, { 42, 0, 42 }, { 42, 21, 0 }, { 42, 42, 42 },
		{ 21, 21, 21 }, { 21, 21, 63 }, { 21, 63, 21 }, { 21, 63, 63 },
		{ 63, 21, 21 }, { 63, 21, 63 }, { 63, 63, 21 }, { 63, 63, 63 },
	};
	int i;

	for (i = 0; i < 16; ++i)
		pop_dac[i] = (uint16_t) (((ega[i][0] >> 1) << 10) | ((ega[i][1] >> 1) << 5) | (ega[i][2] >> 1));
}

void pop_level_slots(void)
{
	POP_DRAW_TAG("pop_level_slots");
	const pop_level_t *L = &pop_level;
	int k, i;

	pop_slots[6].set = L->palace ? &pop_set_palace : &pop_set_dungeon;
	pop_slots[6].bank = 5;
	pop_slots[7].set = L->palace ? &pop_set_palace2 : &pop_set_dungeon2;
	pop_slots[7].bank = 6;
	pop_slots[1].set = &pop_set_misc;
	pop_slots[1].bank = 3;
	// PRINCE.DAT's set 700 (the font and the swords) in slot 0, mask 4 =
	// bank 2 (game_init_data 1000:02FE -> load_chtab 1000:152D)
	pop_slots[0].set = &pop_set_font;
	pop_slots[0].bank = 2;
	// The characters: KID.DAT's set 400 in slot 2 (1000:1EFA, mask 0x80 =
	// bank 7); the level's guard set in slot 5 (load_level: DS:392[level]
	// names it, mask 0x100 = bank 8, the plain guard's palette from
	// GUARD1.DAT / GUARD2.DAT by the level's type).
	pop_slots[2].set = &pop_set_kid;
	pop_slots[2].bank = 7;
	switch (pop_guard_type_by_level[L->number]) {
	case 0:  pop_slots[5].set = &pop_set_guard; break;
	case 1:  pop_slots[5].set = &pop_set_fat; break;
	case 2:  pop_slots[5].set = &pop_set_skel; break;
	case 3:  pop_slots[5].set = &pop_set_vizier; break;
	case 4:  pop_slots[5].set = &pop_set_shadow; break;
	default: pop_slots[5].set = 0; break;
	}
	pop_slots[5].bank = 8;
	for (k = 0; k < 8; ++k)
		patch_enabled[k] = pop_patch_flags[16 * k + L->number];
	pop_slot_patches(6, patch_enabled);

	// The DAC: the sets' palettes at their banks (1CC8:8572), entries 6
	// and 12 from game_init_data (1000:02FE), the level's own scheme
	// from PRINCE.DAT resource 20 when the table names one (1000:0E70).
	memset(pop_dac, 0, sizeof pop_dac);
	// Bank 0 is what the BIOS leaves in the DAC when vga_init selects
	// mode 13h: the sixteen EGA colours (6-bit; 15 is the white the text
	// engine draws with, DS:3126's colour). The game writes only entries
	// 6 and 12 of it (1000:02FE), below.
	pop_dac_bank0_ega();
	{
	}
	for (i = 0; i < 16; ++i) {
		pop_dac[16 * 5 + i] = pop_slots[6].set->pal[i];
		pop_dac[16 * 6 + i] = pop_slots[7].set->pal[i];
		pop_dac[16 * 3 + i] = pop_slots[1].set->pal[i];
		pop_dac[16 * 2 + i] = pop_slots[0].set->pal[i];
		pop_dac[16 * 7 + i] = pop_slots[2].set->pal[i];
		if (pop_slots[5].set)
			pop_dac[16 * 8 + i] = (pop_guard_type_by_level[L->number] == 0 && L->palace) ? pop_pal_guard2[i] : pop_slots[5].set->pal[i];
	}
	pop_dac[12] = (uint16_t) (((0x38 >> 1) << 10) | ((0 >> 1) << 5) | (0x0C >> 1));
	pop_dac[6] = (uint16_t) (((0x30 >> 1) << 10) | ((0x26 >> 1) << 5) | (0x14 >> 1));
	// load_level 1000:0E70: on the levels DS:03B2 names (k != 0), bank 5
	// takes palette k-1 of PRINCE.DAT resource 20 and bank 6 palette
	// type+k-1.
	k = pop_guard_palette_by_level[L->number];
	if (k) {
		for (i = 0; i < 16; ++i) {
			pop_dac[16 * 5 + i] = pop_pal20[k - 1][i];
			pop_dac[16 * 6 + i] = pop_pal20[(L->palace ? 1 : 0) + k - 1][i];
		}
	}
}

// ---------------------------------------------------------------------------
// The room drawer
// ---------------------------------------------------------------------------

// The context of tile_context 1000:A487 (room_draw.md "The tile context").
static struct {
	int row, col, room;
	int type, mod;          // [4EBD] / [4524]
	int ltype, lmod;        // [6782] / [4EBC]
	int xh;                 // [5B58]
	int y, y2;              // [4522] / [4550]
	int v507c, v4ea6, v456a;
} c;

static int hook_list;                   // [28F2]: which list the tile's own pieces go to
static uint8_t below_t[11], below_m[11];        // [5B40]: entry i = column i-1 of the row below
static uint8_t left_t[3], left_m[3];            // [4EC8]: the left room's column 9 per row
static int diag_dl;

static const uint8_t *tt(int type)
{
	return pop_tile_table + type * 12;
}

static int s8(int v)
{
	return v >= 128 ? v - 256 : v;
}

// tile_get 1000:A3CA: a tile of a room with the out-of-room default; the
// door-state remaps of types 6 and 15.
static void draw_tile_get(int def, int row, int col, int room, int *type, int *mod)
{
	POP_DRAW_TAG("draw_tile_get");
	int t, m;

	if (col == -1) {
		t = left_t[row];
		m = left_m[row];
	} else if (room == 0) {
		*type = def;
		*mod = 0;
		return;
	} else {
		t = pop_level.tiles[room][row * 10 + col] & 0x1F;
		m = pop_level.mods[room][row * 10 + col];
	}
	if (t == 6 && door_state(m) > 1) {
		t = 5;
	} else if (t == 0xF && door_state(m) > 1) {
		t = 1;
		m = 0;
	}
	*type = t;
	*mod = m;
}

static int add(int list, int mode, int ybottom, int xlo, int xhi, int image, int slot)
{
	return pop_list_add(list, mode, ybottom, xlo, xhi, image, slot);
}

static int hook(int mode, int ybottom, int xlo, int xhi, int image, int slot)
{
	return pop_list_add(hook_list, mode, ybottom, xlo, xhi, image, slot);
}

// The tile drawers, named by address (room_draw.md): 1000:A5C6
// draw_tile_belowleft, 1000:A606 tile_is_open, 1000:A626, 1000:A69D
// draw_gate_bars_belowleft, 1000:A736 draw_left_tile_right, 1000:A96C,
// 1000:A981 draw_left_tile_anim, 1000:AA3D draw_tile_lower, 1000:AB04
// draw_loose_floor, 1000:AB5A draw_tile_front, 1000:ABF7 draw_tile_objects,
// 1000:ADE1 draw_tile_foreground, 1000:B05A, 1000:AFDE, 1000:B0C2,
// 1000:B85A, 1000:B883, 1000:B98A draw_gate_front, 1000:C7A3
// draw_wall_pattern.
static int a606(void)
{
	return c.type == 0 || c.type == 9 || c.type == 0xC || c.type == 0x1A;
}

static void a626(void)
{
	POP_DRAW_TAG("a626");
	int bt = below_t[c.col], bm = below_m[c.col];
	int img, slot;

	if (bt == 7 || bt == 0xC) {
		if (!pop_level.palace)
			return;
		img = pop_tbl_28a4[bm];
		slot = 6;
	} else if (bt == 0x14) {
		img = 2;
		slot = 7;
	} else {
		img = tt(bt)[7];
		slot = 6;
	}
	add(POP_LIST_BACK, 2, c.y2, 0, c.xh, img, slot);
}

static void a5c6(void)
{
	POP_DRAW_TAG("a5c6");
	if (a606()) {
		a626();
		if (tt(c.ltype)[4] != 0)
			add(POP_LIST_BACK, 9, s8(tt(1)[5]) + c.y, 0, c.xh, 0x2A, 6);
	}
}

static void a69d(void)
{
	POP_DRAW_TAG("a69d");
	int bt = below_t[c.col], bm = below_m[c.col];

	if ((c.type == 0 || c.type == 9 || c.type == 0xC) && bt == 4) {
		int m = bm > 0xBC ? 0xBC : bm;

		add(POP_LIST_BACK, 0x40, c.y2, 0, c.xh, 0x44, 6);
		add(POP_LIST_BACK, 2, c.y2, 0, c.xh, pop_gate_frames[(m >> 2) % 8], 6);
	}
}

static void a736(void)
{
	POP_DRAW_TAG("a736");
	int lt = c.ltype, lm = c.lmod;
	int img;

	if (c.type == 0x14)
		return;
	if (lt == 0) {
		if (lm > 3)
			return;
		add(POP_LIST_BACK, 2, pop_empty_right_y[lm] + c.y, 0, c.xh, pop_empty_right[lm], 6);
		return;
	}
	if (lt == 1) {
		int m = lm <= 3 ? lm : 0;

		hook(0x10, s8(tt(lt)[5]) + c.y, 0, c.xh, 0x2A, 6);
		if ((pop_level.palace && m == 1) || (!pop_level.palace && m == 0))
			return;
		add(POP_LIST_BACK, 2, c.y - 0x14, 0, c.xh, pop_floor_right_var[m], 6);
		return;
	}
	if (lt == 7 || lt == 0xC) {
		if (!pop_level.palace)
			return;
		add(POP_LIST_BACK, 2, s8(tt(lt)[5]) + c.y, 0, c.xh, pop_tbl_28a0[lm], 6);
		return;
	}
	if (lt == 0x14) {
		if (pop_level.palace && !(lm & 0x80))
			add(POP_LIST_BACK, 0, c.y - 0x1B, 0, c.xh + 3, 0x54, 6);
		add(POP_LIST_BACK, 2, s8(tt(lt)[5]) + c.y, 0, c.xh, 1, 7);
		return;
	}
	img = tt(lt)[3];
	if (img != 0) {
		int mode;

		if (lt == 5) {
			mode = 0x10;
			if (c.type == 0 || c.type == 5)
				img = 0x2A;
		} else {
			mode = 2;
		}
		add(POP_LIST_BACK, mode, s8(tt(lt)[5]) + c.y, 0, c.xh, img, 6);
	}
	if (pop_level.palace)
		add(POP_LIST_BACK, 2, c.y - 0x1B, 0, c.xh, tt(lt)[6], 6);
	if (lt == 0x13 || lt == 0x1E)
		add(POP_LIST_BACK, 0, c.y2 - 0x1C, 0, c.xh, 0x92, 6);
}

static int a96c(int m)
{
	return (m & 0x80) ? 5 : m;
}

static int b0c2(int m)
{
	if (m & 0x80) {
		m &= 0x7F;
		if (m > 10)
			m = 1;
	}
	return m;
}

static void b85a(void)
{
	POP_DRAW_TAG("b85a");
	int m = c.lmod > 0xBC ? 0xBC : c.lmod;

	c.v507c = c.y2 - 0x3E;
	c.v4ea6 = (m >> 2) + 1;
	c.v456a = c.y - c.v4ea6;
}

// draw_gate_front 1000:B98A: the gate's bars over the kid standing in it
// (draw_tile_foreground's first test).
static void b98a(void)
{
	POP_DRAW_TAG("b98a");
	int y;

	b85a();
	add(POP_LIST_FORE, 0x10, c.v456a - 2, 0, c.xh, 0x33, 6);
	y = c.v456a - 0xC;
	if (y < 0xC0) {
		for (; y >= 0 && y > 7 && c.v507c < y - 7; y -= 8)
			add(POP_LIST_FORE, 0x10, y, 0, c.xh, 0x34, 6);
	}
}

static void aa3d(int force);
static void ab04(void);
static void ab5a(void);

static void b883(void)
{
	POP_DRAW_TAG("b883");
	int y, k;

	b85a();
	if (c.v456a + 0xC < c.y) {
		add(POP_LIST_BACK, 0, c.v456a, 0, c.xh, 0x32, 6);
	} else {
		add(POP_LIST_BACK, 0, s8(tt(4)[5]) + c.y, 0, c.xh, tt(4)[3], 6);
		if (a606())
			a626();
		aa3d(0);
		ab04();
		ab5a();
		add(POP_LIST_BACK, 0x10, c.v456a - 2, 0, c.xh, 0x33, 6);
	}
	y = c.v456a - 0xC;
	if (y < 0xC0) {
		while (y >= 0 && y > 7 && c.v507c < y - 7) {
			add(POP_LIST_BACK, 0, y, 0, c.xh, 0x34, 6);
			y -= 8;
		}
		k = y - c.v507c + 1;
		if (k > 0 && k < 9)
			add(POP_LIST_BACK, 0, y, 0, c.xh, pop_gate_tops[y - c.v507c], 6);
	}
}

// 1000:BDF5 (draw_type16 in the Ghidra export)
static void bdf5(void)
{
	POP_DRAW_TAG("bdf5");
	int y = c.y, y3 = y - 0xD, yy;

	// [4EA2]: the doorway's right edge, which clips the kid's last stair
	// frames (1000:8385), 8 further right in the palace.
	clip_4ea2 = (int16_t) (c.xh * 8 + 0x30 + (pop_level.palace ? 8 : 0));
	add(POP_LIST_BACK, 0, y3, 0, c.xh + 1, 99, 6);
	if (pop_level.start_room != c.room && c.lmod != 0)
		add(POP_LIST_BACK, 0, y - 0x11, 0, c.xh + 1, 0x90, 6);
	yy = y3 - (c.lmod & 3) - 0x30;
	for (;;) {
		add(POP_LIST_BACK, 0, yy, 0, c.xh + 1, 0x21, 6);
		if (y3 - c.lmod <= yy)
			break;
		yy += 4;
	}
	// [4254]: the door's bottom edge, the top of that clip.
	clip_4254 = (int16_t) yy;
	add(POP_LIST_BACK, 0, y - 0x40, 0, c.xh + 1, 0x22, 6);
}

static void a981(void)
{
	POP_DRAW_TAG("a981");
	int lt = c.ltype, lm = c.lmod;

	if (lt == 2) {
		add(POP_LIST_BACK, 0x10, c.y - 7, 0, c.xh, pop_spikes_left[a96c(lm)], 6);
	} else if (lt == 4) {
		b883();
	} else if (lt == 0xB) {
		add(POP_LIST_BACK, 2, c.y2 - 1, 0, c.xh, pop_loose_back[b0c2(lm)], 6);
	} else if (lt == 0x10) {
		bdf5();
	} else if (lt == 0x13 || lt == 0x1E) {
		if (lm <= 8)
			add(POP_LIST_BACK, 0, c.y - 0x28, 0, c.xh + 1, lm + 1, 1);
	}
}

static void afde(int a, int b, int piece)
{
	POP_DRAW_TAG("afde");
	int img = (piece % 2) ? 0xF : 0xE;
	int xlo = 0;
	int xh = c.xh + ((piece == 2 || piece == 3) ? 1 : 0);

	if (piece > 3)
		xlo = a + 6;
	else if (piece > 1)
		xlo = b + 6;
	hook(0x10, c.y2 - pop_wall_rows_y[piece], xlo, xh, img, 7);
}

static void b05a(int a, int piece)
{
	POP_DRAW_TAG("b05a");
	int img = (piece % 2) ? 0x11 : 0x10;
	int xlo = piece < 2 ? 0x18 : a - 3;
	int xh = c.xh + (piece > 1 ? 1 : 0);

	hook(0x10, c.y2 - pop_wall_rows_y2[piece], xlo, xh, img, 7);
}

// The palace wall shades (1000:18FE, run on every room change in the
// palace by 1000:0AA3): seeded with the room number, three rows of four
// groups of eleven DAC indices, 0x66 + rand(3) for the even groups and
// 0x61 + rand(3) for the odd, never repeating the previous entry.
static uint8_t wall[3][4][11];

static void wall_init(int room)
{
	POP_DRAW_TAG("wall_init");
	int row, g, i;

	uint32_t saved = rng_seed;          // 1000:1905: the seed is put back at the end (1000:19AC)
	uint32_t draws_saved = rng_draws;   // (the host's count of the game's draws excludes these)

	rng_seed = (uint32_t) room;
	prandom(1);
	for (row = 0; row < 3; ++row) {
		for (g = 0; g < 4; ++g) {
			int base = (g % 2 == 0) ? 0x66 : 0x61;
			int last = -1;

			for (i = 0; i < 11; ++i) {
				int v;

				do {
					v = base + prandom(3);
				} while (v == last);
				wall[row][g][i] = (uint8_t) v;
				last = v;
			}
		}
	}
	rng_seed = saved;
	rng_draws = draws_saved;
}

// draw_wall_pattern 1000:C7A3: the palace pattern is rectangles of the
// shades with slot-7 pieces painted over them in colour 6 (mode 0x46);
// the dungeon pattern is slot-7 pieces picked by the seeded rand.
static void c7a3(int fore, int full)
{
	POP_DRAW_TAG("c7a3");
	int saved = hook_list;
	int list = fore ? POP_LIST_FORE : POP_LIST_BACK;
	int i6, i7, i8, i9, m;

	hook_list = list;
	uint32_t seed_saved = rng_seed;     // 1000:C7D7: put back at 1000:CC6C
	uint32_t draws_saved = rng_draws;

	rng_seed = (uint32_t) (pop_level_row_base[c.row] + c.room + c.col);
	prandom(1);
	if (pop_level.palace) {
		const uint8_t (*w)[11] = wall[c.row];
		int col = c.col;

		if (full) {
			pop_list_add_rect(list, w[0][col], 4, 0x14, c.y - 0x28, c.xh);
			pop_list_add_rect(list, w[1][col], 2, 0x15, c.y - 0x13, c.xh);
			pop_list_add_rect(list, w[1][col + 1], 2, 0x15, c.y - 0x13, c.xh + 2);
			pop_list_add_rect(list, w[2][col], 1, 0x13, c.y, c.xh);
			pop_list_add_rect(list, w[2][col + 1], 3, 0x13, c.y, c.xh + 1);
			hook(0x46, c.y - 0x35, 0, c.xh + 3, prandom(2) + 3, 7);
			hook(0x46, c.y - 0x22, 0, c.xh, prandom(2) + 6, 7);
			hook(0x46, c.y - 0xD, 0, c.xh, prandom(2) + 9, 7);
			hook(0x46, c.y, 0, c.xh, prandom(2) + 0xC, 7);
		}
		pop_list_add_rect(list, w[3][col], 4, 3, c.y2, c.xh);
		hook(0x46, c.y2, 0, c.xh, prandom(2) + 0xF, 7);
		hook_list = saved;
		rng_seed = seed_saved;
		rng_draws = draws_saved;
		return;
	}
	i6 = prandom(1);
	i7 = prandom(4);
	i8 = prandom(1);
	i9 = prandom(4);
	m = c.mod & 0x7F;
	if (m == 3) {
		if (full) {
			if (prandom(4) == 0)
				hook(0, c.y2 - 0x2A, 0, c.xh, 0xD, 7);
			hook(0x10, c.y2 - 0x15, i7, c.xh + 1, i6 + 0xB, 7);
		}
		hook(0x10, c.y2, i9, c.xh, i8 + 0xB, 7);
		if (full) {
			if (prandom(4) == 0)
				b05a(i7, prandom(3));
			if (prandom(4) == 0)
				afde(i9 - i8, i7 - i6, prandom(4));
		}
	} else if (m == 0) {
		if (full && prandom(6) == 0)
			afde(i9 - i8, i7 - i6, prandom(1));
	} else if (m == 1) {
		if (full) {
			if (prandom(4) == 0)
				hook(0, c.y2 - 0x2A, 0, c.xh, 0xD, 7);
			hook(0x10, c.y2 - 0x15, i7, c.xh + 1, i6 + 0xB, 7);
			if (prandom(4) == 0)
				b05a(i7, prandom(3));
			if (prandom(4) == 0)
				afde(i9 - i8, i7 - i6, prandom(3));
		}
	} else if (m == 2) {
		if (full)
			hook(0x10, c.y2 - 0x15, i7, c.xh + 1, i6 + 0xB, 7);
		hook(0x10, c.y2, i9, c.xh, i8 + 0xB, 7);
		if (full) {
			if (prandom(4) == 0)
				b05a(i7, prandom(1) + 2);
			if (prandom(4) == 0)
				afde(i9 - i8, i7 - i6, prandom(4));
		}
	}
	hook_list = saved;
	rng_seed = seed_saved;
	rng_draws = draws_saved;
}

static void aa3d(int force)
{
	POP_DRAW_TAG("aa3d");
	int t = c.type, m = c.mod;
	int img = 0, slot = 6, mode = 0;

	if (t == 0x14) {
		if (!pop_level.palace)
			img = pop_wall_lower[m & 0x7F];
		slot = 7;
	} else {
		if (t == 0xC)
			mode = 2;                       // the tapestry top's lower piece OR-ed
		img = tt(t)[8];
	}
	// the row above's lower piece goes to the front list too (1000:A38D)
	if (hook(mode, c.y2, 0, c.xh, img, slot) && force)
		add(POP_LIST_FORE, mode, c.y2, 0, c.xh, img, slot);
	if (slot == 7)
		c7a3(0, 0);
}

static void ab04(void)
{
	POP_DRAW_TAG("ab04");
	if (c.type == 0xB) {
		int img = pop_loose_front[b0c2(c.mod)];

		add(POP_LIST_BACK, 0, c.y2, 0, c.xh, img, 6);
		add(POP_LIST_FORE, 0, c.y2, 0, c.xh, img, 6);
	}
}

static void ab5a(void)
{
	POP_DRAW_TAG("ab5a");
	int t = c.type, y = c.y, img;

	if (c.ltype == 0x1A && t == 0xC) {
		img = 6;
		y += 3;
	} else if (t == 0xB) {
		img = pop_loose_top[b0c2(c.mod)];
	} else if (t == 0xF && c.ltype == 0 && !pop_level.palace) {
		img = 0x94;
	} else {
		img = tt(t)[0];
	}
	hook(0x10, s8(tt(t)[2]) + y, 0, c.xh, img, 6);
}

static void abf7(void)
{
	POP_DRAW_TAG("abf7");
	int t = c.type, m = c.mod;

	if (t == 2) {
		hook(0x10, c.y - 2, 0, c.xh, pop_spikes_back[a96c(m)], 6);
	} else if (t == 0x12) {
		int i = pop_chomper_index[(m & 0x7F) > 6 ? 6 : (m & 0x7F)];

		add(POP_LIST_BACK, 0x10, c.y, 0, c.xh, pop_chomper_back[i], 6);
		if (m & 0x80)
			add(POP_LIST_BACK, 0x4C, c.y - 6, 4, c.xh + 1, i + 0x72, 6);
		add(POP_LIST_BACK, 0x10, c.y - pop_chomper_y[i], 0, c.xh, pop_chomper_top[i], 6);
	} else if (t == 0x16) {
		// the mirror: a sprite-list entry, peeled when its state is 1
		pop_list_add_sprite(m == 1, 0x10, c.y - 3, 0, c.xh, (m == 1) + 10, 1);
	} else if (t == 0xA) {
		int hi = m & 0xE0, raised = 0, colour = 12;

		if (hi == 0x40) {
			raised = 1;
		} else if (hi == 0x60 || hi == 0x80) {
			raised = 1;
			colour = 10;
		} else if (hi == 0xA0 || hi == 0xC0) {
			colour = 9;
		} else if (hi == 0) {
			return;
		}
		add(POP_LIST_BACK, 0x40, c.y - 4 * raised - 0xF, 1, c.xh + 3, 0x17, 1);
		add(POP_LIST_FORE, 0x40 + colour, c.y - 4 * raised - 0xF, 1, c.xh + 3, pop_potion_frames[m & 0xF], 1);
	}
}

static void ade1(void)
{
	POP_DRAW_TAG("ade1");
	int t = c.type, m = c.mod, img, x, y;

	// the kid in the gate to the left, not in the room to the right
	// (1000:A1F1's row-above pass recomputes the neighbours, so the tile's
	// own room's right link)
	if (c.ltype == 4 && (int) Kid.curr_row == c.row && c.col - 1 == (int) Kid.curr_col
	    && (int) Kid.room != (int) pop_level.links[c.room][1])
		b98a();
	if (t == 2) {
		add(POP_LIST_FORE, 0x10, c.y - 2, 0, c.xh, pop_spikes_fore[a96c(m)], 6);
		return;
	}
	if (t == 0x12) {
		int i = pop_chomper_index[(m & 0x7F) > 6 ? 6 : (m & 0x7F)];

		add(POP_LIST_FORE, 0x10, c.y, 0, c.xh, pop_chomper_fore[i], 6);
		if (m & 0x80)
			add(POP_LIST_FORE, 0x4C, c.y - 6, 4, c.xh + 1, i + 0x77, 6);
		return;
	}
	if (t == 0x14) {
		if (!pop_level.palace)
			add(POP_LIST_FORE, 0, c.y, 0, c.xh, pop_wall_fore[m & 0x7F], 7);
		c7a3(1, 1);
		return;
	}
	img = tt(t)[9];
	if (img == 0)
		return;
	if (t == 0xA && (m & 0xE0) >= 0x40 && (m & 0xE0) < 0xA0)
		img = 0xD;
	x = s8(tt(t)[10]) + c.xh;
	y = s8(tt(t)[11]) + c.y;
	if (t == 0xA) {
		if (pop_level.palace)
			img += 2;
		add(POP_LIST_FORE, 0x10, y, 6, x, img, 1);   // 1000:AFD1: x_lo 6, slot 1, masked
	} else if ((t == 3 && !pop_level.palace) || (t > 0x1A && t < 0x1E)) {
		add(POP_LIST_FORE, 0, y, 0, x, img, 6);
	} else {
		add(POP_LIST_FORE, 0x10, y, 0, x, img, 6);
	}
}

// tile_draw_all 1000:A293 / tile_draw_top_row 1000:A2BE
static void draw_tile(int top_row)
{
	POP_DRAW_TAG("draw_tile");
	a5c6();
	a69d();
	a736();
	if (!top_row)
		a981();
	aa3d(0);
	ab04();
	if (!top_row) {
		ab5a();
		abf7();
	}
	ade1();
}

// row_below_cache 1000:A52C
static void row_below(int row, int room)
{
	POP_DRAW_TAG("row_below");
	const pop_level_t *L = &pop_level;
	int r, rl, brow, i, t, m;

	if (row == 2) {
		r = room ? L->links[room][3] : 0;
		rl = diag_dl;
		brow = 0;
	} else {
		r = room;
		rl = room ? L->links[room][0] : 0;
		brow = row + 1;
	}
	for (i = 1; i < 10; ++i) {
		draw_tile_get(0, brow, i - 1, r, &t, &m);
		below_t[i] = (uint8_t) t;
		below_m[i] = (uint8_t) m;
	}
	draw_tile_get(0x14, brow, 9, rl, &t, &m);
	below_t[0] = (uint8_t) t;
	below_m[0] = (uint8_t) m;
	draw_tile_get(0, brow, 9, r, &t, &m);
	below_t[10] = (uint8_t) t;
	below_m[10] = (uint8_t) m;
}

static void context(int row, int col, int room, int y, int y2)
{
	POP_DRAW_TAG("context");
	int def = row == 2 ? 1 : 0x14;

	c.row = row;
	c.col = col;
	c.room = room;
	draw_tile_get(def, row, col, room, &c.type, &c.mod);
	draw_tile_get(def, row, col - 1, room, &c.ltype, &c.lmod);
	c.xh = pop_col_x[col];
	c.y = y;
	c.y2 = y2;
}

static void left_cache(int left)
{
	POP_DRAW_TAG("left_cache");
	int r, t, m;

	for (r = 0; r < 3; ++r) {
		draw_tile_get(0x14, r, 9, left, &t, &m);
		left_t[r] = (uint8_t) t;
		left_m[r] = (uint8_t) m;
	}
}

// ---------------------------------------------------------------------------
// The tile scan: the room's rows 2..0 then the row above (room_draw
// 1000:A1F1 for the whole room, 1000:BBD2 for the marked tiles)
// ---------------------------------------------------------------------------

void (*pop_room_objects_hook)(int tile);

static void objects(int tile)
{
	POP_DRAW_TAG("objects");
	if (pop_room_objects_hook)
		pop_room_objects_hook(tile);
}

// 1000:BC97: a black rectangle the tile's width, h tall, above its bottom.
static void bc97(int h)
{
	POP_DRAW_TAG("bc97");
	pop_list_add_rect(POP_LIST_BACK, 0, 4, h, c.y2, c.xh);
}

// 1000:C014: the pieces of a tile a character stands in, drawn over him.
static void c014(void)
{
	POP_DRAW_TAG("c014");
	a736();
	a981();
	ab5a();
	abf7();
	aa3d(0);
	ab04();
}

// 1000:BF81: a tile whose pieces go over the character (the mark [45DE]):
// into the sprite list when the tile to the left is empty; when the tile
// two to the left is, into both lists and the objects of the left tile
// are drawn with this one's ([3680] = 0xFF).
static void bf81(void)
{
	POP_DRAW_TAG("bf81");
	if (c.ltype == 0) {
		hook_list = POP_LIST_SPRITE;
		c014();
	} else if (c.type != 0 && c.col > 0) {
		int t, m;

		draw_tile_get(0, c.row, c.col - 2, c.room, &t, &m);
		if (t == 0) {
			hook_list = POP_LIST_SPRITE;
			c014();
			hook_list = POP_LIST_BACK;
			c014();
			obj_tiles_3680[pop_row_tilebase[c.row] + c.col] = 0xFF;
		}
	}
	hook_list = POP_LIST_BACK;
}

// 1000:BF06: the ledge the kid climbs (the mark [4E18], set for frames
// 0x89..0x90 by 1000:52C5): a floor, a button or a ledge with nothing to
// its left draws the climbing image of the kid's frame and its lower
// piece over him. DS:286A is indexed by the frame; only the eight words
// for those frames exist (pop_climb_ledge_img), another frame here would
// read the error strings around them, which the port does not carry.
static void bf06(void)
{
	POP_DRAW_TAG("bf06");
	if (c.ltype != 0)
		return;
	if (c.type == 1 || c.type == 3 || c.type == 5 || c.type == 0x13) {
		unsigned f = Kid.frame;
		int img = (f >= 0x89 && f <= 0x90) ? pop_climb_ledge_img[f - 0x89] : 0;

		pop_list_add_sprite(0, 0x10, c.y + (c.type == 5), 0, c.xh, img, 6);
		hook_list = POP_LIST_SPRITE;
		aa3d(0);
		hook_list = POP_LIST_BACK;
	} else {
		bf81();
	}
}

// 1000:A2DD: the marked pieces of a tile.
static void a2dd(int tile)
{
	POP_DRAW_TAG("a2dd");
	if (redraw_flags[tile]) {
		--redraw_flags[tile];
		bc97((int8_t) redraw_timers[tile]);
	}
	if (redraw_tiles[tile]) {
		--redraw_tiles[tile];
		draw_tile(0);
	} else if (redraw_tiles_36a8[tile]) {
		--redraw_tiles_36a8[tile];
		a69d();
		a981();
		abf7();
	}
	if (redraw_tiles_45de[tile]) {
		--redraw_tiles_45de[tile];
		bf81();
	} else if (redraw_tiles_4e18[tile]) {
		--redraw_tiles_4e18[tile];
		bf06();
	}
	if (obj_tiles_3680[tile]) {
		if (obj_tiles_3680[tile] == 0xFF)
			objects(tile - 1);
		objects(tile);
		obj_tiles_3680[tile] = 0;
	}
	if (redraw_tiles_60ee[tile]) {
		--redraw_tiles_60ee[tile];
		ade1();
	}
}

// 1000:A38D: a marked tile of the row above.
static void a38d(int col)
{
	POP_DRAW_TAG("a38d");
	if (redraw_tiles_neg[col]) {
		--redraw_tiles_neg[col];
		bc97(3);
		a5c6();
		a69d();
		a736();
		aa3d(1);
		ab04();
		ade1();
	}
}

static void scan(int room, int full)
{
	POP_DRAW_TAG("scan");
	const pop_level_t *L = &pop_level;
	int left = L->links[room][0], up = L->links[room][2], down = L->links[room][3];
	int row, col;

	hook_list = POP_LIST_BACK;
	// room_neighbours 1000:A101: the diagonal below-left.
	diag_dl = down ? L->links[down][0] : (left ? L->links[left][3] : 0);
	left_cache(left);
	if (!full)
		objects(0x1E);                          // 1000:BBD2: the objects of no tile first
	for (row = 2; row >= 0; --row) {
		row_below(row, room);
		for (col = 0; col < 10; ++col) {
			context(row, col, room, row * 63 + 62, row * 63 + 65);
			if (full)
				draw_tile(0);
			else
				a2dd(pop_row_tilebase[row] + col);
		}
	}
	// The room above's bottom row along the top edge.
	if (up) {
		left_cache(L->links[up][0]);
		diag_dl = left;
		row_below(2, up);
	} else {
		int i;

		for (i = 0; i < 3; ++i) {
			left_t[i] = 0x14;
			left_m[i] = 0;
		}
		diag_dl = left;
		for (i = 0; i < 11; ++i) {
			below_t[i] = 0;
			below_m[i] = 0;
		}
	}
	for (col = 0; col < 10; ++col) {
		context(2, col, up, -1, 2);
		if (full)
			draw_tile(1);
		else
			a38d(col);
	}
	if (!full)
		objects(-1);
}

// 1000:9507
void pop_room_marks_clear(void)
{
	POP_DRAW_TAG("pop_room_marks_clear");
	memset(redraw_tiles, 0, 30);
	memset(redraw_flags, 0, 30);
	memset(redraw_timers, 0, 30);
	memset(redraw_tiles_36a8, 0, 30);
	memset(redraw_tiles_60ee, 0, 30);
	memset(redraw_tiles_45de, 0, 30);
	memset(redraw_tiles_4e18, 0, 30);
	memset(obj_tiles_3680, 0, 30);
	memset(redraw_tiles_neg, 0, 10);
}

// 1000:4FF3's room_draw_all 1000:A0D2 and the flush 1000:BCB7 that
// follows it: the play area cleared (1CC8:3790), every tile queued,
// the marks cleared, the lists drawn. The peels of the page before are
// void (the original puts them back onto the cleared page and paints
// the room over them).
void pop_room_draw(int room, int clear)
{
	POP_DRAW_TAG("pop_room_draw");
	pop_list_clear();
	pop_peel_drop();
	if (clear)
		pop_canvas_clear(POP_PLAY_H);           // 1000:4FF3(1): 1CC8:3790(0, DS:1098)
	if (blind_4eb2 != 0)
		return;                                 // 1000:4FF3: only the clear
	if (pop_level.palace)
		wall_init(room);
	scan(room, 1);
	pop_room_marks_clear();
	pop_page_set(POP_PLAY_H);                   // drawn on the page DS:1098
	pop_list_flush(POP_LIST_BACK);
	pop_list_flush(POP_LIST_SPRITE);
	pop_list_flush(POP_LIST_FORE);
	pop_page_set(POP_SCREEN_H);
}

// 1000:BBD2
void pop_room_scan_marked(int room)
{
	POP_DRAW_TAG("pop_room_scan_marked");
	scan(room, 0);
}
