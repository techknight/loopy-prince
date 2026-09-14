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

int LP_SceneGame(void)
{
	int level = LP_LEVEL;

	pop_canvas_touch = LP_FbTouch;
	start_level_arg = level;
	pop_game_new(level);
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
			// the level again (a death, Ctrl-A; the title is M5's)
			level_restart_0417 = 0;
			start_level_arg = current_level;
			pop_level_begin(current_level);
			Show();
			Deadline(5);
			Spin();
			continue;
		}
		if (e == 2) {
			pop_level_begin(next_level);
			Show();
			Deadline(5);
			Spin();
			continue;
		}
		Show();
		Spin();
	}
}
