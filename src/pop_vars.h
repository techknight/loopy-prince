// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The game's global state, one variable per DGROUP word or byte the
// routines touch, named by what the code does with it and cited by its
// DS offset so the BizHawk probes (notes/bizhawk) can read the same
// bytes from the running original. Types follow the original's widths
// (a byte compared signed is int8_t) so every wraparound is the same.
//
// The character record is in pop_char.h; the level in pop_room.h.
//

#ifndef POP_VARS_H
#define POP_VARS_H

#include <stdint.h>

// ---- levels and rooms ----
extern int16_t current_level;           // [10B0]: init -1 (1000:20BD: no level loaded, so level 0 loads too)
extern int16_t next_level;              // [3F12]: != current_level -> the level loop reloads
extern int16_t drawn_room;              // [4298]: the room on screen
extern int16_t leveldoor_open;          // [425A]  (also the sequence opcode F7's condition)
extern int16_t room_L, room_R, room_A, room_B;          // [4EB0] [4EBE] [4E90] [4E94] room_neighbours 1000:A101
extern int16_t room_AL, room_AR, room_BL, room_BR;      // [45DC] [4812] [4600] [4818]
extern int16_t selected_room;           // [5B56] room_select 1000:BED8
extern uint8_t *cur_tiles;              // [677A]: the selected room's 30 tile types
extern uint8_t *cur_mods;               // [6178]: its 30 modifiers

// The last tile looked up (get_tile 1000:714E).
extern int16_t tile_room;               // [4526]
extern int16_t tile_col;                // [452E]
extern int16_t tile_row;                // [4532]
extern uint8_t tile_index;              // [44E7]: row*10 + col in the room
extern int8_t tile_type;                // [44F7]: type & 0x1F (0x14 = wall outside every room)
extern int8_t col_front;                // [6172] 1000:7C54
extern int8_t col_behind;               // [44F0] 1000:7CAE
extern int8_t row_above;                // [452A] 1000:8159
extern int8_t tile_above_type;          // [4E0C]
extern int16_t tile_left_x;             // [4E0A]: the column's left x + 7 (1000:5939, 61C4)

// ---- the frame ----
extern int16_t level_end;               // [44CA]
extern int16_t frozen_frames;           // [3F32]: counts down; the kid does not move while set
extern int16_t counter_3f30;            // [3F30]
extern int16_t counter_5080;            // [5080]
extern int16_t event_timer_4294;        // [4294]: a level event's counter (level 8's mouse, level 6's sound, the exit door)
extern int16_t remaining_minutes;       // [516E]
extern int16_t remaining_frames;        // [5172]: 719 (0x2CF) per minute
extern int16_t hp_msg_pending;          // [451A]
extern int16_t text_frames;             // [4E56]
extern int16_t text_frames2;            // [617A]
extern int16_t need_redraw_4e06;        // [4E06]
extern int16_t pause_507a;              // [507A]: Esc asked for the pause (1000:066C); the input read holds there (1000:1650)
extern int16_t in_cutscene_44c4;        // [44C4]: a cutscene runs (1000:3638), no pause then
extern int16_t demo_keys_5a7c;          // [5A7C]: keys do not end the attract loop (1000:2944)
extern int16_t sand_toggle_4eb4;        // [4EB4]: which sand stream (1000:316B)
extern int16_t hourglass_5b54;          // [5B54]: the hourglass's sand level 0..6 (1000:312A)
extern int16_t hourglass_top_4568;      // [4568]: the falling sand's frame, -1 off (1000:31C6)
extern int16_t attract_ticks_3f10;      // [3F10]: ticks per attract-loop frame, init 6 (1000:322D)
extern int16_t blind_4eb2;              // [4EB2]: the room not drawn (the cheat key B, 1000:0917)
extern int16_t flags_5082;              // [5082]

// ---- hit points ----
extern int16_t kid_hp;                  // [4E96]  (1000:7805 with charid 0, 1000:1436)
extern int16_t kid_hp_max;              // [61E2]
extern int16_t kid_hp_delta;            // [61E0]  (cleared each frame by the level loop)
extern int16_t guard_hp;                // [5B5A]  (1000:3D69 shows and clears it when a guard goes)
extern int16_t guard_hp_max;            // [4E54]
extern int16_t guard_hp_delta;          // [4E36]
extern int16_t guard_notice_timer;      // [452C]
extern int16_t guard_skill;             // [4566]

