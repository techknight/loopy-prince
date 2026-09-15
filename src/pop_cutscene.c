// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// See pop_cutscene.h. Cited inline; the scene routines are scripts of
// the steps the originals take between their attract_loop waits.
//

#include <string.h>

#include "pop_cutscene.h"
#include "pop_char.h"
#include "pop_kid.h"
#include "pop_vars.h"
#include "pop_draw.h"
#include "pop_render.h"
#include "pop_room.h"
#include "pop_tables.h"
#include "pop_gfx.h"

int pop_cutscene_skip;
int pop_cutscene_by_key;

// The script's steps (the routines' calls between attract_loop waits).
enum {
	S_END,
	S_SOUND,                // 1000:1480(id)
	S_HOURGLASS,            // 1000:313D -> 312A: the sand level from the minutes left
	S_PRINCESS,             // 1000:2C2C: charid 5 at (0x78, 0xA6) facing left, sequence 0x5E stepped once
	S_FACE_RIGHT,           // 1000:2BF6's tail: [3F21] = 0
	S_MOUSE,                // 1000:2B72: charid 0x18 at (199, 0xA7) facing left, sequence 0x69 stepped once
	S_POS,                  // Char.x = a, Char.y = b (b < 0: unchanged)
	S_SEQ_STEP,             // 1000:627E(a) then 739C
	S_TO_KID,               // 1000:75AC
	S_TO_GUARD,             // 1000:75D6
	S_FADE_IN,              // 1000:3998
	S_WAIT,                 // attract_loop(a)
	S_KID_SEQ,              // 1000:2B41(a): the kid's next sequence
	S_GUARD_SEQ,            // 1000:2B28(a): the guard's
	S_KID_FRAME0,           // [4556] = 0: the kid slot no longer drawn
	S_FADE_OUT,             // 1000:3A9C
	S_VIZIER,               // 1000:2C4F: charid 6 at (0xC6, 0xA6) facing left, sequence 0x5F stepped once
	S_WAIT_SOUND,           // attract_loop(1) until nothing plays (1CC8:6723)
	S_TICKS,                // [3F10] = a: the attract frame's ticks
	S_FLASH,                // [454E] = a frames of DAC entry 0 in colour b (1000:326B)
	S_SAND,                 // [5B54] = a
	S_SAND_ON,              // [4568] = 0
	S_KEYS_OFF,             // [5A7C] = 1: keys do not end the scene
	S_VOLUME_ON,            // 1CC8:66D5(0xF) when [3188] is 0: the ending is heard
	S_PRINCESS_END,         // 1000:2C00: the princess (2C2C) then at (0x88, 0xA4), sequence 0x6D stepped
	S_PRINCE,               // 1000:2C72: charid 0 at (0xC6, 0xA4) facing left, sequence 1 stepped
	S_MOUSE_END,            // 1000:2C1D: the mouse (2B72) then x - 2, y 0xA4
	S_WAIT_SILENCE,         // the loop on 1CC8:6723 without frames (the screen is dark)
};

typedef struct {
	uint8_t op;
	int16_t a, b;
} step_t;

// cutscene_l2_l6 1000:2F08 (levels 2 and 6, and 12 with little sand left)
static const step_t script_l2_l6[] = {
	{ S_SOUND, 0x1B, 0 }, { S_HOURGLASS, 0, 0 },
	{ S_PRINCESS, 0, 0 }, { S_FACE_RIGHT, 0, 0 }, { S_TO_GUARD, 0, 0 },
	{ S_FADE_IN, 0, 0 }, { S_WAIT, 0x1A, 0 }, { S_FADE_OUT, 0, 0 }, { S_END, 0, 0 },
};

// cutscene_l4 1000:2ED4
static const step_t script_l4[] = {
	{ S_SOUND, 0x1B, 0 }, { S_HOURGLASS, 0, 0 },
	{ S_PRINCESS, 0, 0 }, { S_POS, 0x5C, 0xA2 }, { S_SEQ_STEP, 0x67, 0 }, { S_TO_GUARD, 0, 0 },
	{ S_FADE_IN, 0, 0 }, { S_WAIT, 0x1A, 0 }, { S_FADE_OUT, 0, 0 }, { S_END, 0, 0 },
};

