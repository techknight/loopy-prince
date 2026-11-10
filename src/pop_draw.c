// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// See pop_draw.h.
//

#include <string.h>

#include "pop_draw.h"
#include "pop_tables.h"
#include "pop_vars.h"

uint8_t pop_canvas[POP_SCREEN_W * POP_SCREEN_H] __attribute__((aligned(4)));

#ifdef POP_HOST
#include <stdio.h>
int pop_blit_debug;                     // the host: every blit and fill on stderr (POP_TRACE_BLITS=1)
const char *pop_draw_tag = "-";
#define BLITLOG(...) do { if (pop_blit_debug) fprintf(stderr, __VA_ARGS__); } while (0)
#else
#define BLITLOG(...) do { } while (0)
#endif
pop_slot_t pop_slots[10];
void (*pop_canvas_touch)(int x, int y, int w, int h);

static int clip_x0, clip_y0, clip_x1 = POP_SRC_W, clip_y1 = POP_SCREEN_H;

// The rows of the surface drawn on ([3124]): the game draws its play area
// on the page made from DS:1098 (1000:4C70 -> 1CC8:1781), 320x192 -- the
// library gives it 192 rows, so nothing drawn there reaches the text line
// -- and the hit points and the text on the screen's 200.
static int page_h = POP_SCREEN_H;

void pop_page_set(int h)
{
	page_h = h > POP_SCREEN_H ? POP_SCREEN_H : h;
	pop_clip_reset();
}

void pop_clip_set(int x0, int y0, int x1, int y1)
{
	clip_x0 = x0 < 0 ? 0 : x0;
	clip_y0 = y0 < 0 ? 0 : y0;
	clip_x1 = x1 > POP_SRC_W ? POP_SRC_W : x1;
	clip_y1 = y1 > page_h ? page_h : y1;
}

void pop_clip_reset(void)
{
	clip_x0 = 0;
	clip_y0 = 0;
	clip_x1 = POP_SRC_W;
	clip_y1 = page_h;
}

static void touch(int x, int y, int w, int h)
{
	if (pop_canvas_touch && w > 0 && h > 0)
		pop_canvas_touch(x, y, w, h);
}

// Whole longwords to zero, two at a time. A room's clear is 48 KB: 12 ms by
// memset from the cartridge against 6 from here (tools/lp_cost.py).
static POP_ONCHIP void clear_longs(uint32_t *d, uint32_t *end)
{
	do {
		d[0] = 0;
		d[1] = 0;
		d += 2;
	} while (d != end);
}

void pop_canvas_clear(int rows)
{
	if (rows > 0)
		clear_longs((uint32_t *) (void *) pop_canvas,
		            (uint32_t *) (void *) (pop_canvas + (size_t) rows * POP_SCREEN_W));
	touch(0, 0, POP_SCREEN_W, rows);
}

// Which patch groups the current level enables per slot (only slot 6 has
// patches; kept general).
static uint8_t patch_on[10][8];

void pop_slot_patches(int slot, const uint8_t *enabled8)
{
	memcpy(patch_on[slot], enabled8, 8);
}

// level_extra_images 1000:15BF: group k replaces images DS:03DE[k] ..
// DS:03E6[k] (1-based) when its flag for the level is set. The groups'
// bounds are pop_patch_first / pop_patch_last (pop_tables.h); the patch
// table of the set holds every replacement image by index.

const pop_image_t *pop_slot_image(int slot, int index)
{
	const pop_set_t *set = pop_slots[slot].set;
	const pop_image_t *img;
	int k;

	if (!set || index <= 0 || index > set->count)
		return 0;
	for (k = 0; k < 8; ++k) {
		if (patch_on[slot][k] && index >= pop_patch_first[k] && index <= pop_patch_last[k]) {
			int i;

			for (i = 0; i < set->npatch; ++i)
				if (set->patch[i].index == index)
					return set->patch[i].img.h ? &set->patch[i].img : 0;
		}
	}
	img = &set->img[index - 1];
	return img->h ? img : 0;
}

