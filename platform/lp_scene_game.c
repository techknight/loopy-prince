// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The game (SCENE=game, from LEVEL=): the level loop 1000:5170 on the
// console. A game frame is the core's pop_level_frame(); its pace is
// the original's (notes/docs/frame.md): 5 ticks of 60 Hz, 6 while the
// kid's sword is out, counted from the frame's start, with the spin at
// the end waiting for the countdown -- here the hardware clock's 2 ms
// ticks against a deadline kept in thirds of a tick, so 5 ticks are
// exactly 41 2/3 of them.
//

#include <string.h>

#include "loopy.h"

#include "lp_platform.h"
#include "lp_clock.h"
#include "lp_input.h"
#include "lp_video.h"
#include "lp_scene.h"

#include "pop_game.h"
#include "pop_kid.h"
#include "pop_char.h"
#include "pop_vars.h"
#include "pop_room.h"
#include "pop_draw.h"
#include "pop_render.h"
#include "pop_cutscene.h"
#include "pop_title.h"

// One 60 Hz tick = 19886 / 1193181.67 s = 16.66667 ms = 8 1/3 of the
// clock's 2 ms ticks; in thirds: 25 per tick. (The fine counter would
// place a frame within a microsecond, but LoopyMSE cannot emulate the
// 16-bit TCNT read it needs, lp_clock.c; the 2 ms tick keeps the
// long-run rate exact and lands each frame within 2 ms.)
#define TICK_THIRDS   25u

static uint32_t deadline3;              // the frame's end, in thirds of a clock tick

static void Deadline(int ticks)
{
	deadline3 = LP_ClockTicks() * 3u + (uint32_t) ticks * TICK_THIRDS;
}

// The spin: `while ([34C8] != 0)`.
static void Spin(void)
{
	while ((int32_t) (LP_ClockTicks() * 3u - deadline3) < 0)
		;
}

static void Palette(void)
{
	int i;

	for (i = 0; i < 256; ++i)
		LP_PalSet((unsigned) i, pop_dac[i]);
	// The flash (1000:326B): DAC entry 0 takes the colour for the frame.
	if (flash_colour != 0)
		LP_PalSet(0, pop_dac[flash_colour & 0xFF]);
}

// The frame's picture is already in the framebuffer (the core draws
// into it as the original draws into its page, pop_render.c, and every
// changed rectangle went through LP_FbTouch); publish it.
static void Show(void)
{
	Palette();
	LP_Present();
}

void LP_SceneGameShow(void)
{
	Show();
}

// pop_level_begin with the cutscene before the level, when there is one:
// each attract-loop frame is [3F10] ticks (six), shown as it is drawn.
static void RunCutscene(int level)
{
	int done;

	pop_cutscene_begin(level);
	do {
		Deadline(attract_ticks_3f10);
		done = pop_cutscene_frame();
		Show();
		Spin();
	} while (!done);
	pop_cutscene_end();
	pop_level_begin(level);
}

// The title 1000:19B8 (pop_title.h): its waits are [34C6] ticks spun
// out with the key read (wait_ticks_or_key), its fades 2 ticks a step,
// its intro the cutscene driver with the scene 2F3C. Any button starts
// the game (1000:1650 -> 05A1). Returns 1 for the game, 0 for the demo.
static int KeyPressed(void)
{
	return (LP_PadEdges() & ~GAMEPAD_BTN_DETECT) != 0;
}

static int RunTitle(void)
{
	int ticks;

	pop_canvas_touch = LP_FbTouch;
	pop_title_begin();
	(void) LP_PadEdges();
	for (;;) {
		int what = pop_title_step(&ticks);

		if (what == POP_TITLE_DEMO)
			return 0;
		if (what == POP_TITLE_CUTSCENE) {
			int done;

			pop_cutscene_begin(0);
			do {
				Deadline(attract_ticks_3f10);
				done = pop_cutscene_frame();
				Show();
				Spin();
			} while (!done);
			pop_cutscene_end();
			if (pop_cutscene_by_key)
				return 1;
			continue;
		}
		Show();
		if (what == POP_TITLE_WAIT_SOUND) {
			while (sound_playing()) {
				Deadline(1);
				if (KeyPressed())
					return 1;
				Spin();
			}
			continue;
		}
		// POP_TITLE_WAIT / POP_TITLE_FADE
		for (;;) {
			Deadline(ticks);
			if (KeyPressed())
				return 1;
			Spin();
			if (what == POP_TITLE_WAIT)
				break;
			if (pop_title_fade())
				break;
			Show();
		}
	}
}

// 1000:0417 with [44B2] = 0: the title until a key, then the demo
// (1000:4C70(0)) whose end (1000:09D0) is the title again; a key
// during the demo (1000:7E25) starts the game. Leaves start_level_arg
// at the level to start.
static void TitleAndDemo(void)
{
	while (RunTitle() == 0) {
		int e;

		start_level_arg = 0;
		pop_game_new(0);
		Show();
		Deadline(5);
		Spin();
		for (;;) {
			Deadline(Kid.sword == 2 ? 6 : 5);
			pop_level_frame();
			e = pop_level_exit();
			if (e != 0 || level_restart_0417) {
				// 1000:09D0's room 0x18, a death's message: the title
				level_restart_0417 = 0;
				sound_stop_all();
				break;
			}
			Show();
			Spin();
		}
		if (start_level_arg != 0)
			return;
	}
	sound_stop_all();
	start_level_arg = 1;
}

static void LevelBegin(int level)
{
	pop_level_begin(level);
	if (pop_cutscene_pending())
		RunCutscene(level);
}

int LP_SceneGame(void)
{
	int level = LP_LEVEL;

	pop_canvas_touch = LP_FbTouch;
	start_level_arg = level;
	if (level == 0) {
		TitleAndDemo();
		level = start_level_arg;
	}
	pop_game_new(level);
	if (pop_cutscene_pending())
		RunCutscene(level);
	Show();
	Deadline(5);                                // 1000:4F9E's wait
	Spin();
	for (;;) {
		int e;

		// 1000:5176: the countdown first, then the frame's work
		Deadline(Kid.sword == 2 ? 6 : 5);
		pop_level_frame();
		e = pop_level_exit();
		if (e == 1 || level_restart_0417) {
			// 1000:0417: the level again (a death, Ctrl-A) when
			// start_level_arg is set, else the title and its demo
			level_restart_0417 = 0;
			if (start_level_arg == 0) {
				sound_stop_all();
				TitleAndDemo();
				pop_game_new(start_level_arg);
				if (pop_cutscene_pending())
					RunCutscene(start_level_arg);
			} else {
				start_level_arg = current_level;
				LevelBegin(current_level);
			}
			Show();
			Deadline(5);
			Spin();
			continue;
		}
		if (e == 2) {
			LevelBegin(next_level);
			Show();
			Deadline(5);
			Spin();
			continue;
		}
		Show();
		Spin();
	}
}
