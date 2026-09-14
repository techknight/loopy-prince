// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Which bands of the framebuffer owe the VRAM page a transfer, and how much
// of each. Pure arithmetic, separate from lp_video.c so the host harness
// can test it: lp_video.c talks to the VDP, the DMAC and the BIOS and
// cannot be built anywhere but for the console, and the banded blit is the
// port's single largest optimisation. (From SimCity's lp_band.h.)
//

#ifndef LP_BAND_H
#define LP_BAND_H

#include <stdint.h>

#include "pop_screen.h"

#define FB_BAND  8
#define FB_BANDS (POP_SCREEN_H / FB_BAND)

#if FB_BANDS > 31
#error "the band masks are uint32_t"
#endif

#define BLIT_ALL ((uint32_t) ((1u << FB_BANDS) - 1u))

// A span at least this wide goes as one transfer of the whole band rather
// than eight row transfers: eight DMA setups and eight spins against the
// bytes they would have saved. 192 of 256 is the sibling ports' threshold
// on a surface of exactly this width.
#define BLIT_FULL_W 192

// Every band owes everything, and both pages do.
void LP_FbTouchAll(void);

// This rectangle was painted. Clipped here.
void LP_FbTouch(int x, int y, int w, int h);

// What `page` owes for `band`, before the transfer. Returns 0 if the band
// can be skipped; otherwise *lo and *hi are the horizontal span to send,
// already even at both edges because the DMAC moves 16-bit units.
//
// Three terms are OR'd: the bands this frame drew, the bands the page's
// own frame drew (double buffering: the page being written holds the frame
// from two ago), and the bands whose contents changed since that page was
// last written. Without the third a picture drawn once and then left alone
// lands in one page only, and the console shows it on alternate fields.
int LP_BandPlan(int page, unsigned band, unsigned *lo, unsigned *hi);

// The page holds this frame now: record what it drew, join those spans to
// the other page's record, and open the record for the next frame.
void LP_BandPublish(int page);

#endif