// cutscene_l8 1000:2C95: the mouse runs in, the princess follows it
static const step_t script_l8[] = {
	{ S_SOUND, 0x23, 0 }, { S_HOURGLASS, 0, 0 },
	{ S_MOUSE, 0, 0 }, { S_POS, 0x90, -1 }, { S_SEQ_STEP, 0x6A, 0 }, { S_TO_KID, 0, 0 },
	{ S_PRINCESS, 0, 0 }, { S_POS, 0x83, 0xA9 }, { S_SEQ_STEP, 0x6E, 0 }, { S_TO_GUARD, 0, 0 },
	{ S_FADE_IN, 0, 0 }, { S_WAIT, 0x14, 0 }, { S_KID_SEQ, 0x6B, 0 }, { S_WAIT, 0x14, 0 },
	{ S_GUARD_SEQ, 0x6F, 0 }, { S_WAIT, 0x14, 0 }, { S_KID_FRAME0, 0, 0 }, { S_FADE_OUT, 0, 0 }, { S_END, 0, 0 },
};

// cutscene_l9 1000:2CFF
static const step_t script_l9[] = {
	{ S_SOUND, 0x23, 0 }, { S_HOURGLASS, 0, 0 },
	{ S_PRINCESS, 0, 0 }, { S_FACE_RIGHT, 0, 0 }, { S_POS, 0x90, 0xA9 }, { S_SEQ_STEP, 0x5E, 0 }, { S_TO_GUARD, 0, 0 },
	{ S_FADE_IN, 0, 0 }, { S_MOUSE, 0, 0 }, { S_TO_KID, 0, 0 }, { S_WAIT, 5, 0 },
	{ S_GUARD_SEQ, 0x70, 0 }, { S_WAIT, 9, 0 }, { S_KID_SEQ, 0x72, 0 }, { S_WAIT, 0x3A, 0 },
	{ S_FADE_OUT, 0, 0 }, { S_END, 0, 0 },
};

// cutscene_l12 1000:2E75, with enough sand left
static const step_t script_l12[] = {
	{ S_HOURGLASS, 0, 0 }, { S_PRINCESS, 0, 0 }, { S_POS, 0x9C, -1 }, { S_TO_GUARD, 0, 0 },
	{ S_SOUND, 0x28, 0 },
	{ S_FADE_IN, 0, 0 }, { S_WAIT, 2, 0 }, { S_GUARD_SEQ, 0x62, 0 }, { S_WAIT, 0x18, 0 },
	{ S_FADE_OUT, 0, 0 }, { S_END, 0, 0 },
};

// cutscene_intro 1000:2F3C: the attract's story (1000:19B8 -> 3638(0, 2F3C, 0)):
// the vizier turns the hourglass before the princess
static const step_t script_intro[] = {
	{ S_PRINCESS, 0, 0 }, { S_TO_GUARD, 0, 0 },
	{ S_FADE_IN, 0, 0 },
	{ S_VIZIER, 0, 0 }, { S_TO_KID, 0, 0 }, { S_WAIT, 2, 0 },
	{ S_SOUND, 0x32, 0 }, { S_WAIT_SOUND, 0, 0 },
	{ S_TICKS, 8, 0 }, { S_WAIT, 5, 0 },
	{ S_SOUND, 4, 0 }, { S_WAIT_SOUND, 0, 0 },      // with a Sound Blaster: the reference has one
	{ S_SOUND, 0x33, 0 }, { S_WAIT, 3, 0 },
	{ S_GUARD_SEQ, 0x62, 0 }, { S_WAIT, 5, 0 },
	{ S_KID_SEQ, 0x60, 0 }, { S_WAIT, 6, 0 },
	{ S_SOUND, 0x35, 0 }, { S_KID_SEQ, 0x61, 0 }, { S_WAIT, 4, 0 }, { S_WAIT, 0x12, 0 },
	{ S_KID_SEQ, 0x60, 0 }, { S_WAIT, 0x1E, 0 },
	{ S_KID_SEQ, 0x61, 0 }, { S_WAIT, 0x23, 0 },
	{ S_KID_SEQ, 0x66, 0 }, { S_TICKS, 7, 0 }, { S_WAIT, 1, 0 },
	{ S_GUARD_SEQ, 0x63, 0 }, { S_WAIT, 0x11, 0 },
	{ S_SAND, 1, 0 }, { S_FLASH, 5, 0xF }, { S_WAIT_SOUND, 0, 0 },
	{ S_KID_SEQ, 0x64, 0 }, { S_SAND_ON, 0, 0 }, { S_WAIT, 6, 0 },
	{ S_SOUND, 0x34, 0 }, { S_WAIT, 0x18, 0 },
	{ S_SAND, 2, 0 }, { S_WAIT, 9, 0 },
	{ S_GUARD_SEQ, 0x71, 0 }, { S_WAIT, 0x1C, 0 },
	{ S_FADE_OUT, 0, 0 }, { S_END, 0, 0 },
};