// floor(x / 5), from a 16-bit multiply where a blit's columns are: a division
// is a call to libgcc, and a blit makes several. 13108 / 65536 is 1/5 plus
// 1.3e-5, which stays under the 1/5 a multiple of five would need to go wrong
// for any x this small.
static inline int div5(int x)
{
	if ((unsigned) x < 1280u)
		return (int) (((uint32_t) (uint16_t) x * (uint16_t) 13108) >> 16);
	return x >= 0 ? x / 5 : -((4 - x) / 5);
}

// The canvas column of original column x: the kept columns before it
// (x - floor(x / 5); a dropped x gives its right neighbour's). Floor
// division, so a column left of the screen counts the same way.
static int drop5_x(int x)
{
	return x - div5(x);
}

static int phase_of(int x)
{
	int q = div5(x);

	return x - ((q << 2) + q);
}

//
// The blit. `x` is the original's column; the variant and the canvas
// column follow from it. The visible span is cut once: the clip
// rectangle's original columns are canvas columns too (the kept columns
// map one to one, in order), as the VGA driver clips to its window.
//
// The rows of a blit: `src` at the first row's first byte, pixels xa..xb-1
// of each row (two to a byte, the high nibble first) through the lut,
// written by the mode. The pairs go two at a time; the odd ends alone.
#define ODD_HEAD(stmt) if (xa & 1) { b = *s++ & 0xF; stmt; ++d; --n; }
#define TAIL(stmt)     if (n > 0) { b = *s >> 4; stmt; }

// The pixel values, kept for the next blit that wants the same ones. In
// on-chip RAM with the modes that read them, where a read costs a cycle and
// moves no work RAM row.
static POP_ONCHIP_DATA uint8_t blit_lut[16];

// The three modes that draw nearly every pixel (a room is opaque copies and
// its foreground pieces masked; a sprite is a masked image, or an OR over the
// shape a mask cleared), from on-chip RAM: only the source's cartridge reads
// and the canvas's own row left to pay for. A room's tiles are narrow and tall,
// so there are many rows: their shape is worked out once and the pairs run to
// an end pointer. One routine a mode, so the choice is not made again each row.
#define BLIT_HOT(name, one, pair)                                                  \
	static POP_ONCHIP void name(uint8_t *dst, const uint8_t *src, int rowbytes, int rows, \
	                            int xa, int xb)                                    \
	{                                                                              \
		const uint8_t *lut = blit_lut;                                             \
		const int odd = xa & 1;                                                    \
		const int pairbytes = (xb - xa - odd) & ~1;                                \
		const int tail = (xb - xa - odd) & 1;                                      \
		unsigned b;                                                                \
                                                                                   \
		src += xa >> 1;                                                            \
		dst += xa;                                                                 \
		do {                                                                       \
			const uint8_t *s = src;                                                \
			uint8_t *d = dst;                                                      \
			uint8_t *end;                                                          \
                                                                                   \
			if (odd) {                                                             \
				b = *s++ & 0xF;                                                    \
				one;                                                               \
				++d;                                                               \
			}                                                                      \
			for (end = d + pairbytes; d != end; d += 2) {                          \
				b = *s++;                                                          \
				pair;                                                              \
			}                                                                      \
			if (tail) {                                                            \
				b = *s >> 4;                                                       \
				one;                                                               \
			}                                                                      \
			src += rowbytes;                                                       \
			dst += POP_SCREEN_W;                                                   \
		} while (--rows > 0);                                                      \
	}

BLIT_HOT(blit_copy, *d = lut[b],
         d[0] = lut[b >> 4]; d[1] = lut[b & 0xF])
BLIT_HOT(blit_masked, if (b) *d = lut[b],
         if (b) { if (b >> 4) d[0] = lut[b >> 4]; if (b & 0xF) d[1] = lut[b & 0xF]; })
BLIT_HOT(blit_or, *d |= lut[b],
         d[0] |= lut[b >> 4]; d[1] |= lut[b & 0xF])

