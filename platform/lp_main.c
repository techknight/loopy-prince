// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Entry point and the platform boundary.
//
// The hardware-free core (src/) will run the game; this file brings the
// backend up and runs the scene the build asked for: SCENE=gallery pages
// through the composed rooms (M1); without a SCENE the bring-up screen
// runs (M0): a palette ramp across the top of the frame proves BM0 and
// the palette path, a row of boxes shows the pad's buttons, and Start
// plays a note through the sound driver -- which proves the SCI1
// transmitter, the ITU1 tick and the vector table in one go.
//

#include <string.h>

#include "loopy.h"

#include "lp_platform.h"
#include "lp_clock.h"
#include "lp_input.h"
#include "lp_video.h"
#include "lp_sfx.h"
#include "lp_scene.h"
#include "lp_splash.h"
#include "lp_proflog.h"

#include "lps.h"

#include "pop_buildcfg.h"

int LP_SoundUp(void);

// Palette: 0 black; 1..15 a grey ramp for the top band; 16.. a few solid
// colours for the boxes.
#define C_DARK   16
#define C_HELD   17
#define C_FRAME  18

static void FbBox(int x, int y, int w, int h, uint8_t c)
{
	uint8_t *fb = LP_Fb();
	int r;

	if (x < 0) { w += x; x = 0; }
	if (y < 0) { h += y; y = 0; }
	if (x + w > LP_FB_W) w = LP_FB_W - x;
	if (y + h > LP_FB_H) h = LP_FB_H - y;
	if (w <= 0 || h <= 0)
		return;
	for (r = 0; r < h; ++r)
		memset(fb + (y + r) * LP_FB_W + x, c, (size_t) w);
	LP_FbTouch(x, y, w, h);
}

static void FbFrame(int x, int y, int w, int h, uint8_t c)
{
	FbBox(x, y, w, 1, c);
	FbBox(x, y + h - 1, w, 1, c);
	FbBox(x, y, 1, h, c);
	FbBox(x + w - 1, y, 1, h, c);
}

int LP_SceneBringup(void)
{
	static const uint16_t pad_bits[11] = {
		GAMEPAD_BTN_UP, GAMEPAD_BTN_DOWN, GAMEPAD_BTN_LEFT, GAMEPAD_BTN_RIGHT,
		GAMEPAD_BTN_A, GAMEPAD_BTN_B, GAMEPAD_BTN_C, GAMEPAD_BTN_D,
		GAMEPAD_BTN_LTRIG, GAMEPAD_BTN_RTRIG, GAMEPAD_BTN_START,
	};
	unsigned note_left = 0;
	unsigned i;

	for (i = 1; i < 16; ++i)
		LP_PalSet(i, RGB555(i * 2, i * 2, i * 2));
	LP_PalSet(C_DARK, RGB555(4, 4, 12));
	LP_PalSet(C_HELD, RGB555(31, 24, 4));
	LP_PalSet(C_FRAME, RGB555(20, 20, 20));

	// The ramp: 15 bars of 16 columns across the top 24 rows.
	for (i = 1; i < 16; ++i)
		FbBox((int) (i - 1) * 17, 0, 16, 24, (uint8_t) i);

	for (;;) {
		uint16_t held = LP_PadHeld();
		uint16_t edges = LP_PadEdges();

		for (i = 0; i < 11; ++i) {
			int x = 8 + (int) i * 22;

			FbBox(x, 96, 18, 18, (held & pad_bits[i]) ? C_HELD : C_DARK);
			FbFrame(x, 96, 18, 18, C_FRAME);
		}

		// Start: one note on channel 0 -- the whole sound path in one press.
		if ((edges & GAMEPAD_BTN_START) && LP_SoundUp() && !note_left) {
			LPS_Program(0, 0);
			LPS_NoteOn(0, 60);
			note_left = 30;
		}
		if (note_left && --note_left == 0)
			LPS_NoteOff(0, 60);

		LP_Present();
	}
}

int main(void)
{
	LP_TRACE(1);
	LP_VideoInit();
	LP_TRACE(2);
	LP_InputInit();
	LP_SoundInit();
	LP_SfxInit();
	LP_ClockInit();
	LP_ProfLogInit();               // PROFLOG=1 only (lp_proflog.c)
	LP_TRACE(3);

	// The Sticker Shock splash, before anything of the game's (platform/
	// lp_splash.c). A normal boot only: a LEVEL= or SCENE= test build goes
	// straight to what it asked for, and SPLASH=0 leaves it out.
#if defined(LP_SCENE_game) && LP_LEVEL == 0
	if (LP_SPLASH)
		LP_Splash();
#endif

#ifdef LP_SCENE_gallery
	return LP_SceneGallery();
#elif defined(LP_SCENE_game)
	return LP_SceneGame();
#else
	return LP_SceneBringup();
#endif
}
