// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The game frame (game_frame 1000:09D0), the kid's and the guard's
// frames, the control tree and the movement physics (notes/docs/kid.md).
//

#ifndef POP_KID_H
#define POP_KID_H

#include <stdint.h>

// One iteration of level_loop 1000:5170's body up to the spin: returns
// nonzero when the level ended ([44CA]). When the loop leaves for
// next_level (another level, no sound playing) it does so before the
// frame's drawing, and pop_level_leaving is set for pop_level_exit.
int pop_level_frame(void);
extern int pop_level_leaving;

// game_frame 1000:09D0
void game_frame(void);

// The frame's parts, in the order 1000:1063 / 1000:1103 run them.
void kid_frame(void);                   // 1000:1063 (returns level_end)
void guard_frame(void);                 // 1000:1103
void read_controls(void);
void scripted_moves(const int16_t *script);    // 1000:4A3F (pop_level.c)
int pop_demo_key(void);                 // the platform: the key during the attract demo (1000:7E25): 0 none, 0xC Ctrl-L (a load), else any               // 1000:7E25
void control_dispatch(void);            // 1000:6487
void char_image_pos(void);              // 1000:C55C
void char_extent(void);                 // 1000:786B
void fight_retreat(void);               // 1000:6E2D
void potion_effect(void);               // 1000:85B7: the sequence opcode F3 1
void kid_death_step(void);              // 1000:7D36
void trob_add(int type, int index, int room);   // 1000:9457
void redraw_tile_timer(int flag, int index);    // 1000:91DC
void redraw_tile_mark(int flag, int index);     // 1000:9191
void check_fall_and_land(void);         // 1000:7715
void fall_speed(void);                  // 1000:76C4
void fall_move(void);                   // 1000:76F6
void get_row_collision_data(void);      // 1000:57B8
void check_collisions(void);            // 1000:5A51
void check_bumped(void);                // 1000:5FE7
void check_chompers_5f1f(void);         // 1000:5F1F
void check_knock(void);                 // 1000:5386
void check_guard_hit(void);             // 1000:552E
void check_spikes_77a0(void);           // 1000:77A0

// The level glue (pop_level.c).
void guard_ai(void);                    // 1000:8987
void guard_controls_7ed9(void);         // 1000:7ED9
void guard_check_6077(void);            // 1000:6077
void guard_after_613d(void);            // 1000:613D
void skeleton_wakes_491f(void);         // 1000:491F
void guard_range_55dd(void);            // 1000:55DD
void shadow_dance_481a(void);           // 1000:481A
void char_entered_47d4(void);           // 1000:47D4
void hp_apply_1436(void);               // 1000:1436
void room_change_3ec7(void);            // 1000:3EC7
void room_enter_1178(void);             // 1000:1178
void guard_gone_3d69(void);             // 1000:3D69
void timer_c5bc(void);                  // 1000:C5BC
void hp_flash_5780(void);               // 1000:5780
void hp_flash_end_579e(void);           // 1000:579E
void guard_hp_from_skill_3b44(void);    // 1000:3B44

// Small ones (pop_kid.c).
int col_left_x_5bb9(int x);             // 1000:5BB9
int climb_x_81c6(int a);                // 1000:81C6
void up_6b3f(void);                     // 1000:6B3F
void pickup_start(int what);            // 1000:81DE
void death_music_8715(void);            // 1000:8715
void mouse_appears_573e(void);          // 1000:573E
void sound_volume_66d5(int v);         // 1CC8:66D5: the volume [3188] set, the drivers told on a change
void pause_066c(void);                  // 1000:066C: Esc
void text_show_c758(int msg, int n);    // 1000:C758: the message at DS:msg, its number           // 1000:C758
void text_show_c781(int clear_timers);  // 1000:C781
void time_up_35ff(void);                // 1000:35FF

void kid_start_finish(void);            // 1000:4F02

// The platform's input (1000:1650 / 16C3): the controls of the frame,
// then hotkeys_05a1 with the keyboard's code (0 for none).
void input_read(void);
void hotkeys_05a1(int key);             // 1000:05A1
void hotkeys_07a5(int key);             // 1000:07A5

void check_press_823a(void);            // 1000:823A
void check_spikes_span_82ed(void);      // 1000:82ED
void room_redraw_0aa3(void);            // 1000:0AA3
void play_pending_sound_14bf(void);     // 1000:14BF

// Helpers other modules share.
int gate_high_enough(void);             // 1000:5E0B
int tile_blocks(void);                  // 1000:5B32
void chomped(void);                     // 1000:5F73
int tile_left_edge(int row, int col, int room);     // 1000:59DA
int tile_right_edge(int row, int col, int room);    // 1000:5A13
void draw_sword(void);                  // 1000:6E95
int opp_distance(void);                 // 1000:89B2
int y_to_row(int y);                    // 1000:757B
int tile_two_in_front(void);            // 1000:7C78
int dist_to_edge_622f(int8_t type);     // 1000:622F
void guard_controls_4276(void);         // 1000:4276
void guard_dies_8748(void);             // 1000:8748
void guard_leaves(void);                // 1000:8794
void guard_to_level_3df5(void);         // 1000:3DF5
int room_change_dir(int dir);           // 1000:3F86
void shadow_enters_3b00(int seq, const uint8_t *rec);   // 1000:3B00
void guard_init_room(void);             // 1000:3C12
void char_entered_46cd(void);           // 1000:46CD
void kid_hp_max_up(void);               // 1000:13A7

#endif