// ---- controls (input.md) ----
extern int8_t control_x;                // [4810]: -1 left, +1 right (1000:16C3); negated to -1 = forward by 1000:7F30
extern int8_t control_y;                // [481A]: -1 up, +1 down
extern int8_t control_shift;            // [4EB6]: < 0 pressed
extern int16_t keyboard_control;        // [44C2] == 0: keyboard, else joystick
extern int16_t next_room_request;       // [4EB8]
// The edge-tracked controls of 1000:8003: -1 the frame the key went
// down (stays until consumed), 1 consumed, 0 up. Inside the control
// tree (1000:6487) "forward" and "backward" replace left and right.
extern int8_t ctrl_forward;             // [44A2] (control_left before 1000:7F30's swap)
extern int8_t ctrl_backward;            // [4284] (control_right)
extern int8_t ctrl_up;                  // [4520]
extern int8_t ctrl_down;                // [4293]
extern int8_t ctrl_shift;               // [4804]
extern int8_t saved_ctrl_forward, saved_ctrl_backward, saved_ctrl_up, saved_ctrl_down, saved_ctrl_shift; // [4ECE] [4EC2] [4F82] [4EC6] [44F6]

// ---- the kid's state ----
extern int16_t have_sword;              // [369E]: nonzero once the sword is picked up (-1 by 1000:85B7)
extern int16_t grab_timer;              // [36A6]: frames left in which a ledge can be grabbed (12 after a landing)
extern int16_t need_fight;              // [44E8]  (kid_sword_strike? set 1 when the sword comes out)
extern int16_t fight_flag_5b3e;         // [5B3E]
extern int16_t guard_range;             // [5B3C]: 0 far, 1 blocked, 2 in range (1000:55DD)
extern int16_t counter_4296;            // [4296]
extern int16_t knock;                   // [449C]: -1 / 1 from the sequence opcodes F4 / F5
extern int16_t fell_sound_pending;      // [44F2]: the falling scream played once
extern int16_t level1_start_state;      // [4E9A]
extern int16_t demo_flag_4e6c;          // [4E6C]
extern int16_t leave_dir_4ee8;          // [4EE8]: room_leave_check's result (1000:1103): the side the kid left by, < 0 none (-2: out of the bottom, level 6's end)
extern int16_t attract_countdown;       // [4EA4]
extern int16_t keyboard_mode_2a6e;      // [2A6E]: 1 unless a joystick was found at start (main 1000:0202), 0 after Ctrl-J; init 1
extern int16_t start_level_arg;         // [44B2]
extern int16_t cheats;                  // [12C]
extern int16_t sound_flag_3188;         // [3188] (a byte): the sound volume, 0 off, 0xF on (1CC8:66D5; 1CC8:6560 sets it, init 15)
extern int16_t sound_pending;           // [425E]: the sound to play this frame, -1 none (1000:1480)
extern int16_t sound_flag_456e;         // [456E]
extern int16_t flags_4f84, flags_454e;  // [4F84] [454E]
extern int16_t dead_5170;               // [5170]: the level-end / death countdown of 1000:85B7
extern int16_t landed_frame_4292;       // [4292]: the frame before a landing (1000:7A01)
extern int16_t flag_3f2e;               // [3F2E]
extern int16_t flag_449a;               // [449A]
extern int16_t saved_state_451e;        // [451E]

// ---- the drawn character (1000:C55C, 1000:786B) ----
extern int8_t char_direction_copy;      // [4EA8]
extern uint8_t char_image;              // [449E]
extern uint8_t char_slot;               // [4E98]: 2 + (sword image >> 6)
extern int16_t char_x2;                 // [4802]: twice the x on the original's 320 grid, minus 0x74
extern uint8_t char_y_draw;             // [4811]
extern int16_t char_half_width;         // [610C]
extern int16_t char_width;              // [4816]
extern int16_t char_x_left;             // [3F18]
extern int16_t char_x_right;            // [3F0C]
extern int16_t char_x_left_coll;        // [3F1C]: +4 when the frame's flag 0x20 is set
extern int16_t char_x_right_coll;       // [44F4]: -4 likewise
extern int16_t char_top_y;              // [4F88]
extern int16_t char_top_row;            // [5B8C]
extern int16_t char_bottom_row;         // [36A0]
extern int16_t char_col_left;           // [6176]
extern int16_t char_col_right;          // [4570]
extern int16_t clip_44a0, clip_44c0, clip_44ba, clip_427e;  // [44A0] [44C0] [44BA] [427E] 1000:764F

// ---- collision scans (1000:57B8, 5893, 5939) ----
extern int8_t coll_row;                 // [4256]
extern int8_t prev_coll_row;            // [44BC]
extern int8_t coll_col_first;           // [4286]
extern int8_t coll_col_last;            // [4E08]
extern uint8_t curr_row_coll_flags[10]; // [5A80]
extern uint8_t below_row_coll_flags[10];// [4E4A]
extern uint8_t above_row_coll_flags[10];// [4EDA]
extern uint8_t prev_coll_flags[10];     // [5D90]
extern int8_t curr_row_coll_room[10];   // [4572]
extern int8_t below_row_coll_room[10];  // [3F02]
extern int8_t above_row_coll_room[10];  // [44CC]
extern int8_t prev_coll_room[10];       // [4E0E]
extern int8_t coll_col_left;            // [456C]: a column the character is walking into from the left, -1 none
extern int8_t coll_col_right;           // [452B]