// The rest, which a frame meets far less, from work RAM.
static POP_RAMLEAF void blit_rows(int mode, uint8_t *dst, const uint8_t *src, int rowbytes, int rows,
                                  int xa, int xb, const uint8_t *lut, uint8_t colour)
{
	int r;

	for (r = 0; r < rows; ++r, src += rowbytes, dst += POP_SCREEN_W) {
		const uint8_t *s = src + (xa >> 1);
		uint8_t *d = dst + xa;
		int n = xb - xa;
		unsigned b;

		switch (mode) {
		case POP_BLIT_AND:
			ODD_HEAD(*d &= lut[b]);
			for (; n >= 2; n -= 2, d += 2) {
				b = *s++;
				d[0] &= lut[b >> 4];
				d[1] &= lut[b & 0xF];
			}
			TAIL(*d &= lut[b]);
			break;
		case POP_BLIT_XOR:
			ODD_HEAD(*d ^= lut[b]);
			for (; n >= 2; n -= 2, d += 2) {
				b = *s++;
				d[0] ^= lut[b >> 4];
				d[1] ^= lut[b & 0xF];
			}
			TAIL(*d ^= lut[b]);
			break;
		case POP_BLIT_PUNCH:
			ODD_HEAD(if (b) *d = 0);
			for (; n >= 2; n -= 2, d += 2) {
				b = *s++;
				if (b) {
					if (b >> 4)
						d[0] = 0;
					if (b & 0xF)
						d[1] = 0;
				}
			}
			TAIL(if (b) *d = 0);
			break;
		default:
			ODD_HEAD(if (b) *d = colour);
			for (; n >= 2; n -= 2, d += 2) {
				b = *s++;
				if (b) {
					if (b >> 4)
						d[0] = colour;
					if (b & 0xF)
						d[1] = colour;
				}
			}
			TAIL(if (b) *d = colour);
			break;
		}
	}
}
#undef ODD_HEAD
#undef TAIL

void pop_blit(int mode, int x, int y, const pop_image_t *img, int bank)
{
	static int lut_for = -1;
	int dx, w, rowbytes, xa, xb, ya, yb, cx0, cx1, i, phase, want;
	const uint8_t *src;
	uint8_t colour = (uint8_t) (mode & 0xBF);

	if (!img || img->h == 0)
		return;
	dx = drop5_x(x);
	phase = phase_of(x);
	w = img->ws[phase];
	rowbytes = (w + 1) >> 1;
	src = pop_gfx_blob + img->off[phase];
	cx0 = drop5_x(clip_x0);
	cx1 = drop5_x(clip_x1);
	if (cx0 < 0)
		cx0 = 0;
	if (cx1 > POP_SCREEN_W)
		cx1 = POP_SCREEN_W;
	xa = cx0 - dx;
	if (xa < 0)
		xa = 0;
	xb = cx1 - dx;
	if (xb > w)
		xb = w;
	ya = y < clip_y0 ? clip_y0 : y;
	yb = y + img->h > clip_y1 ? clip_y1 : y + img->h;
	if (xa >= xb || ya >= yb)
		return;
	BLITLOG("blit mode %02x x %d y %d w %d h %d bpp %d bank %d off %lu clip %d..%d [%s]\n", mode, x, y, img->w, img->h, img->bpp, bank,
	        (unsigned long) img->off[0], clip_x0, clip_x1, pop_draw_tag);
	// the pixel values: vga_expand_4bpp 1CC8:77FC adds the bank to the
	// nonzero pixels; a 1bpp image is a mask
	want = img->bpp == 4 ? 0x100 + (bank & 0xFF) : img->bpp == 1 ? 1 : 0;
	if (want != lut_for) {
		lut_for = want;
		for (i = 0; i < 16; ++i) {
			if (img->bpp == 4)
				blit_lut[i] = (uint8_t) (i ? i + (bank << 4) : 0);
			else if (img->bpp == 1)
				blit_lut[i] = (uint8_t) (i ? 0xFF : 0);
			else
				blit_lut[i] = (uint8_t) i;
		}
	}
	src += (ya - y) * rowbytes;
	if (mode == POP_BLIT_COPY)
		blit_copy(pop_canvas + ya * POP_SCREEN_W + dx, src, rowbytes, yb - ya, xa, xb);
	else if (mode == POP_BLIT_MASKED)
		blit_masked(pop_canvas + ya * POP_SCREEN_W + dx, src, rowbytes, yb - ya, xa, xb);
	else if (mode == POP_BLIT_OR)
		blit_or(pop_canvas + ya * POP_SCREEN_W + dx, src, rowbytes, yb - ya, xa, xb);
	else
		blit_rows(mode, pop_canvas + ya * POP_SCREEN_W + dx, src, rowbytes, yb - ya, xa, xb, blit_lut, colour);
	touch(dx + xa, ya, xb - xa, yb - ya);
}

