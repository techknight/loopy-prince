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
#include "pop_save.h"
#include "pop_tables.h"
#include "pop_text.h"

#define BANK40 11               // 1000:22C6: set 40 with mask 0x800
#define BANK50 12               // set 50 with mask 0x1000
#define TEXT_COLOUR 0xBF        // 1CC8:8532(0x800, 0xF, 0xF): bank 11's colour 15 on VGA

static int step;
static int fade_in;

// 1000:22C6(a): TITLE.DAT's sets to their banks, then the DAC's entry
// 0xBE (bank 11, colour 14) to (4, 0, 0x18), the text pages' blue, or
// with a = 0 (the ending) to (0x20, 0, 0), a dark red.
static void load_sets(int blue)
{
	int i;

	for (i = 0; i < 16; ++i) {
		pop_dac[16 * BANK40 + i] = pop_set_title40.pal[i];
		pop_dac[16 * BANK50 + i] = pop_set_title50.pal[i];
	}
	pop_dac[0xBE] = (uint16_t) (blue ? ((4 >> 1) << 10 | (0x18 >> 1)) : ((0x20 >> 1) << 10));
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
static void hall_of_fame(void)        { draw40(0, 0, 0, 0); draw50(0x10, 0x18, 0x18, 3); pop_hof_draw(); }

void pop_title_begin(void)
{
	// load_sounds_b(0x37, 0x32): the title's tunes 50..55 are the
	// bake's; [44AE] = 0: a game from here starts with the full hour
	loaded_game_44ae = 0;
	load_sets(1);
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
		load_sets(1);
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
	case 14:                                    // the hall of fame, with entries, for 0xF0
		if (pop_hof_count != 0) {
			hall_of_fame();
			return wait(0xF0, ticks);
		}
		return pop_title_step(ticks);
	case 15:                                    // until nothing plays
		return POP_TITLE_WAIT_SOUND;
	case 16:                                    // both banks fade out; the page and the sets go
		return fade((1 << BANK40) | (1 << BANK50), 0, ticks);
	default:
		return POP_TITLE_DEMO;                  // 1000:4C70(0)
	}
}

// ---------------------------------------------------------------------------
// The ending (1000:333A after its scene)
// ---------------------------------------------------------------------------

static int rank;

void pop_ending_begin(void)
{
	// 1000:20BD: the sounds stopped, the level's freed, [10B0] = -1
	sound_stop_all();
	current_level = -1;
	step = 0;
	rank = POP_HOF_MAX;
}

int pop_ending_rank(void)
{
	return rank;
}

// The entry's box: the rect one row up, four columns left and forty
// columns short of the entry's (1CC8:07E7(-1, -0x28, -1, -4)), filled
// with 0xB7 (1CC8:3790); the letters in 0xBE from four columns in
// (1CC8:0538: the pen at left + 4), the cursor '_' alternating.
static const int16_t *entry_rect(void)
{
	return &pop_hof_rects[rank * 4];
}

void pop_ending_name_draw(const char *name, int cursor)
{
	const int16_t *r = entry_rect();
	char buf[POP_HOF_NAME + 2];
	int n = 0;

	while (name[n] && n < POP_HOF_NAME - 1) {
		buf[n] = name[n];
		++n;
	}
	if (cursor)
		buf[n++] = '_';
	buf[n] = 0;
	pop_clip_reset();
	pop_fill_rect(0xB7, r[1] - 4, r[0] - 1, (r[3] - 0x28) - (r[1] - 4), (r[2] - 1) - (r[0] - 1));
	pop_text_colour(0xBE);
	pop_text_draw(buf, r[1] + 4, r[0] - 1, r[3] - 0x28, r[2] - 1, 0, -1);
	pop_text_colour(0xF);
}

// The port's (DIFFERENCES.md "Title, demo, ending"): whether `s` and the
// cursor after it fit the entry box's text, r[1] + 4 .. r[3] - 0x28 (132
// pixels). The original takes up to 0x18 characters whatever their width,
// so a long name of wide letters wraps in the box and, in the list, runs
// into its time; the box ends 40 pixels before the row does, clear of the
// widest time.
int pop_ending_name_fits(const char *s)
{
	const int16_t *r = entry_rect();
	char buf[POP_HOF_NAME + 2];
	int n = 0;

	while (s[n] && n < POP_HOF_NAME) {
		buf[n] = s[n];
		++n;
	}
	buf[n++] = '_';
	buf[n] = 0;
	return n - 1 < POP_HOF_NAME && pop_text_width(buf) <= (r[3] - 0x28) - (r[1] + 4);
}

// 1CC8:3B52 puts the box's ground back, 1000:3932 draws the name, 3886
// writes the file.
void pop_ending_name_done(const char *name)
{
	int i;

	for (i = 0; i < POP_HOF_NAME - 1 && name[i]; ++i)
		pop_hof[rank].name[i] = name[i];
	pop_hof[rank].name[i] = 0;
	hall_of_fame();
	pop_hof_store();
}

int pop_ending_step(int *ticks)
{
	*ticks = 0;
	switch (step++) {
	case 0:                                     // tune 56 ([5164]); the sets with the red; the last page fades in
		sound_start(56);
		load_sets(0);
		page(3, 0x19);
		return fade(1 << BANK40, 1, ticks);
	case 1:                                     // 900 ticks
		return wait(900, ticks);
	case 2:                                     // the palace wiped in for 0xF0
		palace();
		return wait(0xF0, ticks);
	case 3:                                     // a place in the hall of fame: the palace fades out
		rank = pop_hof_rank();
		if (rank < POP_HOF_MAX && rank <= pop_hof_count)
			return fade(1 << BANK50, 0, ticks);
		step = 7;
		return pop_ending_step(ticks);
	case 4:                                     // the list with the new entry; both banks fade in
		pop_hof_insert(rank);
		hall_of_fame();
		pop_ending_name_draw("", 1);
		return fade((1 << BANK40) | (1 << BANK50), 1, ticks);
	case 5:
		return POP_TITLE_ENTER_NAME;
	case 6:                                     // 0x78 ticks after the entry
		return wait(0x78, ticks);
	case 7:                                     // the palace wiped in; until nothing plays or a key
		palace();
		return POP_TITLE_WAIT_SOUND_OR_KEY;
	case 8:                                     // bank 12 fades out; then the title
		return fade(1 << BANK50, 0, ticks);
	default:
		return POP_TITLE_OVER;
	}
}