// ---- animated tiles ----
extern int16_t trob_count;              // [516A]: 3-byte records at [4582]
extern uint8_t trobs[30][3];            // [4582]
extern uint8_t trob_cur[3];             // [4EAC]
extern int16_t mob_count;               // [4288]: 6-byte records at [4DB2]
extern uint8_t mobs[24][6];             // [4DB2]
extern uint8_t mob_cur[6];              // [4E9C]
extern int16_t redraw_priority;         // [4518]
extern uint8_t redraw_timers[30];       // [4E70]   1000:91DC
extern uint8_t redraw_flags[30];        // [675C]
extern uint8_t redraw_tiles[30];        // [4260]   1000:9191
extern uint8_t redraw_tiles_neg[30];    // [4E62 + i] for tile index -(i + 1): the row above (1000:9191 / 9107 / 9135 / 9163; 10 used)
extern uint8_t redraw_tiles_45de[30];   // [45DE]   1000:9135: the tile's pieces routed over the character (1000:BF81)
extern uint8_t redraw_tiles_4e18[30];   // [4E18]   1000:9163: the ledge the kid climbs, over him (1000:BF06)
extern uint8_t obj_tiles_3680[30];      // [3680]   1000:C537: a tile with objects (0xFF: the tile to its left too, 1000:BF81)
extern int16_t prev_top_row_4548;       // [4548]   1000:51F6: the kid's tile range of the frame before
extern int16_t prev_col_right_4528;     // [4528]
extern int16_t prev_col_left_44c8;      // [44C8]

// ---- the random numbers ----
extern uint32_t rng_seed;               // [4280]: the C runtime's holdrand
extern int16_t rng_seeded;              // [2A54]: set after the first rand seeds from the clock

// ---- more state, by the routines that own it ----
extern int16_t flash_colour;            // the DAC entry 0 the frame ends with (1000:326B / 32E4), 0 black
extern int16_t guard_block_timer;       // [36C6]
extern int16_t guard_colour;            // [5A7A]
extern int16_t script_frame_4ec4;       // [4EC4]
extern int16_t script_step_480e;        // [480E]
extern int16_t flag_4ee6;               // [4EE6]
extern int16_t flag_44ea;               // [44EA]
extern int16_t flag_4e6e;               // [4E6E]
extern int16_t flag_4806;               // [4806]
extern int16_t room_change_delay_5d9a;  // [5D9A]: frames after a room draw before another change
extern int16_t room_changed_4f86;       // [4F86]: the room to draw changed
extern int16_t last_creak;              // [6174]: set only with the Sound Blaster (1000:9852)
extern int16_t creak_rate;              // the sample rate the last creak was given (0x2904 + rand(1000))
extern uint8_t leveldoor_sound_25fb;    // [25FB] = DS:25EC[15], written by the exit door (1000:903C / 9093): the table's 0 to start
extern uint8_t sound_mode_3187;         // [3187]: bit 0 = a sound card with samples; init 1 -- the port's reference setup is Sound Blaster + Adlib (the creak draws a rate then, objects.md)
extern int16_t mob_tile_5b3a;           // [5B3A]
extern int16_t mob_index;               // [4580]

// ---- the picture (pop_render.c) ----
extern int16_t clip_4254, clip_4ea2;    // [4254] [4EA2]: the exit door's bottom and right edges (1000:BDF5), the clip of the stair frames 0xE0..0xE4 (1000:8385)
extern int8_t mirror_dist_3f16;         // [3F16] 1000:54DF
extern int16_t counter_5080_dummy;      // (unused)

// ---- the level flow (pop_game.c) ----
extern int8_t ctrl_44b0, ctrl_4285, ctrl_4808, ctrl_425c, ctrl_44b1;   // [44B0] [4285] [4808] [425C] [44B1] 1000:7FE2
extern int16_t flag_507e;               // [507E]
extern int16_t loaded_game_5a78;        // [5A78]: a loaded game keeps its hit points
extern int16_t loaded_game_44ae;        // [44AE]: a loaded game keeps its time
extern int16_t quiz_after_level_12e;    // [12E]: the level the copy-protection quiz precedes, -1 once passed; init 2
extern int16_t quiz_passed_12a;         // [12A]: the command line's registration word
extern int16_t pickup_room_44c6;        // [44C6]
extern int16_t pickup_index_44f8;       // [44F8]
extern int16_t text_msg;                // the message on screen (a DS string offset), 0 none (1000:C758 / C781)
extern int16_t text_level_no;           // the number the LEVEL message shows (1000:C6BC)
extern int16_t level_restart_0417;      // set where the original calls 1000:0417 (the game restarts at the title)
extern int16_t redraw_all_4ed2;         // [4ED2]
extern int16_t game_over_35ff;          // the time ran out: back to the title (1000:35FF)

#endif