// cutscene_ending 1000:2D64 (1000:333A -> 3638(1, 2D64, 1)): the prince
// comes to the princess; no fade in (1000:1730 shows the page as it is)
static const step_t script_ending[] = {
	{ S_KEYS_OFF, 0, 0 }, { S_VOLUME_ON, 0, 0 },
	{ S_SOUND, 0x1A, 0 },
	{ S_PRINCESS_END, 0, 0 }, { S_TO_GUARD, 0, 0 },
	{ S_PRINCE, 0, 0 }, { S_TO_KID, 0, 0 },
	{ S_WAIT, 8, 0 },
	{ S_GUARD_SEQ, 0x6C, 0 }, { S_WAIT, 5, 0 },
	{ S_KID_SEQ, 0xD, 0 }, { S_WAIT, 2, 0 },
	{ S_KID_FRAME0, 0, 0 }, { S_WAIT, 0x27, 0 },
	{ S_MOUSE_END, 0, 0 }, { S_TO_KID, 0, 0 }, { S_WAIT, 9, 0 },
	{ S_KID_SEQ, 0x65, 0 }, { S_WAIT, 0x29, 0 },
	{ S_FADE_OUT, 0, 0 }, { S_WAIT_SILENCE, 0, 0 }, { S_END, 0, 0 },
};

// 1000:2E1F (1000:35FF -> 3638(1, 2E1F, 1)): the hourglass run out
static const step_t script_timeout[] = {
	{ S_KEYS_OFF, 0, 0 },
	{ S_SAND, 7, 0 },                           // 1000:312A(7), then [4568] = -1: the sand's top stays off, the level image 9 shows the glass run out
	{ S_SOUND, 0x24, 0 },
	{ S_FADE_IN, 0, 0 },
	{ S_WAIT, 2, 0 }, { S_WAIT, 0x64, 0 },
	{ S_FADE_OUT, 0, 0 }, { S_WAIT_SILENCE, 0, 0 }, { S_END, 0, 0 },
};

enum { PH_NONE, PH_WAIT_SOUND, PH_SCRIPT, PH_FADE_IN, PH_WAIT, PH_FADE_OUT, PH_WAIT_SOUND_FRAMES };

static int pending_level;
static const step_t *script;
static int step_at;
static int phase;
static int fade_step;

