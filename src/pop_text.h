// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The text line under the play area: the library's text engine
// (1CC8:3DE7 -> 3E99, 36BE, 357D) with the executable's built-in font
// (pop_set_sysfont, POP_SYSFONT_*), as the game's messages use it
// (1000:C758: "LEVEL n", the time warnings, "Press Button to Continue").
//

#ifndef POP_TEXT_H
#define POP_TEXT_H

// 1CC8:3E99: `s` laid out in the rectangle (original columns x0..x1-1,
// rows y0..y1-1, the clip), wrapped to its width, valign 1 at the bottom,
// 0 centred, -1 at the top; halign 1 right, 0 centred, -1 left; in the
// surface's colour 15 (DS:3126's template).
void pop_text_draw(const char *s, int x0, int y0, int x1, int y1, int valign, int halign);
int pop_text_width(const char *s);      // 1CC8:3FCF's width of one line, in pixels
void pop_text_colour(int c);            // the surface's colour (DS:3126's, 15; 1CC8:04FB sets another for a call)

// 1CC8:3790(0, DS:10A8): the message band (69..256 x 193..201) to black.
void pop_text_band_clear(void);

// 1000:C758: the band cleared, the message at DS:msg (pop_messages, with
// its %d as n) printed centred at the band's bottom (1CC8:3DE7(s, 1, 0)).
void pop_text_message(int msg, int n);
// The same for a format string with up to four %d (the sprintf of
// 1000:0809 / 07CA's cheat messages).
void pop_text_message_fmt(const char *fmt, const int *args, int nargs);
// The port's own messages (the pause screen): as pop_text_message_fmt with
// one number, nudged a pixel or two so no D loses its stem to a dropped
// column.
void pop_text_message_port(const char *fmt, int n);

#endif
