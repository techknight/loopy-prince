// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The core's input hook on the console: the frame's controls from the
// pad, as the keyboard reader 1000:16C3 sets them (notes/docs/input.md,
// DIFFERENCES.md "Controls"): the d-pad is the arrows (Up wins over
// Down, Left over Right, as the key table's order), A and B are Shift.
// The Ctrl-letter commands live in the pause overlay (lp_scene_game.c),
// not here.
//

#include "loopy.h"

#include "lp_input.h"
#include "lp_scene.h"
#include "pop_kid.h"
#include "pop_char.h"
#include "pop_vars.h"
#include "pop_text.h"
#include "pop_cutscene.h"
#include "pop_save.h"
#include "lp_save.h"

#ifdef LP_AUTOPILOT
// AUTOPILOT=1 (a test build): the controls come from the replay script
// (tools/autopilot_gen.py), game frame lp_autopilot_frame reading the
// keys of that frame, as pophost trace feeds them (host/trace.c).
#include "lp_autopilot.h"

int lp_autopilot_frame;                 // set by the scene; 0: the script is over
static int ap_next;

static void AutopilotRead(void)
{
	next_room_request = 0;
	control_shift = 0;
	control_y = 0;
	control_x = 0;
	while (ap_next < LP_AUTOPILOT_KEYS && lp_autopilot_keys[ap_next].frame < lp_autopilot_frame)
		++ap_next;
	if (lp_autopilot_frame > 0 && ap_next < LP_AUTOPILOT_KEYS
	    && lp_autopilot_keys[ap_next].frame == lp_autopilot_frame) {
		control_x = lp_autopilot_keys[ap_next].x;
		control_y = lp_autopilot_keys[ap_next].y;
		control_shift = lp_autopilot_keys[ap_next].shift;
	}
	hotkeys_05a1(0);
	pause_507a = 0;
}
#endif

#ifdef LP_FULLRUN
// FULLRUN=1 (a test build): the whole game from the title, every level's
// keys from the script (tools/fullrun_gen.py), level lp_fullrun_level's
// game frame lp_autopilot_frame reading its keys; the title is left by a
// press twelve seconds in (pop_cutscene_key, below).
#include "lp_fullrun.h"
#include "lp_clock.h"

int lp_autopilot_frame = -1;            // the level's game frame; < 1: no script
int lp_fullrun_level;                   // 0: the title; > LP_FULLRUN_LEVELS: over
static int fr_next;
static int fr_level_seen;

static void FullrunRead(void)
{
	int end;

	next_room_request = 0;
	control_shift = 0;
	control_y = 0;
	control_x = 0;
	if (lp_fullrun_level < 1 || lp_fullrun_level > LP_FULLRUN_LEVELS)
		return;
	if (fr_level_seen != lp_fullrun_level) {
		fr_level_seen = lp_fullrun_level;
		fr_next = lp_fullrun_first[lp_fullrun_level];
	}
	end = lp_fullrun_first[lp_fullrun_level + 1];
	while (fr_next < end && lp_fullrun_keys[fr_next].frame < lp_autopilot_frame)
		++fr_next;
	if (fr_next < end && lp_fullrun_keys[fr_next].frame == lp_autopilot_frame) {
		control_x = lp_fullrun_keys[fr_next].x;
		control_y = lp_fullrun_keys[fr_next].y;
		control_shift = lp_fullrun_keys[fr_next].shift;
	}
	hotkeys_05a1(0);
	pause_507a = 0;
}

// The title is left by a press twelve seconds after it first asks.
static int FullrunTitlePress(void)
{
	static uint32_t t0;

	if (lp_fullrun_level != 0)
		return 0;
	if (t0 == 0)
		t0 = LP_ClockTicks() | 1;
	return LP_ClockTicks() - t0 >= 12 * 60;
}
#endif

// 1000:1650's pause, the port's way (DIFFERENCES.md "Controls", "Save
// file"): the original holds the frame with "GAME PAUSED" in the text line
// until a key, and saves (Ctrl-G) or loads (Ctrl-L, at the title) from the
// keyboard. Here the pause is where the game is saved and loaded, and the
// text line says how: C saves (any level), D loads the saved game (its
// level shown), each after a second press of the same button confirms
// it; R restarts the level (Ctrl-A); any other button resumes. The line is
// cleared with its timers on the way out, as the original's C781(1).
int lp_load_requested;

static uint16_t PausePress(void)
{
	uint16_t e;

	while ((e = LP_PadEdges() & ~GAMEPAD_BTN_DETECT) == 0)
		;                                   // the tick's sampler fills the edges
	return e;
}

static void PauseText(const char *fmt, int n)
{
	text_msg = 0xB78;                       // "GAME PAUSED"'s place: a message is up
	pop_text_message_port(fmt, n);
	LP_SceneGameShow();
}