// The attract loop's spin against the PC's clocks. 1000:3998 / 3A9C run
// 2944(1) frame by frame while the fade object lives; the object steps
// in the spin (29D4) as fast as it can, and each step's dac_write waits
// for the vertical retrace twice (1CC8:7B4F for the mask's banks 0 and
// 10: 1B7E's `(i & 3) == 0`), so a step is two of the VGA's 70.086 Hz
// retraces, 28.54 ms. The frame ends when the spin finds the countdown
// at zero -- the [3F10]-th 60 Hz tick since 294D set it -- at the end of
// the step then running, or at once when the fade's last step lands
// (2944 returns 2). So the steps a frame gets, and the frame's length,
// follow the phase of the two clocks. The port keeps a clock in
// microseconds from the scene's start with the phases the BizHawk
// recording of the intro shows: the retrace edges at multiples of 14268
// us, the tick edges at 14000 us + multiples of 16667 us; the fade in's
// 64 steps then fall 4, 4, 4, 4, 4, 4, 4, 4, 3, 4, 3, 4, 3, 4, 3, 4, 3,
// 1 a frame as recorded (the fade out's match from its third frame; its
// creation, 1D1E, costs two retraces before its first frame).
#define VT_TICK_US      16667
#define VT_TICK_PHASE   14000
#define VT_RETRACE_US   14268
static int32_t vt;                      // us since the scene's start
static int sched_on;                    // pop_fade_advance records its step in pop_fade_sched
struct pop_fade_sched pop_fade_sched;
int32_t pop_cutscene_frame_us;
static unsigned fade_mask;              // the banks the fade moves
static uint16_t fade_target[256];       // the palette the fade goes to (1CC8:1A47 keeps the DAC it found)
static uint8_t fade_cur[256][3];        // the working 6-bit components (1B7E / 1DE7 move them by one a frame)
static int16_t flame_phase[6];          // DS:0ED8 + 6 i: each flame's colour phase
static int16_t sand_frame[2];           // DS:0F0E: each sand stream's frame

#define FADE_MASK 0x6689                // the banks 1000:3998 / 3A9C fade: 0, 3, 7, 9, 10, 13, 14

static int room_drawn;
static int scene_level;                 // the scene's level; 0 the intro, the negatives the ending and the time-out
static void flame(int paint, int i);

// 1000:3638's picture on the page: set 950's image 1 from the top, set
// 980's OR-ed from row 0x8E, the six flames (378B(0, i)). The page
// ([457E]) is the play area's 320x192 in the game (1000:4C70 makes it
// from DS:1098), which the ending's scene inherits (1000:333A runs it
// before making its own 320x200 page for the hall of fame), and the
// whole 320x200 in the attract and the time-out (1000:35FF:
// 1CC8:1781(DS:2A70) first), so a level's scene and the ending lose the
// room's bottom eight rows: the screen keeps the black of 3638's clear.
static void draw_room(void)
{
	int i;

	if (room_drawn)
		return;
	room_drawn = 1;
	pop_canvas_clear(POP_SCREEN_H);
	pop_clip_set(0, 0, POP_SRC_W, scene_level > 0 || scene_level == POP_CUTSCENE_ENDING ? POP_PLAY_H : POP_SCREEN_H);
	pop_blit(0, 0, 0, pop_slot_image(8, 1), 13);
	pop_blit(2, 0, 0x8E, pop_slot_image(9, 1), 14);
	pop_clip_reset();
	for (i = 0; i < 6; ++i) {
		flame_phase[i] = (int16_t) pop_cutscene_flames[i * 3 + 2];
		flame(0, i);
	}
}

// 1000:313D: the sand level from the minutes left against DS:0EFE.
static int hourglass_level(void)
{
	int i = 0;

	while (i < 4 && pop_hourglass_minutes[i] <= remaining_minutes)
		++i;
	return 6 - i;
}

// 1000:378B(paint, i): one of the six flames flickers to its next colour
// (DS:0EF8) at its pixel (DS:0ED4).
static void flame(int paint, int i)
{
	int colour = 0xF;

	flame_phase[i] = (int16_t) ((flame_phase[i] + 1) % 5);
	colour = pop_cutscene_flame_colours[flame_phase[i]];
	pop_fill_rect(colour, pop_cutscene_flames[i * 3], pop_cutscene_flames[i * 3 + 1], 1, 1);
	(void) paint;                               // the original's dirty-rectangle bookkeeping
}

// 1000:90CA: the sand's next frame, mostly the next one, sometimes any.
static int sand_next(int cur)
{
	int r = prandom(0xFF);

	if (r != cur) {
		if (r < 9)
			return r;
		r = cur;
	}
	++r;
	return r > 8 ? 0 : r;
}

// 1000:316B: the two sand streams (slot 1's images 1..9 at DS:0F06 / 0F0A).
static void sand(void)
{
	int k;

	for (k = 0; k < 2; ++k) {
		int i = sand_toggle_4eb4 == 0;

		sand_toggle_4eb4 = (int16_t) i;
		sand_frame[i] = (int16_t) sand_next(sand_frame[i]);
		pop_list_add(POP_LIST_BACK, 0, 0x74, pop_sand_streams[2 + i], pop_sand_streams[i], sand_frame[i] + 1, 1);
	}
}

