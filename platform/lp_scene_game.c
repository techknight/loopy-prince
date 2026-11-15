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
#include "lp_proflog.h"

#include "pop_game.h"
#include "pop_kid.h"
#include "pop_char.h"
#include "pop_vars.h"
#include "pop_room.h"
#include "pop_draw.h"
#include "pop_render.h"
#include "pop_cutscene.h"
#include "pop_title.h"
#include "pop_save.h"

// One 60 Hz tick = 19886 / 1193181.67 s = 16.66667 ms = 8 1/3 of the
// clock's 2 ms ticks; in thirds: 25 per tick. (The fine counter would
// place a frame within a microsecond, but LoopyMSE cannot emulate the
// 16-bit TCNT read it needs, lp_clock.c; the 2 ms tick lands each frame
// within 2 ms, and Deadline keeps the waits on the 60 Hz grid, so the
// long-run rate is exact.)
#define TICK_THIRDS   25u

static uint32_t deadline3;              // the frame's end, in thirds of a clock tick
static uint32_t start3;                 // its start

// The countdown is set when the frame starts and the timer's 60 Hz
// interrupt takes it down: the wait ends on the n-th tick after the
// start, on the ticks' grid. Counted from the 2 ms tick the spin left on
// instead, every frame would run up to 2 ms long (5 ticks: 84 ms, not
// 83 1/3) and the game would fall behind the music -- level 1's exit
// tune ended a frame early by the game's count over its 156 frames.
static void Deadline(int ticks)
{
	uint32_t now3 = LP_ClockTicks() * 3u;

	start3 = now3 - now3 % TICK_THIRDS;
	deadline3 = start3 + (uint32_t) ticks * TICK_THIRDS;
	LP_ProfFrameStart();
}

// PROFLOG=1 (lp_proflog.c): the frame's end, in segment `kind`, with the
// room it showed.
#define PROF_LOG(kind, room) LP_ProfFrameEnd((kind), (room), deadline3, deadline3 - start3)

// PROFILE=1: the work of each frame (from its deadline's setting to the
// picture's publication) against its budget, on the debug serial every
// 120 frames: the count, the average and the worst in tenths of a
// millisecond, and how many frames ran past their ticks.
#ifdef LP_PROFILE
#include <stdio.h>

static uint32_t prof_n, prof_sum3, prof_max3, prof_late, prof_budget3;

static void Profile(void)
{
	uint32_t work3 = LP_ClockTicks() * 3u - start3;

	++prof_n;
	prof_sum3 += work3;
	if (work3 > prof_max3)
		prof_max3 = work3;
	if (work3 > deadline3 - start3) {
		++prof_late;
		printf("late %lu: %lu.%lu ms room %d kid frame %d x %d\n", (unsigned long) prof_n,
		       (unsigned long) (work3 * 20 / 3 / 10), (unsigned long) (work3 * 20 / 3 % 10),
		       drawn_room, Kid.frame, Kid.x);
	}
	prof_budget3 = deadline3 - start3;
	if (prof_n % 120 == 0) {
		// thirds of a 2 ms tick -> tenths of a ms: * 20 / 3
		printf("prof %lu frames: avg %lu.%lu ms, max %lu.%lu ms, budget %lu.%lu ms, late %lu\n",
		       (unsigned long) prof_n,
		       (unsigned long) (prof_sum3 * 20 / 3 / prof_n / 10), (unsigned long) (prof_sum3 * 20 / 3 / prof_n % 10),
		       (unsigned long) (prof_max3 * 20 / 3 / 10), (unsigned long) (prof_max3 * 20 / 3 % 10),
		       (unsigned long) (prof_budget3 * 20 / 3 / 10), (unsigned long) (prof_budget3 * 20 / 3 % 10),
		       (unsigned long) prof_late);
		prof_max3 = 0;
	}
}
#else
#define Profile() ((void) 0)
#endif

// The spin: `while ([34C8] != 0)`.
static void Spin(void)
{
	while ((int32_t) (LP_ClockTicks() * 3u - deadline3) < 0)
		;
}

