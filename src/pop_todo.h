// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Routines the transliteration has reached but not carried yet, by the
// address they stand for. Each stub in pop_todo.c records the first hit
// (host) so a replay that runs into one is reported, not silently wrong.
// tools/coverage.py ignores this file; the list shrinks to nothing.
//

#ifndef POP_TODO_H
#define POP_TODO_H

#include <stdint.h>

void pop_todo_hit(const char *what);
void pop_fatal(const char *what);

void quiz_potion_taken(void);               // 69B6's level-15 loop
void demo_controls(void);                   // 7E9D and the attract branch of 7E25
void draw_potion_9650(int a, int b, int c); // 9650
void level0_end(void);                      // 09D0's level 0 branch
void save_game_1f13(void);                  // 1F13
void sound_toggle_66d5(void);               // 1CC8:66D5
void pause_066c(void);                      // 066C
void time_message_c5bc(void);               // C5BC's text
void level14_room5_333a(void);              // 333A
void cutscene_before_level(int level);      // 3638 with the level's routine
extern int16_t leave_dir_4ee8;              // [4EE8]

#endif
