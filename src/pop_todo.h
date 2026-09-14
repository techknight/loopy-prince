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

int trob_find(void);                        // 94C7
int col_left_x_5bb9(int x);                 // 5BB9
void guard_leaves(void);                    // 8794
void pickup_start(int what);                // 81DE
void quiz_potion_taken(void);               // 69B6's level-15 loop
int climb_x_81c6(int a);                    // 81C6
void up_6b3f(void);                         // 6B3F
void guard_ai(void);                        // 8987
void demo_controls(void);                   // 7E9D and the attract branch of 7E25
void input_read(void);                      // 1650
void draw_potion_9650(int a, int b, int c); // 9650
void text_show_c781(int a);                 // C781
void text_show_c758(int msg);               // C758
void death_music_8715(void);                // 8715
void time_up_35ff(void);                    // 35FF
void draw_char_823a(void);                  // 823A
void draw_char_fore_82ed(void);             // 82ED
void guard_controls_7ed9(void);             // 7ED9
void guard_check_6077(void);                // 6077
void guard_after_613d(void);                // 613D
void mouse_appears_573e(void);              // 573E
void mobs_step(void);                       // 9A60
void trobs_step(void);                      // 8A00
void skeleton_wakes_491f(void);             // 491F
void guard_range_55dd(void);                // 55DD
void shadow_dance_481a(void);               // 481A
void char_entered_47d4(void);               // 47D4
void hp_apply_1436(void);                   // 1436
void room_change_3ec7(void);                // 3EC7
void room_enter_1178(void);                 // 1178
void guard_gone_3d69(void);                 // 3D69
void level0_end(void);                      // 09D0's level 0 branch
void timer_c5bc(void);                      // C5BC
void hp_flash_5780(void);                   // 5780
void room_redraw_0aa3(void);                // 0AA3
void hp_flash_end_579e(void);               // 579E
extern int16_t leave_dir_4ee8;              // [4EE8]

#endif
