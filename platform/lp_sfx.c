// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// See lp_sfx.h. A sound id is a tune (pop_song_of_sound) or an effect
// gesture (pop_sfx_index); the library reports whether the song still
// runs, and an effect counts as playing for the length the original's
// resource has (pop_sound_ms), as 1CC8:6723 reports a sample until its
// DMA ends -- the gesture's own length is the design's, not the game's.
//

#include "lp_sfx.h"
#include "lp_clock.h"
#include "lps.h"
#include "pop_char.h"
#include "pop_vars.h"
#if __has_include("pop_audio.h")
#include "pop_audio.h"
#endif
#if __has_include("pop_audio_bake.h")
#include "pop_audio_bake.h"
#endif

int LP_SoundUp(void);

static int current = -1;                // the sound started last
static uint32_t end_ticks;              // when the original's resource ends (2 ms ticks): an effect always, a tune while muted
static int muted;                       // [3188] == 0: the drivers at volume 0 (1CC8:66D5); the timing goes on

void LP_SfxInit(void)
{
#ifdef POP_HAVE_AUDIO_BAKE
	if (LP_SoundUp())
		LPS_SfxSetBank(&pop_sfx_bank);
#endif
}

// 1000:1480's test of the resource table: the id has a resource on the
// reference set-up.
int sound_loaded(int id)
{
#ifdef POP_HAVE_AUDIO_BAKE
	return id >= 0 && id < POP_SOUNDS && pop_sound_kind[id] != POP_SOUND_NONE;
#else
	(void) id;
	return 1;
#endif
}

uint32_t rng_clock_seed(void)
{
	return LP_ClockTicks();
}

void sound_stop_all(void)
{
	current = -1;
	end_ticks = 0;
	if (LP_SoundUp()) {
		LPS_MusicStop();
		LPS_SfxSilence();
	}
}

// 1CC8:66D5's drivers get the volume; the synth has none worth the
// name (lps_seq.h), so 0 silences the synth and keeps the timing --
// a tune under way is cut, and one started while muted is heard from
// its next start only, not from the point the volume returns.
void sound_volume(int v)
{
	muted = v == 0;
	if (muted && LP_SoundUp()) {
		LPS_MusicStop();
		LPS_SfxSilence();
	}
}

// 1CC8:6698: a tune replaces the tune (69D7 stops the one before), an
// effect the effect (6954 stops the sample before).
void sound_start(int id)
{
#ifdef POP_HAVE_AUDIO_BAKE
	uint32_t ms;

	if (id < 0 || id >= POP_SOUNDS || !LP_SoundUp())
		return;
	current = id;
	ms = pop_sound_ms[id];
	if (pop_sound_kind[id] == POP_SOUND_DIGI && id >= 0x14 && id <= 0x16 && creak_rate > 0)
		ms = (uint32_t) pop_sound_samples[id] * 1000u / (uint32_t) creak_rate;    // 1000:9852's rate
	end_ticks = LP_ClockTicks() + (ms + 1) / 2;
	if (muted)
		return;
	if (pop_song_of_sound[id] != 0xFF) {
		LPS_MusicPlay(&pop_song[pop_song_of_sound[id]]);
		return;
	}
	if (pop_sfx_index[id] != 0xFF)
		LPS_SfxPlay(pop_sfx_index[id]);
#else
	(void) id;
#endif
}

// 1CC8:6723(0, 0): anything on any channel.
int sound_playing(void)
{
#ifdef POP_HAVE_AUDIO_BAKE
	if (current < 0)
		return 0;
	if (pop_song_of_sound[current] != 0xFF && !muted && LP_SoundUp())
		return LPS_MusicPlaying();
	return (int32_t) (LP_ClockTicks() - end_ticks) < 0;
#else
	return 0;
#endif
}
