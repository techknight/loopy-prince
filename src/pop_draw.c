// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// See pop_draw.h.
//

#include <string.h>

#include "pop_draw.h"
#include "pop_tables.h"

uint8_t pop_canvas[POP_SCREEN_W * POP_SCREEN_H];
pop_slot_t pop_slots[10];

static int clip_x0, clip_y0, clip_x1 = POP_SRC_W, clip_y1 = POP_SCREEN_H;

void pop_clip_set(int x0, int y0, int x1, int y1)
{
	clip_x0 = x0 < 0 ? 0 : x0;
	clip_y0 = y0 < 0 ? 0 : y0;
	clip_x1 = x1 > POP_SRC_W ? POP_SRC_W : x1;
	clip_y1 = y1 > POP_SCREEN_H ? POP_SCREEN_H : y1;
}

void pop_clip_reset(void)
{
	clip_x0 = 0;
	clip_y0 = 0;
	clip_x1 = POP_SRC_W;
	clip_y1 = POP_SCREEN_H;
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

//
// The blit. `x` is the original's column; the variant and the canvas
// column follow from it. Rows outside the canvas are skipped, as the
// VGA driver clips to its window.
//
void pop_blit(int mode, int x, int y, const pop_image_t *img, int bank)
{
	int phase, dx, w, rowbytes, yy;
	const uint8_t *src;
	int colour = mode & 0xBF;
	int bank16 = bank << 4;

	if (!img || img->h == 0)
		return;
	phase = x % 5;
	if (phase < 0)
		phase += 5;
	dx = POP_DROP5_X(x);
	w = img->ws[phase];
	rowbytes = (w + 1) >> 1;
	src = pop_gfx_blob + img->off[phase];
	for (yy = 0; yy < img->h; ++yy, src += rowbytes) {
		int py = y + yy;
		uint8_t *dst;
		int xx;
		int ox = x;                         // the original column of canvas column dx + xx

		if (py < clip_y0 || py >= clip_y1)
			continue;
		dst = pop_canvas + py * POP_SCREEN_W;
		for (xx = 0; xx < w; ++xx, ++ox) {
			int px = dx + xx;
			uint8_t v;

			if (POP_DROP5_DROPPED(ox))
				++ox;                       // the variant skipped this source column
			if (px < 0 || px >= POP_SCREEN_W || ox < clip_x0 || ox >= clip_x1)
				continue;
			v = (xx & 1) ? (src[xx >> 1] & 0xF) : (src[xx >> 1] >> 4);
			if (img->bpp == 4) {
				if (v)
					v += bank16;
			} else if (img->bpp == 1) {
				v = v ? 0xFF : 0;
			}
			switch (mode) {
			case POP_BLIT_COPY:
				dst[px] = v;
				break;
			case POP_BLIT_AND:
				dst[px] &= v;
				break;
			case POP_BLIT_OR:
				dst[px] |= v;
				break;
			case POP_BLIT_XOR:
				dst[px] ^= v;
				break;
			case POP_BLIT_PUNCH:
				if (v)
					dst[px] = 0;
				break;
			case POP_BLIT_MASKED:
				if (v)
					dst[px] = v;
				break;
			default:
				if (v)
					dst[px] = (uint8_t) colour;
				break;
			}
		}
	}
}

// ---------------------------------------------------------------------------
// The lists
// ---------------------------------------------------------------------------

// The original caps its lists at 200 (list_add_back 1000:B0E3 errors past
// it) but draws a full room immediately ([3F0E] set), so its lists never
// fill; this drawer queues the whole room, and a wall-heavy palace room
// queues over 300 entries.
#define LIST_MAX 512

static pop_draw_t lists[2][LIST_MAX];
static int list_n[2];

void pop_list_clear(void)
{
	list_n[0] = list_n[1] = 0;
}

void pop_list_add(int list, int mode, int ybottom, int xlo, int xhi, int image, int slot)
{
	const pop_image_t *img = pop_slot_image(slot, image);
	pop_draw_t *e;

	if (!img || list_n[list] >= LIST_MAX)
		return;
	e = &lists[list][list_n[list]++];
	e->x = (int16_t) (xhi * 8 + xlo);
	e->y = (int16_t) (ybottom - img->h + 1);
	e->slot = (uint8_t) slot;
	e->image = (uint8_t) image;
	e->mode = (uint8_t) mode;
	e->rect = 0;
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
}

// The VGA fill (1CC8:62B9) on the canvas: original columns x0..x1-1
// become canvas columns by the drop rule.
static void fill_rect(int colour, int x0, int y0, int w, int h)
{
	int y, x;

	for (y = y0; y < y0 + h; ++y) {
		uint8_t *dst;

		if (y < 0 || y >= POP_SCREEN_H)
			continue;
		dst = pop_canvas + y * POP_SCREEN_W;
		for (x = x0; x < x0 + w; ++x) {
			int px;

			if (x < 0 || x >= POP_SRC_W || POP_DROP5_DROPPED(x))
				continue;
			px = POP_DROP5_X(x);
			dst[px] = (uint8_t) colour;
		}
	}
}

void pop_list_flush(int list)
{
	int i;

	for (i = 0; i < list_n[list]; ++i) {
		const pop_draw_t *e = &lists[list][i];

		if (e->rect)
			fill_rect(e->mode, e->x, e->y, e->image, e->slot);
		else
			pop_blit(e->mode, e->x, e->y, pop_slot_image(e->slot, e->image), pop_slots[e->slot].bank);
	}
	list_n[list] = 0;
}
