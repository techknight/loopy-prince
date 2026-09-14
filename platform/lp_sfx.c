// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// See lp_sfx.h. The mapping from the game's sound ids to songs and
// gestures arrives with the audio bake (M4); until then this is the
// interface and nothing behind it.
//

#include "lp_sfx.h"
#include "lp_clock.h"
#include "lps.h"

#if __has_include("pop_audio.h")
#include "pop_audio.h"
#endif

int LP_SoundUp(void);

void LP_SfxInit(void)
{
#ifdef POP_HAVE_SFX_BANK
	if (LP_SoundUp())
		LPS_SfxSetBank(&pop_sfx_bank);
#endif
}

void LP_SfxPlay(unsigned id)
{
	(void) id;
}

void LP_SfxStopAll(void)
{
	if (LP_SoundUp()) {
		LPS_MusicStop();
		LPS_SfxSilence();
	}
}

// The core's sound hooks (pop_char.h). Every sound the original could
// load is present in the bake, so nothing is ever "not loaded"; the
// busy test and the stop follow the sound library once M4 lands.
int sound_loaded(int id)
{
	(void) id;
	return 1;
}

int sound_playing(void)
{
	return 0;
}

void sound_stop_all(void)
{
	LP_SfxStopAll();
}

// The first rand of a run seeds from the clock (pop_char.c).
uint32_t rng_clock_seed(void)
{
	return LP_ClockTicks();
}

// 1CC8:66D5's drivers: the synth's volume follows with M4's audio.
void sound_volume(int v)
{
	(void) v;
}

void sound_start(int id)
{
	LP_SfxPlay((unsigned) id);
}
