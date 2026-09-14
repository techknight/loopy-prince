// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The host harness: runs the hardware-free core natively.
//
//   pophost selftest      the checks scripts/check.sh runs (exit 0 = pass)
//
// Commands are added as the milestones land (replay, lockstep, gallery
// dumps). For now the selftest covers the one backend file built here,
// the band planner, with a model of the two VRAM pages: after any pattern
// of touches and presents, every page the VDP could show must equal the
// frame that was composed for it.
//

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pop_screen.h"
#include "lp_band.h"

// ---------------------------------------------------------------------------
// Band planner model
// ---------------------------------------------------------------------------

static uint8_t fb[POP_SCREEN_W * POP_SCREEN_H];
static uint8_t page[2][POP_SCREEN_W * POP_SCREEN_H];
static uint8_t shown[2][POP_SCREEN_W * POP_SCREEN_H];  // what fb held when the page was last presented
static unsigned long bytes_sent;

static uint32_t rng_state = 0x12345678u;

static uint32_t Rng(void)
{
	rng_state ^= rng_state << 13;
	rng_state ^= rng_state >> 17;
	rng_state ^= rng_state << 5;
	return rng_state;
}

static void Paint(int x, int y, int w, int h, uint8_t c)
{
	int r, cc;

	for (r = y; r < y + h; ++r) {
		if (r < 0 || r >= POP_SCREEN_H)
			continue;
		for (cc = x; cc < x + w; ++cc) {
			if (cc < 0 || cc >= POP_SCREEN_W)
				continue;
			fb[r * POP_SCREEN_W + cc] = c;
		}
	}
	LP_FbTouch(x, y, w, h);
}

// The transfer LP_Present() makes, on the model's pages.
static void Present(int back)
{
	unsigned band;

	for (band = 0; band < FB_BANDS; ++band) {
		unsigned lo, hi, row;

		if (!LP_BandPlan(back, band, &lo, &hi))
			continue;
		if (lo & 1 || hi & 1 || lo >= hi || hi > POP_SCREEN_W) {
			printf("band %u: bad span %u..%u\n", band, lo, hi);
			exit(1);
		}
		if (hi - lo >= BLIT_FULL_W) {
			lo = 0;
			hi = POP_SCREEN_W;
		}
		for (row = 0; row < FB_BAND; ++row) {
			unsigned off = (band * FB_BAND + row) * POP_SCREEN_W;

			memcpy(page[back] + off + lo, fb + off + lo, hi - lo);
			bytes_sent += hi - lo;
		}
	}
	LP_BandPublish(back);
	memcpy(shown[back], fb, sizeof fb);
}

static int TestBands(void)
{
	int back = 1, frame, fails = 0;

	memset(fb, 0, sizeof fb);
	memset(page, 0xEE, sizeof page);      // "uninitialised VRAM"
	LP_FbTouchAll();
	Present(0);
	Present(1);

	for (frame = 0; frame < 400; ++frame) {
		unsigned kind = Rng() % 8;

		if (kind == 0) {
			// A room change: everything.
			memset(fb, (uint8_t) Rng(), sizeof fb);
			LP_FbTouchAll();
		} else if (kind < 5) {
			// A mover: a sprite-sized rectangle anywhere, including
			// off the edges.
			Paint((int) (Rng() % 300) - 20, (int) (Rng() % 230) - 15,
			      (int) (Rng() % 48) + 1, (int) (Rng() % 64) + 1,
			      (uint8_t) Rng());
		} else if (kind == 5) {
			// A thin thing crossing many bands.
			Paint((int) (Rng() % 256), 0, 3, POP_SCREEN_H, (uint8_t) Rng());
		}
		// kind 6, 7: nothing drawn this frame -- the page must still be
		// caught up on what the other page received.
		Present(back);
		// What the VDP shows now must be what was composed for it.
		if (memcmp(page[back], shown[back], sizeof fb) != 0) {
			printf("frame %d: page %d differs from the frame presented to it\n",
			       frame, back);
			++fails;
			if (fails > 5)
				break;
		}
		back ^= 1;
	}
	printf("bands: 400 frames, %lu bytes sent (%lu per frame), %s\n",
	       bytes_sent, bytes_sent / 402, fails ? "FAIL" : "ok");
	return fails == 0;
}

// ---------------------------------------------------------------------------

static int Selftest(void)
{
	int ok = 1;

	ok &= TestBands();
	printf("selftest: %s\n", ok ? "pass" : "FAIL");
	return ok ? 0 : 1;
}

int main(int argc, char **argv)
{
	if (argc >= 2 && strcmp(argv[1], "selftest") == 0)
		return Selftest();
	fprintf(stderr, "usage: pophost selftest\n");
	return 2;
}