// 1000:31C6: the sand falling in the hourglass's neck (slot 8's images
// 10..12), and the sand level (images 3..8, peeled).
static void hourglass(void)
{
	if (hourglass_top_4568 >= 0) {
		hourglass_top_4568 = (int16_t) ((hourglass_top_4568 + 1) % 3);
		if (hourglass_5b54 > 6)
			return;
		pop_list_add(POP_LIST_FORE, 0x10, 0xA4, 0, 0x14, hourglass_top_4568 + 10, 8);
	}
	if (hourglass_5b54 != 0)
		pop_list_add_sprite(1, 0x10, 0xA8, 0, 0x13, hourglass_5b54 + 2, 8);
}

// 1000:2A9E's additions between the tile scan and the flush.
static void extras(void)
{
	pop_list_add(POP_LIST_FORE, 0x10, 0xA7, 0, 0x1E, 2, 8);
	sand();
	hourglass();
}

// 1000:2A2E: the picture, and on the odd counts a flame flickers.
static void draw(void)
{
	pop_render_cutscene_frame(extras);
	if (attract_countdown & 1)
		flame(1, prandom(5));
}

// 1000:2A70 / 2A87: the two characters' sequences step.
static void animate(void)
{
	kid_to_char();
	if (Char.frame != 0) {
		seq_step();
		char_to_kid();
	}
	load_guard();
	if (Char.frame != 0) {
		seq_step();
		char_to_guard();
	}
}

// One attract_loop 1000:2944 frame's work: the sequences, the flash, the
// picture, the sound. Returns 1 when a key ends the scene.
static int attract_frame(void)
{
	animate();
	if (flags_454e != 0)
		flash_colour = flags_4f84;              // 1000:326B
	draw();
	if (flags_454e != 0) {
		--flags_454e;
		flash_colour = 0;                       // 1000:32E4
	}
	if (sound_playing() == 0)
		play_pending_sound_14bf();
	if (demo_keys_5a7c == 0 && pop_cutscene_key()) {
		sound_stop_all();
		pop_cutscene_by_key = 1;
		return 1;
	}
	return 0;
}

// The fade objects (1CC8:1A47 / 1D1E): the targets are the DAC as it
// stands; the fade in starts from black and raises each 6-bit component
// by one a step while it is below the target (1B7E, 64 steps); the
// fade out lowers each by one until all are zero (1DE7). The cutscenes
// step them once an attract frame (1A47(0, ..)); the title every two
// ticks (1A47(2, ..): [34C8] = 2 spun out in each step).
void pop_fade_start(unsigned mask, int in)
{
	int i, b;

	fade_mask = mask;
	memcpy(fade_target, pop_dac, sizeof fade_target);
	for (i = 0; i < 256; ++i) {
		uint16_t v = fade_target[i];
		int r = ((v >> 10) & 31) << 1, g = ((v >> 5) & 31) << 1, bl = (v & 31) << 1;

		b = i >> 4;
		if (fade_mask & (1u << b)) {
			fade_cur[i][0] = (uint8_t) (in ? 0 : r);
			fade_cur[i][1] = (uint8_t) (in ? 0 : g);
			fade_cur[i][2] = (uint8_t) (in ? 0 : bl);
			pop_dac[i] = (uint16_t) (((fade_cur[i][0] >> 1) << 10) | ((fade_cur[i][1] >> 1) << 5) | (fade_cur[i][2] >> 1));
		}
	}
	fade_step = 0x40;
}