static void PaletteFrom(const uint16_t *dac)
{
	int i;

	for (i = 0; i < 256; ++i)
		LP_PalSet((unsigned) i, dac[i]);
	// The flash (1000:326B): DAC entry 0 takes the colour for the frame.
	if (flash_colour != 0)
		LP_PalSet(0, dac[flash_colour & 0xFF]);
}

// The frame's picture is already in the framebuffer (the core draws
// into it as the original draws into its page, pop_render.c, and every
// changed rectangle went through LP_FbTouch); publish it.
static void Show(void)
{
	// a cutscene frame with fade steps is drawn with the DAC as it was
	// (pop_fade_sched.dac0); RunScene shows the steps at their times
	PaletteFrom(pop_fade_sched.n ? pop_fade_sched.dac0 : pop_dac);
	LP_Present();
}

// Microseconds -> thirds of a 2 ms clock tick.
#define US_THIRDS(us) ((uint32_t) (us) * 3u / 2000u)

void LP_SceneGameShow(void)
{
	Show();
}

// A cutscene (pop_cutscene.h): each attract-loop frame is [3F10] ticks
// (six), shown as it is drawn.
static void RunScene(int which)
{
	int done;

	pop_cutscene_begin(which);
	do {
		int k = 0;

		Deadline(attract_ticks_3f10);
		done = pop_cutscene_frame();
		LP_ProfFrameCore();
		// the frame's length as the core reckons it (a fade frame ends
		// on one of its steps, pop_cutscene.c)
		deadline3 = start3 + US_THIRDS(pop_cutscene_frame_us);
		Show();
		Profile();
		PROF_LOG(LP_PROF_SCENE(which), -1);
		// the spin, with the fade's steps published at their times
		for (;;) {
			uint32_t now3 = LP_ClockTicks() * 3u;

			if (k < pop_fade_sched.n &&
			    (int32_t) (now3 - (start3 + US_THIRDS(pop_fade_sched.at_us[k]))) >= 0) {
				PaletteFrom(pop_fade_sched.dac[k++]);
				LP_Present();
				continue;
			}
			if ((int32_t) (now3 - deadline3) >= 0)
				break;
		}
		while (k < pop_fade_sched.n) {
			PaletteFrom(pop_fade_sched.dac[k++]);
			LP_Present();
		}
	} while (!done);
	pop_cutscene_end();
}

// pop_level_begin, timed for PROFLOG=1.
static void LevelLoad(int level)
{
#ifdef LP_PROFLOG
	uint32_t t = LP_ClockTicks();

	pop_level_begin(level);
	LP_ProfLoad(level, t);
#else
	pop_level_begin(level);
#endif
}

// pop_level_begin with the cutscene before the level, when there is one.
static void RunCutscene(int level)
{
	RunScene(level);
	LevelLoad(level);
}

// The hall of fame's name entry (1CC8:0538 reads the keyboard: up to
// 0x18 printable characters, Backspace, Enter; the cursor blinks every
// 6 ticks). The pad: Up / Down pick the letter under the cursor, Right
// or A takes it and moves on, Left or B takes one back, Start ends. A
// letter is taken only while the name still fits the entry box
// (pop_ending_name_fits); a letter under the cursor that would not fit is
// not shown.
static const char name_chars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ .-'0123456789";

static void EnterName(void)
{
	char name[POP_HOF_NAME];
	int n = 0, pick = 0, blink = 0, on = 1, fits;

	name[0] = 0;
	(void) LP_PadEdges();
	LP_ProfMark(LP_PROF_MARK_NAME, 0);
	for (;;) {
		uint16_t e;
		char cur[POP_HOF_NAME + 1];
		int i;

		Deadline(1);
		e = LP_PadEdges() & ~GAMEPAD_BTN_DETECT;
		if (e & GAMEPAD_BTN_START)
			break;
		if (e & GAMEPAD_BTN_UP)
			pick = pick == 0 ? (int) sizeof name_chars - 2 : pick - 1;
		if (e & GAMEPAD_BTN_DOWN)
			pick = pick == (int) sizeof name_chars - 2 ? 0 : pick + 1;
		for (i = 0; i < n; ++i)
			cur[i] = name[i];
		cur[i] = name_chars[pick];              // the letter under the cursor
		cur[i + 1] = 0;
		fits = n < 0x18 && pop_ending_name_fits(cur);
		if ((e & (GAMEPAD_BTN_RIGHT | GAMEPAD_BTN_A)) && fits) {
			name[n++] = name_chars[pick];
			name[n] = 0;
		}
		if ((e & (GAMEPAD_BTN_LEFT | GAMEPAD_BTN_B)) && n > 0)
			name[--n] = 0;
		if (++blink == 6) {
			blink = 0;
			on = !on;
		}
		for (i = 0; i < n; ++i)
			cur[i] = name[i];
		cur[i] = name_chars[pick];
		cur[i + 1] = 0;
		if (!(n < 0x18 && pop_ending_name_fits(cur)))
			cur[i] = 0;                         // full for this letter: none shown
		pop_ending_name_draw(cur, on);
		Show();
		Spin();
	}
	pop_ending_name_done(name);
}

