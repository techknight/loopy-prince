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
#include "pop_kid.h"
#include "pop_vars.h"

// 1000:1650: the request flags and the three controls are cleared,
// then read.
void input_read(void)
{
	uint16_t held = LP_PadHeld();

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
	hotkeys_05a1(0);
}
