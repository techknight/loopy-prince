// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The band bookkeeping for the blit. lp_band.h says why it is not in
// lp_video.c. From SimCity's lp_band.c, where the comments below were
// written; the finding about the second page is the sibling ports'.
//

#include "lp_band.h"

//
// This frame's spans, per band. `lo >= hi` means the band was not drawn, so
// the spans are also the mask -- there was a `blit_mask` beside these and a
// `page_mask` beside the records, and once the spans went in neither was ever
// read again. `LP_BandPlan()` says why a bit must not be read as well as a
// span: it would force a whole 2 KB band wherever the page had drawn
// anything, which is the span optimisation undone.
//
static uint16_t blit_lo[FB_BANDS], blit_hi[FB_BANDS];

//
// **What has been drawn since each page was last written**, per band -- not
// what the page holds, which is what this used to be and is the difference
// the whole of `LP_BandPublish()` turns on.
//
static uint16_t page_lo[2][FB_BANDS], page_hi[2][FB_BANDS];

static uint32_t page_pending[2] = { BLIT_ALL, BLIT_ALL };

void LP_FbTouchAll(void)
{
	unsigned b;

	page_pending[0] = BLIT_ALL;
	page_pending[1] = BLIT_ALL;
	for (b = 0; b < FB_BANDS; ++b) {
		blit_lo[b] = 0;
		blit_hi[b] = POP_SCREEN_W;
	}
}

void LP_FbTouch(int x, int y, int w, int h)
{
	int x1 = x + w, y1 = y + h;
	unsigned b, b0, b1;

	if (x < 0) {
		x = 0;
	}
	if (y < 0) {
		y = 0;
	}
	if (x1 > POP_SCREEN_W) {
		x1 = POP_SCREEN_W;
	}
	if (y1 > POP_SCREEN_H) {
		y1 = POP_SCREEN_H;
	}
	if (x >= x1 || y >= y1) {
		return;
	}

	b0 = (unsigned) y / FB_BAND;
	b1 = (unsigned) (y1 - 1) / FB_BAND;
	for (b = b0; b <= b1; ++b) {
		if ((uint16_t) x < blit_lo[b]) {
			blit_lo[b] = (uint16_t) x;
		}
		if ((uint16_t) x1 > blit_hi[b]) {
			blit_hi[b] = (uint16_t) x1;
		}
	}
}

int LP_BandPlan(int page, unsigned band, unsigned *lo, unsigned *hi)
{
	unsigned l, h;

	if (page_pending[page] & (1u << band)) {
		*lo = 0;
		*hi = POP_SCREEN_W;
		return 1;
	}

	//
	// **The hull of what this frame drew and what the page's own frame
	// drew**, which is also the test for whether to send the band at all:
	// a band neither of them touched has an empty hull.
	//
	// **The span is the whole of it, and there is no bit beside it.**
	// There used to be a `page_mask` here as well, and reading it would
	// force a whole 2 KB band wherever the page had drawn anything --
	// which is the span optimisation undone. It was never read, and it is
	// gone.
	//
	l = blit_lo[band];
	h = blit_hi[band];
	if (page_lo[page][band] < l) {
		l = page_lo[page][band];
	}
	if (page_hi[page][band] > h) {
		h = page_hi[page][band];
	}
	if (l >= h) {
		return 0;
	}

	// The DMAC moves 16-bit units, so both edges are even.
	*lo = l & ~1u;
	*hi = (h + 1u) & ~1u;
	return 1;
}

void LP_BandPublish(int page)
{
	int other = page ^ 1;
	unsigned band;

	//
	// **This frame's spans join the OTHER page's record too.** That page
	// has not seen these writes either, and a picture drawn once and then
	// left alone would otherwise land in one page only -- the sibling saw
	// exactly that on a console, a card showing on alternate fields, and
	// its first version had rested on the assumption that the next
	// frame's redraw would cover it. Prince of Persia redraws a room once and
	// then only its movers, so that assumption is even less true here.
	//
	//
	// **And this page's own record is cleared, not set to what it just
	// sent.**
	//
	// It used to be `page_lo[page] = blit_lo`, which reads as "record
	// what this page holds" -- and `LP_BandPlan()` treats the record as
	// what the page is *owed*. Those are opposite meanings, and with the
	// first one every span was sent to every page **twice**: once when it
	// was drawn, and again two frames later out of the page's own record.
	//
	// `host/t_blitband.c` found it on the first run of the gate this file
	// was extracted for, and holds both halves of it: a model of the two
	// pages over four hundred frames says the reduction sends enough, and
	// the byte count says it sends less: **2,109 KB to 1,363** over the
	// same frames, a third of the bus traffic gone.
	//
	for (band = 0; band < FB_BANDS; ++band) {
		if (blit_lo[band] < page_lo[other][band]) {
			page_lo[other][band] = blit_lo[band];
		}
		if (blit_hi[band] > page_hi[other][band]) {
			page_hi[other][band] = blit_hi[band];
		}
		page_lo[page][band] = POP_SCREEN_W;
		page_hi[page][band] = 0;
		blit_lo[band] = POP_SCREEN_W;
		blit_hi[band] = 0;
	}
	page_pending[page] = 0;
}
