// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The frame's picture from the state, the way the original paints it
// (notes/docs/render.md): the objects (the characters, the sword, the
// blood, the falling floors, the mirror's reflection: the list 1000:C49C
// keeps) are queued into the sprite list tile by tile as the tile scan
// 1000:BBD2 reaches their tiles, between the pieces of the tiles that
// changed or that the characters touch (1000:A2DD's marks); then the
// peels of the frame before are put back and the lists flushed
// (1000:BCB7). A room change (1000:4FF3) draws the room whole first.
//

#ifndef POP_RENDER_H
#define POP_RENDER_H

// 1000:4FF3: the room afresh (pop_room_draw), then this frame's objects
// over it; clears the room-changed flag and sets the change delay as the
// original does.
void pop_render_room(void);

// 1000:0AA3's frame: the objects, the marked tiles, the peels, the flush.
void pop_render_frame(void);

// hud_hitpoints_draw 1000:1314: the guard's hit points, as the level
// routines call it when a guard goes (its drawing is part of the frame);
// 1000:12A5 the kid's, as the level's start draws them (1000:4F9E).
void hud_hitpoints_draw(int max, int hp);
void hud_kid_draw(int max, int hp);

#ifdef POP_HOST
extern int pop_render_debug;            // the host: print the objects' drawing state
#endif

#endif
