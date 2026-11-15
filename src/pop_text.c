// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// See pop_text.h.
//

#include <string.h>

#include "pop_text.h"
#include "pop_draw.h"
#include "pop_tables.h"
#include "pop_gfx.h"

// The surface template DS:3126: mode 0, colour 15, the built-in font.
static int text_colour = 0xF;           // DS:3126 + 0x2A

void pop_text_colour(int c)
{
	text_colour = c;
}

// pop_messages is DS:0A5A..0ABD (pop_tables.py 'messages')
#define POP_MESSAGES_BASE 0xA5A

// The message band DS:10A8 (a rectangle: top 0xC1, left 0x45, bottom
// 0xCA, right 0x101).
#define BAND_X0 0x45
#define BAND_Y0 0xC1
#define BAND_X1 0x101
#define BAND_Y1 0xCA

static const pop_image_t *glyph(unsigned char c)
{
	if (c < POP_SYSFONT_FIRST || c > POP_SYSFONT_LAST)
		return 0;
	return &pop_set_sysfont.img[c - POP_SYSFONT_FIRST];
}

// 1CC8:357D: a character's advance for the layout: width + spacing, 0
// for one the font lacks or one without a width.
static int char_width(unsigned char c)
{
	const pop_image_t *g = glyph(c);

	if (!g || g->w == 0)
		return 0;
	return g->w + POP_SYSFONT_SPACING;
}

// 1CC8:3FCF
static int line_width(const char *s, int n)
{
	int w = 0, i;

	for (i = 0; i < n; ++i)
		w += char_width((unsigned char) s[i]);
	return w;
}

// 1CC8:36BE: one character at the pen, drawn from pen_y - height, in the
// surface's colour (1CC8:3A6C, the driver's shape-in-colour blit); the
// pen advances spacing + width.
static int draw_char(unsigned char c, int *x, int pen_y)
{
	const pop_image_t *g = glyph(c);
	int adv;

	if (!g)
		return 0;
	adv = POP_SYSFONT_SPACING + g->w;
	if (g->h != 0)
		pop_blit(POP_BLIT_COLOUR | text_colour, *x, pen_y - POP_SYSFONT_HEIGHT, g, 0);
	*x += adv;
	return adv;
}

// 1CC8:3E31: how many characters of `s` (n left) make the next line
// within `width`: a '\r' ends a line, a '-' or a space allows a break
// (with halign > 0 only a space after a non-space), else the line is cut
// where the width runs out.
static int split_line(int halign, int width, int n, const char *s)
{
	int i = 0, brk = 0, w = 0;

	while (i != n) {
		unsigned char c;

		w += char_width((unsigned char) s[i]);
		if (w > width)
			return brk == 0 ? i : brk;
		c = (unsigned char) s[i];
		++i;
		if (c == '\r')
			return i;
		if (c == '-') {
			brk = i;
		} else if (halign > 0) {
			if (s[i] == ' ' && c != ' ')
				brk = i;
		} else if (c == ' ' || s[i] == ' ') {
			brk = i;
		}
	}
	return i;
}

void pop_text_draw(const char *s, int x0, int y0, int x1, int y1, int valign, int halign)
{
	int n = (int) strlen(s);
	const char *lines[16];
	int lens[16], nlines = 0;
	int width = x1 - x0, height = y1 - y0;
	int lh = POP_SYSFONT_HEIGHT + POP_SYSFONT_LEAD + POP_SYSFONT_GAP;
	int total, y, i;

	pop_clip_set(x0, y0, x1, y1);               // 1CC8:35AE
	while (n > 0 && nlines < 16) {
		int k = split_line(halign, width, n, s);

		if (k == 0)
			break;
		lines[nlines] = s;
		lens[nlines] = k;
		++nlines;
		s += k;
		n -= k;
	}
	total = lh * nlines - POP_SYSFONT_GAP;
	y = y0;
	if (valign >= 0) {
		if (valign < 1)
			y = (y0 + (height >> 1) + (height & 1)) - (total >> 1) - (total & 1);
		else
			y = y0 + height - total;
	}
	y += POP_SYSFONT_HEIGHT;                    // the pen sits on the baseline
	for (i = 0; i < nlines; ++i) {
		const char *p = lines[i];
		int len = lens[i], x = x0, lw, j;

		// halign < 0: a line's leading space (and a second after a
		// full stop) is dropped, except on the first line
		if (halign < 0 && i > 0 && p[0] == ' ' && p[-1] != '\r') {
			++p;
			--len;
			if (len != 0 && p[0] == ' ' && p[-2] == '.') {
				++p;
				--len;
			}
		}
		lw = line_width(p, len);
		if (halign >= 0) {
			if (halign < 1)
				x = (x0 + (width >> 1)) - (lw >> 1);
			else
				x = (x0 + width) - lw;
		}
		for (j = 0; j < len; ++j)
			draw_char((unsigned char) p[j], &x, y);
		y += lh;
	}
	pop_clip_reset();                           // 1CC8:3614
}