// -> 1 when the fade is done
int pop_fade_advance(int in)
{
	int i, c, moving = 0;

	if (in)
		--fade_step;
	for (i = 0; i < 256; ++i) {
		int r, g, bl;

		if (!(fade_mask & (1u << (i >> 4))))
			continue;
		r = ((fade_target[i] >> 10) & 31) << 1;
		g = ((fade_target[i] >> 5) & 31) << 1;
		bl = (fade_target[i] & 31) << 1;
		for (c = 0; c < 3; ++c) {
			int t = c == 0 ? r : c == 1 ? g : bl;

			if (in) {
				if (fade_step < t)
					++fade_cur[i][c];
			} else if (fade_cur[i][c] != 0) {
				--fade_cur[i][c];
				moving = 1;
			}
		}
		pop_dac[i] = (uint16_t) (((fade_cur[i][0] >> 1) << 10) | ((fade_cur[i][1] >> 1) << 5) | (fade_cur[i][2] >> 1));
	}
	if (sched_on && pop_fade_sched.n < POP_FADE_STEPS_MAX)
		memcpy(pop_fade_sched.dac[pop_fade_sched.n], pop_dac, sizeof pop_dac);
	if (!in && !moving) {
		// 1CC8:1DA2: the fade-out's end clears the screen and puts the
		// DAC back as it was
		pop_canvas_clear(POP_SCREEN_H);
		memcpy(pop_dac, fade_target, sizeof fade_target);
		return 1;
	}
	return in ? fade_step == 0 : 0;
}

static void run_script(void);
static int32_t next_edge(int32_t t, int32_t period, int32_t phase0);

int pop_cutscene_pending(void)
{
	return pending_level != 0;
}

int pop_cutscene_pending_level(void)
{
	return pending_level;
}

int pop_cutscene_waiting(void)
{
	return phase == PH_WAIT_SOUND && step_at == 0;
}

// The setting: 1000:3638 up to the routine.
void pop_cutscene_begin(int level)
{
	int i;

	pending_level = 0;
	scene_level = level;
	pop_cutscene_by_key = 0;
	// 1000:157D(3): the character slots go; PV.DAT's sets take 8, 9
	// (the room's two halves, masks 0x2000 / 0x4000 = banks 13, 14), 3
	// (set 800, mask 0x200 = bank 9) and 4 (850, or 900 past level 2,
	// mask 0x400 = bank 10)
	for (i = 3; i < 10; ++i)
		pop_slots[i].set = 0;
	pop_slots[8].set = &pop_set_pv950;
	pop_slots[8].bank = 13;
	pop_slots[9].set = &pop_set_pv980;
	pop_slots[9].bank = 14;
	pop_slots[3].set = &pop_set_pv800;
	pop_slots[3].bank = 9;
	// PRINCE.DAT's set 700 stays in slot 1 from the program's start
	// (1000:02FE), mask 8 = bank 3: the torches' flames (1000:316B draws
	// its images 1..9) and the hourglass' sand come from it
	pop_slots[1].set = &pop_set_misc;
	pop_slots[1].bank = 3;
	pop_slots[4].set = level > 2 || level < 0 ? &pop_set_pv900 : &pop_set_pv850;   // 3638's last argument
	pop_slots[4].bank = 10;
	pop_dac_bank0_ega();                        // the stars' colours (bank 0, as the BIOS left it)
	for (i = 0; i < 16; ++i) {                  // 1CC8:8572: each set's palette to its bank
		pop_dac[16 * 13 + i] = pop_set_pv950.pal[i];
		pop_dac[16 * 14 + i] = pop_set_pv980.pal[i];
		pop_dac[16 * 9 + i] = pop_set_pv800.pal[i];
		pop_dac[16 * 3 + i] = pop_set_misc.pal[i];
		pop_dac[16 * 10 + i] = pop_slots[4].set->pal[i];
	}
	// the room goes on the page (draw_room); the screen shows it when
	// the fade-in copies the page (1CC8:1A47) or, in the ending, at once
	// (1000:1730). Until then it keeps what it had.
	room_drawn = 0;
	if (level == POP_CUTSCENE_ENDING)
		draw_room();
	sand_frame[0] = (int16_t) pop_sand_streams[4];
	sand_frame[1] = (int16_t) pop_sand_streams[5];
	// attract_init 1000:322D
	Guard.frame = 0;
	Kid.frame = 0;
	sand_toggle_4eb4 = 0;
	demo_keys_5a7c = 0;
	hourglass_5b54 = 0;
	hourglass_top_4568 = -1;
	attract_ticks_3f10 = 6;
	vt = 0;
	pop_fade_sched.n = 0;
	pop_cutscene_frame_us = 0;
	pop_room_marks_clear();
	sound_pending = -1;
	drawn_room = 0;
	pop_peel_drop();
	in_cutscene_44c4 = 1;
	script = level == POP_CUTSCENE_ENDING ? script_ending : level == POP_CUTSCENE_TIMEOUT ? script_timeout
	         : level == 0 ? script_intro : level == 4 ? script_l4 : level == 8 ? script_l8 : level == 9 ? script_l9
	         : level == 12 && hourglass_level() >= 6 ? script_l12 : script_l2_l6;
	step_at = 0;
	phase = PH_WAIT_SOUND;                      // 1000:3638: the tune before the scene plays out
}