// 1000:C716: a character's x from its 280-wide grid to the screen's 320.
int pop_x_scale_c716(int x)
{
	return (int) (((long) x * 0x140) / 0x118);
}

// ---------------------------------------------------------------------------
// The peels: what a sprite covered, put back before the next frame
// (peel_save 1000:B2D4 / 1CC8:3B81, peels_restore 1000:BD1A / 1CC8:3B52)
// ---------------------------------------------------------------------------

// The original keeps 0x32 ("Peels OverFlow" past it) as allocated
// copies; here a fixed store. On the reference VGA set-up (1CC8:0463
// aligns to the pixel) a peel is the image's whole rectangle, clipped to
// the screen only.
#define PEEL_MAX   50
#ifndef PEEL_BYTES              // CFLAGS_EXTRA=-DPEEL_BYTES=n forces the overflow path in a test
#define PEEL_BYTES 32768
#endif
// The port's: should the store fill, a peel's rows on the text line (below
// the play area, which the fallback's room redraw does not cover) are kept
// here, so that the text line still comes back whole (pop_render.c).
#define PEEL_LINE_MAX   PEEL_MAX
#define PEEL_LINE_BYTES 4096

static struct {
	int16_t x, y, w, h;
	uint32_t off;
	uint8_t line;               // in peel_line_store
} peels[PEEL_MAX + PEEL_LINE_MAX];
static int npeels, nline;
static uint32_t peel_used, line_used;
static uint8_t peel_store[PEEL_BYTES];
static uint8_t peel_line_store[PEEL_LINE_BYTES];
int pop_peel_overflow;

static void peel_save(int x, int y, int w, int h)
{
	int x1 = x + w, y1 = y + h, r, line = 0;
	uint8_t *dst;
	uint32_t off;

	if (x < 0)
		x = 0;
	if (y < 0)
		y = 0;
	if (x1 > POP_SCREEN_W)
		x1 = POP_SCREEN_W;
	if (y1 > page_h)
		y1 = page_h;
	w = x1 - x;
	h = y1 - y;
	if (w <= 0 || h <= 0)
		return;
	if (npeels - nline >= PEEL_MAX || peel_used + (uint32_t) (w * h) > PEEL_BYTES) {
		pop_peel_overflow = 1;
		// keep the rows on the text line, if any and if they fit
		if (y1 <= POP_PLAY_H)
			return;
		if (y < POP_PLAY_H)
			y = POP_PLAY_H;
		h = y1 - y;
		if (nline >= PEEL_LINE_MAX || line_used + (uint32_t) (w * h) > PEEL_LINE_BYTES)
			return;
		line = 1;
	}
	off = line ? line_used : peel_used;
	peels[npeels].x = (int16_t) x;
	peels[npeels].y = (int16_t) y;
	peels[npeels].w = (int16_t) w;
	peels[npeels].h = (int16_t) h;
	peels[npeels].off = off;
	peels[npeels].line = (uint8_t) line;
	dst = (line ? peel_line_store : peel_store) + off;
	for (r = 0; r < h; ++r, dst += w)
		memcpy(dst, pop_canvas + (y + r) * POP_SCREEN_W + x, (size_t) w);
	if (line) {
		line_used += (uint32_t) (w * h);
		++nline;
	} else {
		peel_used += (uint32_t) (w * h);
	}
	++npeels;
}