int pop_text_width(const char *s)
{
	return line_width(s, (int) strlen(s));
}

void pop_text_band_clear(void)
{
	pop_fill_rect(0, BAND_X0, BAND_Y0, BAND_X1 - BAND_X0, BAND_Y1 - BAND_Y0);
}

// The port's own messages (the pause screen, platform/lp_game_input.c):
// drawn centred like the original's, nudged by up to 2 pixels where that
// keeps every D off a dropped column (the extracted art and the screen
// lose original columns x % 5 == 4, DIFFERENCES.md "Screen"): a D that
// starts on one loses its stem and reads as 0.
static void format(char *buf, int size, const char *fmt, const int *args, int nargs);

void pop_text_message_port(const char *fmt, int n)
{
	static const int tries[5] = { 0, 1, -1, 2, -2 };
	char buf[64];
	int t, i, lw;

	format(buf, (int) sizeof buf, fmt, &n, 1);
	lw = line_width(buf, (int) strlen(buf));
	for (t = 0; t < 5; ++t) {
		// where pop_text_draw's centring (halign 0) puts each character
		int x = BAND_X0 + ((BAND_X1 - BAND_X0) >> 1) - (lw >> 1) + tries[t];
		int bad = 0;

		// never past the band, which is all the line's clearing clears
		if (x < BAND_X0 || x + lw > BAND_X1)
			continue;
		for (i = 0; buf[i]; ++i) {
			if (buf[i] == 'D' && x % 5 == 4)
				bad = 1;
			x += char_width((unsigned char) buf[i]);
		}
		if (!bad)
			break;
	}
	if (t == 5)
		t = 0;
	pop_text_band_clear();
	pop_text_draw(buf, BAND_X0 + tries[t], BAND_Y0, BAND_X1 + tries[t], BAND_Y1, 1, 0);
}

// A format's %d's filled in (the original sprintf's into a local first,
// 1000:C6BC / C5BC / 0809 / 07CA), then 1000:C758.
void pop_text_message_fmt(const char *fmt, const int *args, int nargs)
{
	char buf[64];

	format(buf, (int) sizeof buf, fmt, args, nargs);
	pop_text_band_clear();
	pop_text_draw(buf, BAND_X0, BAND_Y0, BAND_X1, BAND_Y1, 1, 0);
}

static void format(char *buf, int size, const char *fmt, const int *args, int nargs)
{
	int i = 0, a = 0;

	while (*fmt && i < size - 12) {
		if (fmt[0] == '%' && fmt[1] == 'd') {
			char digits[12];
			int n = a < nargs ? args[a++] : 0;
			int k = 0, v = n < 0 ? -n : n;

			if (n < 0)
				buf[i++] = '-';
			do {
				digits[k++] = (char) ('0' + v % 10);
				v /= 10;
			} while (v);
			while (k > 0)
				buf[i++] = digits[--k];
			fmt += 2;
		} else {
			buf[i++] = *fmt++;
		}
	}
	buf[i] = 0;
}

// The strings the executable keeps, by their DS offset: three extracted
// runs (pop_tables.py 'messages', 'messages_ui', 'msg_version').
static const char *message_at(int msg)
{
	if (msg >= POP_MESSAGES_BASE && msg < POP_MESSAGES_BASE + (int) sizeof pop_messages)
		return (const char *) pop_messages + (msg - POP_MESSAGES_BASE);
	if (msg >= 0xB1E && msg < 0xB1E + (int) sizeof pop_messages_ui)
		return (const char *) pop_messages_ui + (msg - 0xB1E);
	if (msg >= 0x112 && msg < 0x112 + (int) sizeof pop_msg_version)
		return (const char *) pop_msg_version + (msg - 0x112);
	return 0;
}

void pop_text_message(int msg, int n)
{
	const char *s = message_at(msg);

	if (s)
		pop_text_message_fmt(s, &n, 1);
}
