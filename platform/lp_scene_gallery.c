// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The gallery (SCENE=gallery): every room of every level, composed on the
// console by the room drawer (src/pop_room.c) from the extracted sets --
// M1's proof that the art, the levels, the tables and the drawer all
// crossed over. Left/Right pages rooms, Up/Down levels, Start returns to
// the level's start room.
//

#include <string.h>

#include "loopy.h"

#include "lp_platform.h"
#include "lp_input.h"
#include "lp_video.h"
#include "lp_scene.h"

#include "pop_room.h"
#include "pop_draw.h"

static int level_no = 1;
static int room_no = 1;

static void Compose(void)
{
	uint8_t *fb = LP_Fb();
	int i;

	pop_room_draw(room_no);
	memcpy(fb, pop_canvas, POP_SCREEN_W * POP_SCREEN_H);
	LP_FbTouchAll();
	// The DAC as the game set it, into the Loopy's palette (RGB555).
	for (i = 0; i < 256; ++i)
		LP_PalSet((unsigned) i, pop_dac[i]);
}

static void LoadLevel(int n)
{
	level_no = n;
	pop_level_load(n);
	pop_level_slots();
	room_no = pop_level.start_room ? pop_level.start_room : 1;
}

int LP_SceneGallery(void)
{
	LoadLevel(LP_LEVEL);
	Compose();
	for (;;) {
		uint16_t edges = LP_PadEdges();
		int changed = 0;

		if (edges & GAMEPAD_BTN_RIGHT) {
			room_no = room_no % pop_level.rooms + 1;
			changed = 1;
		}
		if (edges & GAMEPAD_BTN_LEFT) {
			room_no = room_no == 1 ? pop_level.rooms : room_no - 1;
			changed = 1;
		}
		if (edges & GAMEPAD_BTN_UP) {
			LoadLevel(level_no == 14 ? 1 : level_no + 1);
			changed = 1;
		}
		if (edges & GAMEPAD_BTN_DOWN) {
			LoadLevel(level_no == 1 ? 14 : level_no - 1);
			changed = 1;
		}
		if (edges & GAMEPAD_BTN_START) {
			room_no = pop_level.start_room ? pop_level.start_room : 1;
			changed = 1;
		}
		if (changed)
			Compose();
		LP_Present();
	}
}
