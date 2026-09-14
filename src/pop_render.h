// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The frame's picture from the state: the room (pop_room.c's lists),
// the objects between its back and front pieces (the characters, the
// sword, the blood, the falling floors, the mirror's reflection: the
// list 1000:C49C keeps, drawn by 1000:C196 in 1000:C033's order), and
// the hit points (1000:12A5, 1000:1314). notes/docs/render.md.
//
// The original redraws only the tiles that changed and the tiles the
// objects touched (1000:0AA3 -> 4FF3 / BBC4 / BCB7 / A2DD); its picture
// is what a full draw gives, so the port draws the whole frame from the
// state and lets the backend's dirty bands limit what reaches the VDP.
//

#ifndef POP_RENDER_H
#define POP_RENDER_H

// Compose the whole frame into pop_canvas.
void pop_render_frame(void);

// hud_hitpoints_draw 1000:1314: the guard's hit points, as the level
// routines call it when a guard goes (its drawing is part of the frame).
void hud_hitpoints_draw(int max, int hp);

#endif
