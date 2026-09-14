// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The game frame (game_frame 1000:09D0), the kid's and the guard's
// frames, the control tree and the movement physics (notes/docs/kid.md).
//

#ifndef POP_KID_H
#define POP_KID_H

// One iteration of level_loop 1000:5170's body up to the spin: returns
// nonzero when the level ended ([44CA]).
int pop_level_frame(void);

// game_frame 1000:09D0
void game_frame(void);

// The frame's parts, in the order 1000:1063 / 1000:1103 run them.
void kid_frame(void);                   // 1000:1063 (returns level_end)
void guard_frame(void);                 // 1000:1103
void read_controls(void);               // 1000:7E25
void control_dispatch(void);            // 1000:6487
void char_image_pos(void);              // 1000:C55C
void char_extent(void);                 // 1000:786B
void fight_retreat(void);               // 1000:6E2D
void seq_kill(void);                    // 1000:85B7: the sequence opcode F3 1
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
void check_spikes_chompers(void);       // 1000:5F1F  (loose floors of the row)
void check_knock(void);                 // 1000:5386
void check_guard_hit(void);             // 1000:552E
void check_loose_floor(void);           // 1000:77A0

#endif
