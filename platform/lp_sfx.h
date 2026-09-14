// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The original's sound commands on the Loopy's synth through the sound
// driver, from the tables tools/pop_midi.py and tools/pop_sfx.py bake into
// src/pop_gen/pop_audio.h (the game's MIDI resources as songs, its
// digitised effects as synth gestures: SFX=gestures). Until that header
// exists every call is a no-op, so the port builds before the audio lands
// (M4). The ids and the trigger rule are the original's, R13 of the plan.
//

#ifndef LP_SFX_H
#define LP_SFX_H

#include <stdint.h>

void LP_SfxInit(void);

// The original's play-sound entry: id is the game's sound number.
void LP_SfxPlay(unsigned id);
void LP_SfxStopAll(void);

#endif