// The step machines of pop_title.h: the title and the ending. Returns
// 1 when a key started the game (the title), 0 when the steps ran out.
static int KeyPressed(void);

static int RunSteps(int (*stepper)(int *), int keys_start)
{
	int ticks;

	for (;;) {
		int what = stepper(&ticks);

		if (what == POP_TITLE_DEMO || what == POP_TITLE_OVER)
			return 0;
		if (what == POP_TITLE_CUTSCENE) {
			RunScene(0);
			if (pop_cutscene_by_key)
				return 1;
			continue;
		}
		if (what == POP_TITLE_ENTER_NAME) {
			EnterName();
			continue;
		}
		Show();
		if (what == POP_TITLE_WAIT_SOUND || what == POP_TITLE_WAIT_SOUND_OR_KEY) {
			while (sound_playing()) {
				Deadline(1);
				if (KeyPressed()) {
					if (keys_start)
						return 1;
					if (what == POP_TITLE_WAIT_SOUND_OR_KEY)
						break;
				}
				Spin();
			}
			continue;
		}
		// POP_TITLE_WAIT / POP_TITLE_FADE
		for (;;) {
			Deadline(ticks);
			if (keys_start && KeyPressed())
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

// The title 1000:19B8 (pop_title.h): its waits are [34C6] ticks spun
// out with the key read (wait_ticks_or_key), its fades 2 ticks a step,
// its intro the cutscene driver with the scene 2F3C. Any button starts
// the game (1000:1650 -> 05A1; Ctrl-L, the load, is the pause screen's
// on the pad, lp_game_input.c). Returns 1 for the game, 0 for the demo;
// start_level_arg says which level.
static int KeyPressed(void)
{
	int k = pop_demo_key();

	if (k != 0)
		start_level_arg = 1;
	return k != 0;
}

static int RunTitle(void)
{
	pop_canvas_touch = LP_FbTouch;
	pop_title_begin();
	(void) LP_PadEdges();
	return RunSteps(pop_title_step, 1);
}

// 1000:333A after its scene: the ending's pages and the hall of fame.
static void RunEnding(void)
{
	RunScene(POP_CUTSCENE_ENDING);
	pop_ending_begin();
	(void) LP_PadEdges();
	RunSteps(pop_ending_step, 0);
	sound_stop_all();
}

// 1000:0417's every call but the program's first ([266] is 1 only then)
// runs 1000:20BD, which frees the level's sets and makes [10B0] -1, so the
// next 4C70 loads the level's sets and palettes afresh (4CCC loads them
// only for a level other than [10B0]): the demo after a title loads level
// 0 again, whose palettes the title and the scene have overwritten. A
// death's restart stays inside 4CCC and keeps them.
static void Restart0417(void)
{
	current_level = -1;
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
		Restart0417();                          // the title's 0417, then 19B8's 4C70(0)
		pop_game_new(0);
		Show();
		Deadline(5);
		Spin();
		for (;;) {
			Deadline(Kid.sword == 2 ? 6 : 5);
			pop_level_frame();
			LP_ProfFrameCore();
			e = pop_level_exit();
			if (e != 0 || level_restart_0417) {
				// 1000:09D0's room 0x18, a death's message: the title
				level_restart_0417 = 0;
				sound_stop_all();
				break;
			}
			Show();
			Profile();
			PROF_LOG(LP_PROF_TITLE, drawn_room);
			Spin();
		}
		if (start_level_arg != 0)
			return;
	}
	sound_stop_all();
}

// 1000:0417 with [44B2] = 0 from the game: the time-out scene when the
// hourglass ran out (1000:35FF), then the title and the demo, then the
// game at start_level_arg.
static void BackToTitle(void)
{
	sound_stop_all();
	if (game_over_35ff) {
		game_over_35ff = 0;
		current_level = -1;                     // 1000:20BD
		RunScene(POP_CUTSCENE_TIMEOUT);
	}
	TitleAndDemo();
	Restart0417();                              // a key's 05A1 -> 0417, then 4C70([44B2])
	pop_game_new(start_level_arg);
	if (pop_cutscene_pending())
		RunCutscene(start_level_arg);
}

#ifdef LP_FULLRUN
// FULLRUN=1: the whole game from the title (lp_game_input.c plays the keys).
// Each level's start leaves 0x1E7E and the level on the trace register;
// where the seed its first frame starts with is not the original's in the
// same run (level 1 always: the console seeds from its clock), 0xBAD5 and
// the port's seed follow and the original's is taken, so the rest of the
// run draws what the original drew. Each game frame leaves ApEmit's record;
// the run's end (the ending starting) leaves 0xE417.
#include "lp_fullrun.h"

extern int lp_autopilot_frame;
extern int lp_fullrun_level;

static void FrStart(int level)
{
	LP_TRACE_RAW(0x1E7E);
	LP_TRACE_RAW(level);
	if (level >= 1 && level <= LP_FULLRUN_LEVELS && rng_seed != lp_fullrun_seed[level]) {
		LP_TRACE_RAW(0xBAD5);
		LP_TRACE_RAW(rng_seed >> 16);
		LP_TRACE_RAW(rng_seed & 0xFFFF);
		rng_seeded = 1;
		rng_seed = lp_fullrun_seed[level];
	}
	lp_fullrun_level = level;
	lp_autopilot_frame = 0;
}
#define LP_AP_EMIT 1
#endif

#ifdef LP_AUTOPILOT
#define LP_AP_EMIT 1
#endif

#ifdef LP_AUTOPILOT
// AUTOPILOT=1: the level starts as pophost trace starts it (host/trace.c
// Trace: "prince improved", no cutscene, the start's draws counted and the
// seed stepped back so the first frame starts from the script's seed), and
// each game frame leaves a record on the trace register (LoopyMSE logs
// every write to it): 0xFEED, the frame, the kid's and the guard's
// records' bytes 0..13 in pairs, the two hit points, the seed's halves
// and the drawn room. tools/autopilot_compare.py reads them back.
#include "lp_autopilot.h"

extern int lp_autopilot_frame;

static void ApStart(int level)
{
	uint32_t d0, n, s = LP_AUTOPILOT_SEED;

	rng_seeded = 1;
	cheats = 1;
	pop_cutscene_skip = 1;
	d0 = rng_draws;
	pop_game_new(level);
	for (n = rng_draws - d0; n > 0; --n)
		s = (s - 2531011u) * 3115528533u;       // the inverse of 214013 modulo 2^32
	rng_seed = s;
	pop_game_new(level);
	if (rng_seed != LP_AUTOPILOT_SEED)
		LP_TRACE_RAW(0xBAD5);
}
#endif

#ifdef LP_AP_EMIT
// Each word of a frame's record goes to the trace register and, in a
// PROFLOG=1 build, into the log's hash of the level's frames, which says
// whether a console played the same game as LoopyMSE (tools/proflog.py
// --vs).
static void ApOut(unsigned v)
{
	LP_TRACE_RAW(v);
	LP_ProfHash((uint16_t) v);
}

static void ApWords(const uint8_t *p)
{
	int i;

	for (i = 0; i < 14; i += 2)
		ApOut((unsigned) ((p[i] << 8) | p[i + 1]));
}

static void ApEmit(int frame)
{
	ApOut(0xFEED);
	ApOut((unsigned) frame);
	ApWords((const uint8_t *) &Kid);
	ApWords((const uint8_t *) &Guard);
	ApOut((unsigned) kid_hp);
	ApOut((unsigned) guard_hp);
	ApOut(rng_seed >> 16);
	ApOut(rng_seed & 0xFFFF);
	ApOut((unsigned) drawn_room);
}
#endif

static void LevelBegin(int level)
{
	LevelLoad(level);
	if (pop_cutscene_pending())
		RunCutscene(level);
}

int LP_SceneGame(void)
{
	int level = LP_LEVEL;

	pop_canvas_touch = LP_FbTouch;
	pop_hof_load();                             // 1000:38DB at the start
	start_level_arg = level;
	if (level == 0) {
		game_over_35ff = 0;
		BackToTitle();
#ifdef LP_FULLRUN
		FrStart(start_level_arg);
#endif
	} else {
#ifdef LP_AUTOPILOT
		ApStart(level);
		lp_autopilot_frame = 0;
#else
		pop_game_new(level);
#endif
		if (pop_cutscene_pending())
			RunCutscene(level);
	}
	Show();
	Deadline(5);                                // 1000:4F9E's wait
	Spin();
	for (;;) {
		int e;

		// 1000:5176: the countdown first, then the frame's work
		Deadline(Kid.sword == 2 ? 6 : 5);
#if defined(LP_AUTOPILOT) || defined(LP_FULLRUN)
		if (lp_autopilot_frame >= 0)
			++lp_autopilot_frame;
#endif
		pop_level_frame();
		LP_ProfFrameCore();
		e = pop_level_exit();
#ifdef LP_FULLRUN
		if (lp_autopilot_frame > 0 && e == 0)
			ApEmit(lp_autopilot_frame);
		if (lp_autopilot_frame > 0 && e == 1) {
			LP_TRACE_RAW(0xDEAD);               // a restart: the script is lost from here
			LP_ProfMark(LP_PROF_MARK_DEATH, current_level);
		}
#endif
#ifdef LP_AUTOPILOT
		if (lp_autopilot_frame > 0) {
			if (e == 1) {
				// pophost: the reload's sample, then one more for the
				// opening wait
				pop_level_begin(current_level);
				ApEmit(lp_autopilot_frame);
				++lp_autopilot_frame;
				ApEmit(lp_autopilot_frame);
				Show();
				Spin();
				continue;
			}
			if (e != 2)
				ApEmit(lp_autopilot_frame);     // (an exit's after the next level's start, below)
		}
#endif
		if (pop_cutscene_pending_level() == POP_CUTSCENE_ENDING) {
			// 1000:333A from room 5 of level 14: the ending, then the
			// title ([44B2] = 0, 0417)
#ifdef LP_FULLRUN
			// the whole game is over: the ending follows (and the hall of
			// fame's name entry, which waits for the pad)
			LP_TRACE_RAW(0xE417);
			LP_ProfMark(LP_PROF_MARK_END, 0);
			lp_fullrun_level = LP_FULLRUN_LEVELS + 1;
			lp_autopilot_frame = -1;
#endif
			RunEnding();
			start_level_arg = 0;
			level_restart_0417 = 1;
			e = 0;
		}
		if (e == 1 || level_restart_0417) {
			// 1000:0417: the level again (a death, Ctrl-A) when
			// start_level_arg is set, else the title and its demo
			level_restart_0417 = 0;
			if (lp_load_requested) {
				// the pause screen loaded the saved game: 0417 with
				// [44B2] its level, the new game there (1000:4C70
				// keeps the loaded time, [44AE])
				lp_load_requested = 0;
				Restart0417();
				pop_game_new(start_level_arg);
				if (pop_cutscene_pending())
					RunCutscene(start_level_arg);
			} else if (start_level_arg == 0) {
				BackToTitle();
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
#ifdef LP_FULLRUN
			if (lp_autopilot_frame > 0)
				ApEmit(lp_autopilot_frame);     // shows the next level loaded, as pophost's exit row
			FrStart(current_level);
#endif
#ifdef LP_AUTOPILOT
			if (lp_autopilot_frame > 0) {
				// the frame's record shows the next level loaded, as
				// the recordings' and pophost's do
				ApEmit(lp_autopilot_frame);
				LP_TRACE_RAW(0xE417);           // the script is over
				lp_autopilot_frame = -1;
			}
#endif
			Show();
			Deadline(5);
			Spin();
			continue;
		}
		Show();
		Profile();
		PROF_LOG(current_level, drawn_room);
		Spin();
	}
}