static void run_script(void)
{
	for (;;) {
		const step_t *s = &script[step_at++];

		switch (s->op) {
		case S_SOUND:
			sound_request(s->a);
			break;
		case S_HOURGLASS:
			hourglass_top_4568 = 0;             // 1000:312A
			hourglass_5b54 = (int16_t) hourglass_level();
			break;
		case S_PRINCESS:
			Char.charid = 5;                    // 1000:2C2C
			Char.x = 0x78;
			Char.y = 0xA6;
			Char.direction = -1;
			seq_start(0x5E);
			seq_step();
			break;
		case S_FACE_RIGHT:
			Char.direction = 0;
			break;
		case S_MOUSE:
			Char.charid = 0x18;                 // 1000:2B72
			Char.x = 199;
			Char.y = 0xA7;
			Char.direction = -1;
			seq_start(0x69);
			seq_step();
			break;
		case S_POS:
			Char.x = (uint8_t) s->a;
			if (s->b >= 0)
				Char.y = (uint8_t) s->b;
			break;
		case S_SEQ_STEP:
			seq_start(s->a);
			seq_step();
			break;
		case S_TO_KID:
			char_to_kid();
			break;
		case S_TO_GUARD:
			char_to_guard();
			break;
		case S_KID_SEQ:                         // 1000:2B41
			kid_to_char();
			seq_start(s->a);
			char_to_kid();
			break;
		case S_GUARD_SEQ:                       // 1000:2B28
			guard_to_char();
			seq_start(s->a);
			char_to_guard();
			break;
		case S_KID_FRAME0:
			Kid.frame = 0;
			break;
		case S_VIZIER:
			Char.charid = 6;                    // 1000:2C4F
			Char.x = 0xC6;
			Char.y = 0xA6;
			Char.direction = -1;
			seq_start(0x5F);
			seq_step();
			break;
		case S_WAIT_SOUND:
			phase = PH_WAIT_SOUND_FRAMES;
			return;
		case S_TICKS:
			attract_ticks_3f10 = s->a;
			break;
		case S_FLASH:
			flags_454e = s->a;
			flags_4f84 = s->b;
			break;
		case S_SAND:
			hourglass_5b54 = s->a;
			break;
		case S_SAND_ON:
			hourglass_top_4568 = 0;
			break;
		case S_KEYS_OFF:
			demo_keys_5a7c = 1;
			break;
		case S_VOLUME_ON:
			if (sound_flag_3188 == 0)
				sound_volume_66d5(0xF);
			break;
		case S_PRINCESS_END:
			Char.charid = 5;                    // 1000:2C00: 2C2C then
			Char.x = 0x78;
			Char.y = 0xA6;
			Char.direction = -1;
			seq_start(0x5E);
			seq_step();
			Char.x = 0x88;
			Char.y = 0xA4;
			seq_start(0x6D);
			seq_step();
			break;
		case S_PRINCE:
			Char.charid = 0;                    // 1000:2C72
			Char.x = 0xC6;
			Char.y = 0xA4;
			Char.direction = -1;
			seq_start(1);
			seq_step();
			break;
		case S_MOUSE_END:
			Char.charid = 0x18;                 // 1000:2C1D: 2B72 then
			Char.x = 199;
			Char.y = 0xA7;
			Char.direction = -1;
			seq_start(0x69);
			seq_step();
			Char.x = (uint8_t) (Char.x - 2);
			Char.y = 0xA4;
			break;
		case S_WAIT_SILENCE:
			phase = PH_WAIT_SOUND;
			return;
		case S_FADE_IN:
			draw_room();
			pop_fade_start(FADE_MASK, 1);
			phase = PH_FADE_IN;
			return;
		case S_WAIT:
			attract_countdown = s->a;
			phase = PH_WAIT;
			return;
		case S_FADE_OUT:
			pop_fade_start(FADE_MASK, 0);
			vt = next_edge(next_edge(vt, VT_RETRACE_US, 0), VT_RETRACE_US, 0);
			phase = PH_FADE_OUT;
			return;
		default:
			phase = PH_NONE;
			return;
		}
	}
}

