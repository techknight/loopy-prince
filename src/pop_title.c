// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// See pop_title.h. 1000:19B8 draws each picture on an offscreen page
// ([457E], [3124]) while the previous one is shown, and reveals it
// after the wait (1CC8:362A with the rect DS:040C, rows 106..195 and
// columns 24..296, which holds every overlay; 1000:1D99's wipe, 160
// two-column strips with no wait between them). Everything it reveals
// is what it drew last, so here each step draws the picture it will
// show and the platform shows the canvas: the same pictures for the
// same ticks, and the wipe is instant in both.
//

#include "pop_title.h"
#include "pop_cutscene.h"
#include "pop_char.h"
#include "pop_vars.h"
#include "pop_draw.h"
#include "pop_room.h"
#include "pop_gfx.h"

#define BANK40 11               // 1000:22C6: set 40 with mask 0x800
#define BANK50 12               // set 50 with mask 0x1000
#define TEXT_COLOUR 0xBF        // 1CC8:8532(0x800, 0xF, 0xF): bank 11's colour 15 on VGA

static int step;
static int fade_in;

// 1000:22C6(1): TITLE.DAT's sets to their banks, then the DAC's entry
// 0xBE (bank 11, colour 14) to (4, 0, 0x18): the text pages' blue.
static void load_sets(void)
{
	int i;

	for (i = 0; i < 16; ++i) {
		pop_dac[16 * BANK40 + i] = pop_set_title40.pal[i];
		pop_dac[16 * BANK50 + i] = pop_set_title50.pal[i];
	}
	pop_dac[0xBE] = (uint16_t) ((4 >> 1) << 10 | (0x18 >> 1));
}

// 1000:1E08(mode, y, x, palette, set, image): set 50's images through
// image_draw (mode 0 copies, 0x10 skips zero pixels: 1CC8:13BA), set
// 40's 1-bit pages through 1CC8:3A6C in the mode's colour.
static void draw50(int mode, int x, int y, int image)
{
	pop_clip_reset();
	pop_blit(mode, x, y, &pop_set_title50.img[image], BANK50);
}

static void draw40(int mode, int x, int y, int image)
{
	pop_clip_reset();
	pop_blit(mode, x, y, &pop_set_title40.img[image], BANK40);
}

// The pictures 19B8 composes
static void palace(void)              { draw50(0, 0, 0, 0); }
static void presents(void)            { palace(); draw50(0, 0x60, 0x6A, 1); }
static void a_game_by(void)           { palace(); draw50(0, 0x60, 0x7A, 2); }
static void title(void)               { palace(); draw50(0x10, 0x18, 0x6B, 3); draw50(0, 0x30, 0xB8, 4); }
static void page(int image, int y)    { draw40(0, 0, 0, 0); draw40(TEXT_COLOUR, 0x18, y, image); }

void pop_title_begin(void)
{
	// load_sounds_b(0x37, 0x32): the title's tunes 50..55 are the
	// bake's; [44AE] = 0: a game from here starts with the full hour
	loaded_game_44ae = 0;
	load_sets();
	step = 0;
}

int pop_title_fade(void)
{
	return pop_fade_advance(fade_in);
}

static int fade(int mask, int in, int *ticks)
{
	fade_in = in;
	pop_fade_start((unsigned) mask, in);
	*ticks = 2;                                 // 1CC8:19E5 / 1CBF: two ticks a step
	return POP_TITLE_FADE;
}

static int wait(int n, int *ticks)
{
	*ticks = n;
	return POP_TITLE_WAIT;
}

int pop_title_step(int *ticks)
{
	*ticks = 0;
	switch (step++) {
	case 0:                                     // the palace fades in (bank 12)
		palace();
		return fade(1 << BANK50, 1, ticks);
	case 1:                                     // tune 54; 0x82 ticks of the palace alone
		sound_start(54);                        // 1CC8:6698 with [515C] = DS:5084 + 4 * 54
		return wait(0x82, ticks);
	case 2:                                     // "Broderbund Software presents" for 0xCD
		presents();
		return wait(0xCD, ticks);
	case 3:                                     // the palace for 0x41
		palace();
		return wait(0x41, ticks);
	case 4:                                     // "a game by Jordan Mechner" for 0x10E
		a_game_by();
		return wait(0x10E, ticks);
	case 5:                                     // the palace for 0xEB
		palace();
		return wait(0xEB, ticks);
	case 6:                                     // the logo and the copyright line until the tune ends
		title();
		return POP_TITLE_WAIT_SOUND;
	case 7:                                     // tune 55; the first story page (wiped in) for 600 ticks
		sound_start(55);                        // [5160]
		page(1, 0x19);
		return wait(600, ticks);
	case 8:                                     // its fade out (bank 11), the sets unloaded
		return fade(1 << BANK40, 0, ticks);
	case 9:                                     // cutscene_run(0, 2F3C): the vizier and the princess
		return POP_TITLE_CUTSCENE;
	case 10:                                    // the sets again; the second page fades in
		load_sets();
		page(2, 0x19);
		return fade(1 << BANK40, 1, ticks);
	case 11:                                    // (the title drawn on the page) until nothing plays
		return POP_TITLE_WAIT_SOUND;
	case 12:                                    // the title wiped in, 0x78 ticks
		title();
		return wait(0x78, ticks);
	case 13:                                    // the credits page, 0x168 ticks
		page(4, 0x17);
		return wait(0x168, ticks);
	case 14:                                    // the hall of fame ([4258] entries: none until the save
		                                        // file is carried, R17) for 0xF0; then until nothing plays
		return POP_TITLE_WAIT_SOUND;
	case 15:                                    // both banks fade out; the page and the sets go
		return fade((1 << BANK40) | (1 << BANK50), 0, ticks);
	default:
		return POP_TITLE_DEMO;                  // 1000:4C70(0)
	}
}
