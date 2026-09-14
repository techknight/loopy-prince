// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The cutscenes before levels 2, 4, 6, 8, 9 and 12 (1000:4CCC ->
// cutscene_run 1000:3638 with the level's routine from DS:10B2:
// 1000:2F08, 2ED4, 2F08, 2C95, 2CFF, 2E75): the princess's chamber
// from PV.DAT, the hourglass with the sand at the level of the minutes
// left, the princess (and the mouse) playing their sequences, a fade in,
// a wait, a fade out -- or a key ending it early. notes/docs/cutscene.md.
//
// The platform paces the frames: pop_cutscene_begin sets the scene up,
// pop_cutscene_frame is one attract_loop iteration (1000:2944: six 60 Hz
// ticks, [3F10]) returning 0 while the scene runs and 1 when it is over
// (its fade done, or a key: pop_cutscene_key); pop_cutscene_end unloads
// it (1000:157D(3)) so the level's sets can load.
//

#include <stdint.h>

#ifndef POP_CUTSCENE_H
#define POP_CUTSCENE_H

int pop_cutscene_pending(void);         // pop_level_begin left a cutscene to run before this level
void pop_cutscene_begin(int level);     // level 0: the attract's intro scene (1000:2F3C); the two below
#define POP_CUTSCENE_ENDING  (-1)       // 1000:2D64: the prince and the princess (1000:333A)
#define POP_CUTSCENE_TIMEOUT (-2)       // 1000:2E1F: the hourglass run out (1000:35FF)
int pop_cutscene_pending_level(void);   // which
int pop_cutscene_waiting(void);         // 1 while 1000:3638 still waits for silence before the scene (no attract frame yet)
int pop_cutscene_frame(void);
void pop_cutscene_end(void);
void pop_cutscene_request(int level);   // pop_level_begin: a cutscene is due before this level

// The platform's key: nonzero when any key / button is pressed this
// frame (1000:1650's result in attract_loop); the host gives 0.
int pop_cutscene_key(void);

// Set by a harness that must not run the cutscenes (the host's replays
// start their seeds after them).
extern int pop_cutscene_skip;

// 1 when the last scene ended on a key (the title's intro then starts
// the game: 1000:05A1 with [44B2] = 0), 0 when it played out.
extern int pop_cutscene_by_key;

// The fade objects 1CC8:1A47 / 1D1E over the DAC banks of `mask`: the
// fade in starts from black and raises each 6-bit component by one a
// step while below its target, 64 steps; the fade out lowers each by
// one until all are zero. pop_fade_advance returns 1 when done.
void pop_fade_start(unsigned mask, int in);
int pop_fade_advance(int in);

// A cutscene frame's fade steps for the platform: the frame is drawn
// with dac0 (the DAC as it was), then step k's dac shows at_us[k]
// microseconds after the frame's start (pop_cutscene.c: the steps
// follow the retrace and tick clocks); pop_cutscene_frame_us is the
// frame's length, which a fade frame's last step may cut short.
#define POP_FADE_STEPS_MAX 8
struct pop_fade_sched {
	int n;
	int32_t at_us[POP_FADE_STEPS_MAX];
	uint16_t dac0[256];
	uint16_t dac[POP_FADE_STEPS_MAX][256];
};
extern struct pop_fade_sched pop_fade_sched;
extern int32_t pop_cutscene_frame_us;

#endif