// The first edge of a clock of `period` after `t` (the edges sit at
// `phase` + multiples of the period).
static int32_t next_edge(int32_t t, int32_t period, int32_t phase0)
{
	if (t < phase0)
		return phase0;
	return phase0 + ((t - phase0) / period + 1) * period;
}

// When the spin finds the countdown at zero: the [3F10]-th tick edge
// after the frame's start.
static int32_t frame_deadline(int32_t start)
{
	return next_edge(start, VT_TICK_US, VT_TICK_PHASE) + (attract_ticks_3f10 - 1) * VT_TICK_US;
}

static int frame(void)
{
	int32_t deadline, t;

	switch (phase) {
	case PH_WAIT_SOUND:
		// 1000:3638's wait for silence: no attract frame, no clock
		if (sound_playing() != 0)
			return 0;
		run_script();
		return phase == PH_NONE;
	case PH_FADE_IN:
	case PH_FADE_OUT:
		attract_countdown = 1;
		if (attract_frame())
			return 1;
		// the spin: the fade's steps, two retraces each, until the
		// countdown is found at zero or the fade is done
		deadline = frame_deadline(vt);
		memcpy(pop_fade_sched.dac0, pop_dac, sizeof pop_dac);
		sched_on = 1;
		t = vt;
		for (;;) {
			int done;

			t = next_edge(t, VT_RETRACE_US, 0) + VT_RETRACE_US;
			done = pop_fade_advance(phase == PH_FADE_IN);
			if (pop_fade_sched.n < POP_FADE_STEPS_MAX)
				pop_fade_sched.at_us[pop_fade_sched.n++] = t - vt;
			if (done) {
				sched_on = 0;
				vt = t;
				run_script();
				return phase == PH_NONE;
			}
			if (t >= deadline)
				break;
		}
		sched_on = 0;
		vt = t;
		return 0;
	case PH_WAIT:
		if (attract_frame())
			return 1;
		vt = frame_deadline(vt);
		if (--attract_countdown == 0) {
			run_script();
			return phase == PH_NONE;
		}
		return 0;
	case PH_WAIT_SOUND_FRAMES:
		attract_countdown = 1;
		if (attract_frame())
			return 1;
		vt = frame_deadline(vt);
		if (sound_playing() == 0) {
			run_script();
			return phase == PH_NONE;
		}
		return 0;
	default:
		return 1;
	}
}

int pop_cutscene_frame(void)
{
	int32_t start = vt;
	int r;

	pop_fade_sched.n = 0;
	r = frame();
	// the frame's length for the platform's pacing (a fade frame ends on
	// a step; the wait for silence is polled at the attract rate)
	pop_cutscene_frame_us = vt == start ? attract_ticks_3f10 * VT_TICK_US : vt - start;
	return r;
}

// 1000:3638's tail: [44C4] = 0, 157D(3).
void pop_cutscene_end(void)
{
	int i;

	in_cutscene_44c4 = 0;
	phase = PH_NONE;
	pop_fade_sched.n = 0;
	for (i = 3; i < 10; ++i)
		pop_slots[i].set = 0;
}

// pop_level_begin's hand-off (1000:4CCC): the cutscene before a level
// runs first; the platform sees pop_cutscene_pending and runs it, then
// calls pop_level_begin again.
void pop_cutscene_request(int level)
{
	pending_level = level;
}