void pop_peel_restore(void)
{
	while (npeels > 0) {
		int i = --npeels, r;
		const uint8_t *src = (peels[i].line ? peel_line_store : peel_store) + peels[i].off;

		for (r = 0; r < peels[i].h; ++r, src += peels[i].w)
			memcpy(pop_canvas + (peels[i].y + r) * POP_SCREEN_W + peels[i].x, src, (size_t) peels[i].w);
		touch(peels[i].x, peels[i].y, peels[i].w, peels[i].h);
	}
	peel_used = 0;
	line_used = 0;
	nline = 0;
}

void pop_peel_drop(void)
{
	npeels = 0;
	nline = 0;
	peel_used = 0;
	line_used = 0;
}

// ---------------------------------------------------------------------------
// The lists
// ---------------------------------------------------------------------------

// The original caps its back and front lists at 200 (list_add_back
// 1000:B0E3 errors past it) and its rectangles at 300; a wall-heavy palace
// room queues over 300 entries here because the port keeps the rectangles
// in the same list.
#define LIST_MAX 512
#define SPRITE_MAX 50           // [44AA] caps at 0x32 ("MidTable Overflow")

static pop_draw_t lists[2][LIST_MAX];
static int list_n[2];

// A sprite entry (16 bytes at DS:3F34): the draw with its clip rectangle
// and the peel flag.
typedef struct {
	int16_t x, y;
	uint8_t slot, image, mode, save;
	int16_t clip_top, clip_bottom, clip_left, clip_right;
} sprite_t;

static sprite_t sprites[SPRITE_MAX];
static int nsprites;

void pop_list_clear(void)
{
	list_n[0] = list_n[1] = 0;
	nsprites = 0;
}

int pop_list_add_sprite(int save, int mode, int ybottom, int xlo, int xhi, int image, int slot)
{
	const pop_image_t *img;
	sprite_t *s;

	if (image == 0)
		return 0;
	img = pop_slot_image(slot, image);
	if (!img || nsprites >= SPRITE_MAX)
		return 1;
	s = &sprites[nsprites++];
	s->x = (int16_t) (xhi * 8 + xlo);
	s->y = (int16_t) (ybottom - img->h + 1);
	s->slot = (uint8_t) slot;
	s->image = (uint8_t) image;
	// facing right flips a set drawn facing left ([4EA8] = 0, DS:269A)
	s->mode = (uint8_t) (mode | ((char_direction_copy == 0 && pop_slot_faces_left[slot]) ? 0x80 : 0));
	s->save = (uint8_t) save;
	s->clip_top = clip_44c0;
	s->clip_bottom = clip_427e;
	s->clip_left = clip_44a0;
	s->clip_right = clip_44ba;
	return 1;
}

int pop_list_add(int list, int mode, int ybottom, int xlo, int xhi, int image, int slot)
{
	const pop_image_t *img;
	pop_draw_t *e;

	if (list == POP_LIST_SPRITE)
		return pop_list_add_sprite(0, mode, ybottom, xlo, xhi, image, slot);
	if (image == 0)
		return 0;
	img = pop_slot_image(slot, image);
	if (!img || list_n[list] >= LIST_MAX)
		return 1;
	e = &lists[list][list_n[list]++];
	e->x = (int16_t) (xhi * 8 + xlo);
	e->y = (int16_t) (ybottom - img->h + 1);
	e->slot = (uint8_t) slot;
	e->image = (uint8_t) image;
	e->mode = (uint8_t) mode;
	e->rect = 0;
#ifdef POP_HOST
	e->tag = pop_draw_tag;
#endif
	return 1;
}

static void fill_rect(int colour, int x0, int y0, int w, int h);

void pop_fill_rect(int colour, int x0, int y0, int w, int h)
{
	fill_rect(colour, x0, y0, w, h);
}

