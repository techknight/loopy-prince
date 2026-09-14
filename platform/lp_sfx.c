// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// See lp_sfx.h. The mapping from the game's sound ids to songs and
// gestures arrives with the audio bake (M4); until then this is the
// interface and nothing behind it.
//

#include "lp_sfx.h"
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
