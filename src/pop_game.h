// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The level flow (pop_game.c): a new game, a level's start, the level
// loop's exits. The frame itself is pop_level_frame() in pop_kid.h.
//

#ifndef POP_GAME_H
#define POP_GAME_H

void pop_game_new(int level);           // 1000:4C70: a new game on `level`
void pop_level_begin(int level);        // 1000:4CCC: load and start a level
int pop_level_exit(void);               // after pop_level_frame: 0 go on, 1 restart the level, 2 next_level

#endif
