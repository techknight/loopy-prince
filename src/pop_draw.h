// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The composed frame and the original's draw lists, on the port's canvas.
//
// The original queues draws into three lists (list_add_back 1000:B0E3,
// list_add_fore 1000:B174, list_add_sprite 1000:B206) and flushes them
// through blit_by_mode 1000:B747 into the VGA driver (1CC8:6384,
// 1CC8:619B). This is that, over a 256x200 byte canvas of palette indices:
// an image drawn at original column x uses its phase variant x % 5 at
// column x - x/5 (pop_emit_gfx.py, DIFFERENCES.md "Screen"), so the
// canvas is the original's frame with every fifth column dropped.
//
// The canvas persists between frames as the original's page does: a
// sprite drawn with the peel flag saves what it covers (1000:B2D4), and
// the next frame puts the peels back first (1000:BD1A) before the marked
// tiles and the sprites are drawn again (pop_render.c).
//
// Hardware-free: the Loopy backend shows the canvas as its framebuffer
// and learns what changed through pop_canvas_touch; the host harness
// compares the canvas with tools/pop_room.py.
//

#ifndef POP_DRAW_H
#define POP_DRAW_H

#include <stdint.h>

#include "pop_screen.h"
#include "pop_gfx.h"

// The blit modes of blit_by_mode 1000:B747, as the VGA driver performs them.
#define POP_BLIT_COPY   0      // 1CC8:6459: opaque
#define POP_BLIT_AND    1
#define POP_BLIT_OR     2
#define POP_BLIT_XOR    3
#define POP_BLIT_PUNCH  9      // 1CC8:64B3: the image's shape in colour 0
#define POP_BLIT_MASKED 0x10   // 1CC8:2270: zero pixels skipped
#define POP_BLIT_COLOUR 0x40   // 1CC8:619B: the image's shape in colour (mode & 0xBF)

extern uint8_t pop_canvas[POP_SCREEN_W * POP_SCREEN_H];

// The host's blit log (POP_TRACE_BLITS=1) names the routine each blit
// came from: the drawers set the tag on entry.
#ifdef POP_HOST
extern const char *pop_draw_tag;
#define POP_DRAW_TAG(name) (pop_draw_tag = (name))
#else
#define POP_DRAW_TAG(name) ((void) 0)
#endif

// Called with every canvas rectangle a draw changed (canvas columns),
// when set: the backend's dirty-band bookkeeping.
extern void (*pop_canvas_touch)(int x, int y, int w, int h);

// Rows 0..rows-1 to colour 0 (1CC8:3790 on the play surface DS:1098,
// 320x192: the hit points below it stay).
void pop_canvas_clear(int rows);

// The image-set slots of DS:4534 (gfx.md): which set and which palette
// bank (added to nonzero 4bpp pixels, vga_expand_4bpp 1CC8:77FC).
typedef struct {
	const pop_set_t *set;
	uint8_t bank;
} pop_slot_t;

extern pop_slot_t pop_slots[10];

// The image at a 1-based index of a slot, or 0 for none / empty; the
// level patches (level_extra_images 1000:15BF) are looked up first.
const pop_image_t *pop_slot_image(int slot, int index);
void pop_slot_patches(int slot, const uint8_t *enabled8);   // which of the 8 groups apply

// Draw an image at original x (0..319), top y, with a blit mode, inside
// the clip rectangle (original columns x0..x1-1, rows y0..y1-1; the whole
// screen unless pop_clip_set narrowed it: 1CC8:35AE / 3614).
void pop_blit(int mode, int x, int y, const pop_image_t *img, int bank);
void pop_clip_set(int x0, int y0, int x1, int y1);
void pop_clip_reset(void);
// The surface's rows (and the clip reset to them): POP_PLAY_H while the
// game draws its play area on the page DS:1098, POP_SCREEN_H otherwise.
void pop_page_set(int h);

// The VGA fill (1CC8:3790 -> 62B9) of original columns x0..x0+w-1, rows
// y0..y0+h-1 with a DAC colour.
void pop_fill_rect(int colour, int x0, int y0, int w, int h);

// 1000:C716: a character's x from its 280-wide grid to the screen's 320.
int pop_x_scale_c716(int x);

// The lists. An entry as the original keeps it: x_hi*8 + x_lo, the top y
// (list_add_back stores y_bottom - height + 1), slot, 1-based image, mode.
typedef struct {
	int16_t x, y;
	uint8_t slot, image, mode;
	uint8_t rect;           // a filled rectangle: x, y its top-left, image its width, slot its height, mode its colour
#ifdef POP_HOST
	const char *tag;        // the drawer that queued it (the blit log)
#endif
} pop_draw_t;

#define POP_LIST_BACK   0
#define POP_LIST_FORE   1
#define POP_LIST_SPRITE 2

void pop_list_clear(void);
// Queue an image; returns 1 when the image index is not 0 (list_add_back's
// result, which draw_tile_lower 1000:AA3D reads). The sprite list takes
// the character-drawing state of the moment: the direction [4EA8] decides
// the flip, the clip rectangle [44A0]/[44C0]/[44BA]/[427E] is copied in.
int pop_list_add(int list, int mode, int ybottom, int xlo, int xhi, int image, int slot);
// list_add_sprite 1000:B206 with its peel flag (1 for the objects,
// 1000:C196; 0 for the tile pieces routed there, 1000:BF06 / BF81).
int pop_list_add_sprite(int save, int mode, int ybottom, int xlo, int xhi, int image, int slot);
// list_add_rect 1000:B320 -> list_draw_rect 1000:B7FC: a filled rectangle
// of DAC colour `colour`, `w` and `h` in 8-pixel and pixel units, its
// bottom row at ybottom, its left edge at xhi*8.
void pop_list_add_rect(int list, int colour, int w, int h, int ybottom, int xhi);
// Draw a list and empty it: rectangles first, then images (1000:BCB7's
// order B3CA then B387); the sprite list in its order (list_draw_sprite
// 1000:B4D8), peeling the flagged entries.
void pop_list_flush(int list);

// The peels: put back in reverse order (1000:BD1A), or forgotten when the
// page is redrawn whole. pop_peel_overflow is set when the store could
// not keep one (the original errors out at 0x32); a full redraw clears
// the picture.
void pop_peel_restore(void);
void pop_peel_drop(void);
extern int pop_peel_overflow;

#endif