static void PauseScreen(void)
{
	int saved = pop_saved_level();

	for (;;) {
		uint16_t e;

		if (saved)
			PauseText("PAUSED  C:SAVE  D:LOAD LEVEL %d", saved);
		else
			PauseText("PAUSED  C:SAVE", 0);
		e = PausePress();
		if (e & GAMEPAD_BTN_C) {
			if (saved)
				PauseText("SAVE OVER LEVEL %d? C:YES", saved);
			else
				PauseText("SAVE LEVEL %d? C:YES", current_level);
			if (PausePress() & GAMEPAD_BTN_C) {
				text_show_c781(1);
				hotkeys_05a1(7);            // Ctrl-G: "GAME SAVED"
				return;
			}
			continue;
		}
		if (e & GAMEPAD_BTN_D) {
			if (!saved)
				continue;
			PauseText("LOAD LEVEL %d? D:YES", saved);
			if (PausePress() & GAMEPAD_BTN_D) {
				text_show_c781(1);
				// 1000:05A1's Ctrl-L, then 0417 with [44B2] the saved
				// level: the new game from there (lp_scene_game.c)
				if (load_game()) {
					sound_stop_all();
					lp_load_requested = 1;
					level_restart_0417 = 1;
				}
				return;
			}
			continue;
		}
		text_show_c781(1);
		if (e & GAMEPAD_BTN_RTRIG)
			hotkeys_05a1(1);                // Ctrl-A: restart the level
		return;
	}
}

// 1000:1650: the request flags and the three controls are cleared,
// then read.
void input_read(void)
{
	uint16_t held = LP_PadHeld();

#ifdef LP_AUTOPILOT
	if (lp_autopilot_frame > 0) {
		AutopilotRead();
		return;
	}
#endif
#ifdef LP_FULLRUN
	if (lp_fullrun_level != 0) {
		FullrunRead();
		return;
	}
#endif
	next_room_request = 0;
	control_shift = 0;
	control_y = 0;
	control_x = 0;
	// 1000:16C3: the vertical control: Up (or Home / PgUp) gives -1,
	// else KP5 / Down give +1.
	if (held & GAMEPAD_BTN_UP)
		control_y = -1;
	else if (held & GAMEPAD_BTN_DOWN)
		control_y = 1;
	if (held & GAMEPAD_BTN_LEFT)
		control_x = -1;
	else if (held & GAMEPAD_BTN_RIGHT)
		control_x = 1;
	// The button: -(number of Shift keys held) in the original; one or
	// two held only ever test as nonzero, so A and B both count once.
	if (held & (GAMEPAD_BTN_A | GAMEPAD_BTN_B))
		control_shift = -1;
	// The key read (1CC8:0E31) gives one code per press: Start is Esc,
	// C is Space, D is Ctrl-S (DIFFERENCES.md "Controls").
	{
		uint16_t edges = LP_PadEdges();
		int code = 0;

		if (edges & GAMEPAD_BTN_START)
			code = 0x1B;
		else if (edges & GAMEPAD_BTN_C)
			code = 0x20;
		else if (edges & GAMEPAD_BTN_D)
			code = 0x13;
		hotkeys_05a1(code);
	}
	// (the cutscenes read the pad through pop_cutscene_key, below)
	if (pause_507a != 0) {
		pause_507a = 0;
		PauseScreen();
	}
}

// attract_loop 1000:2944's key test (1000:1650 returns nonzero for any
// key or Shift): any button press ends a cutscene. In the attract
// ([44B2] = 0: the title's intro scene, the time-out scene) 1650's call
// of 05A1 takes the key as the title does (hotkeys_05a1, KeyPressed in
// lp_scene_game.c): it sets [44B2] = 1, the game from level 1. (Ctrl-L,
// the load, is the pause screen's on the pad, above.)
int pop_cutscene_key(void)
{
	uint16_t e;

#ifdef LP_FULLRUN
	(void) LP_PadEdges();
	return FullrunTitlePress();
#endif
	// the detect bit rises with the pad itself: not a press
	e = LP_PadEdges() & ~GAMEPAD_BTN_DETECT;
	if (e == 0)
		return 0;
	if (start_level_arg == 0)
		start_level_arg = 1;
	return 1;
}

// 1000:7E25's key read during the attract demo: any button starts the
// game. (Ctrl-L, the load, is the pause screen's on the pad, above.)
int pop_demo_key(void)
{
	uint16_t e = LP_PadEdges() & ~GAMEPAD_BTN_DETECT;

#ifdef LP_FULLRUN
	return FullrunTitlePress();
#endif
	return e != 0;
}

// The cart's SRAM: the save game's block at 0, the hall of fame's at 0x40.
int pop_storage_read(int what, void *dst, int len)
{
	return LP_SaveRead(what ? 0x40u : 0u, dst, (uint16_t) len);
}

void pop_storage_write(int what, const void *src, int len)
{
	LP_SaveWrite(what ? 0x40u : 0u, src, (uint16_t) len);
}
