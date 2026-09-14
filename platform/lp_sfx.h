// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The original's sound commands on the Loopy's synth through the sound
// driver, from the tables tools/pop_audio.py bakes into
// src/pop_gen/pop_audio_bake.h (the game's tunes as songs, its digitised
// effects as synth gestures). The core's sound hooks (pop_char.h:
// sound_loaded, sound_start, sound_playing, sound_stop_all, sound_volume)
// are implemented here; the ids and the trigger rule are the original's
// (notes/docs/sound.md).
//

#ifndef LP_SFX_H
#define LP_SFX_H

#include <stdint.h>

void LP_SfxInit(void);

#endif