void pop_list_add_rect(int list, int colour, int w, int h, int ybottom, int xhi)
{
	pop_draw_t *e;

	if (list_n[list] >= LIST_MAX)
		return;
	e = &lists[list][list_n[list]++];
	e->x = (int16_t) (xhi * 8);
	e->y = (int16_t) (ybottom + 1 - h);
	e->image = (uint8_t) (w * 8);
	e->slot = (uint8_t) h;
	e->mode = (uint8_t) colour;
	e->rect = 1;
#ifdef POP_HOST
	e->tag = pop_draw_tag;
#endif
}

// The VGA fill (1CC8:62B9) on the canvas: original columns x0..x1-1
// become canvas columns by the drop rule.
static void fill_rect(int colour, int x0, int y0, int w, int h)
{
	int y, x1 = x0 + w, px0, px1, py0 = POP_SCREEN_H, py1 = 0;

	// the kept columns of x0..x1-1 are contiguous on the canvas
	if (x0 < 0)
		x0 = 0;
	if (x1 > POP_SRC_W)
		x1 = POP_SRC_W;
	while (x0 < x1 && POP_DROP5_DROPPED(x0))
		++x0;
	while (x1 > x0 && POP_DROP5_DROPPED(x1 - 1))
		--x1;
	if (x0 >= x1)
		return;
	px0 = POP_DROP5_X(x0);
	px1 = POP_DROP5_X(x1 - 1) + 1;
	BLITLOG("fill colour %d x %d..%d y %d h %d\n", colour, x0, x1, y0, h);
	for (y = y0; y < y0 + h; ++y) {
		if (y < 0 || y >= page_h)
			continue;
		memset(pop_canvas + y * POP_SCREEN_W + px0, colour, (size_t) (px1 - px0));
		if (y < py0)
			py0 = y;
		py1 = y + 1;
	}
	if (px0 < px1 && py0 < py1)
		touch(px0, py0, px1 - px0, py1 - py0);
}

// list_draw_sprite 1000:B4D8: the clip rectangle and the 280-grid scaling
// for the character sets (DS:269A), the flip, the peel, the blit.
static void draw_sprite(const sprite_t *s)
{
	const pop_set_t *set = pop_slots[s->slot].set;
	const pop_image_t *img = pop_slot_image(s->slot, s->image);
	int x = s->x, mode = s->mode & 0x7F;

	if (!img)
		return;
	if ((s->mode & 0x80) && set && set->flip)
		img = &set->flip[s->image - 1];
	if (pop_slot_faces_left[s->slot]) {
		pop_clip_set(s->clip_left, s->clip_top, s->clip_right, s->clip_bottom);   // 1CC8:35AE
		if (s->slot != 0)
			x = pop_x_scale_c716(x);
	}
	if (s->mode & 0x80)
		x -= img->w;                            // the flipped image hangs left of x
	if (s->save)
		peel_save(drop5_x(x), s->y, img->ws[phase_of(x)], img->h);
	pop_blit(mode, x, s->y, img, pop_slots[s->slot].bank);
	if (pop_slot_faces_left[s->slot])
		pop_clip_reset();                       // 1CC8:3614
}

// The flush of one list as 1000:BCB7 orders it: a list's rectangles
// (1000:B3CA -> list_draw_rect 1000:B7FC) before its images (1000:B387 ->
// list_draw_entry 1000:B407); the sprites in their order. The dirty
// rectangles the original merges for the screen copy (1000:BD5B) are
// the touches pop_canvas_touch receives.
void pop_list_flush(int list)
{
	int i;

	if (list == POP_LIST_SPRITE) {
		for (i = 0; i < nsprites; ++i)
			draw_sprite(&sprites[i]);
		nsprites = 0;
		return;
	}
	for (i = 0; i < list_n[list]; ++i) {
		const pop_draw_t *e = &lists[list][i];

		if (e->rect)
			fill_rect(e->mode, e->x, e->y, e->image, e->slot);
	}
	for (i = 0; i < list_n[list]; ++i) {
		const pop_draw_t *e = &lists[list][i];

		if (!e->rect) {
#ifdef POP_HOST
			pop_draw_tag = e->tag;
#endif
			pop_blit(e->mode, e->x, e->y, pop_slot_image(e->slot, e->image), pop_slots[e->slot].bank);
		}
	}
	list_n[list] = 0;
}
