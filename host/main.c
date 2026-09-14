// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The host harness: runs the hardware-free core natively.
//
//   pophost selftest              the checks scripts/check.sh runs (exit 0 = pass)
//   pophost rooms LEVEL OUT.bin   compose every room of LEVEL into OUT.bin
//                                 (256x200 bytes per room, in room order), for
//                                 tools/pop_room.py --bin to compare against
//
// The selftest covers the band planner (the one backend file built here)
// with a model of the two VRAM pages: after any pattern of touches and
// presents, every page the VDP could show must equal the frame composed
// for it.
//

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pop_screen.h"
#include "lp_band.h"
#ifdef POP_HAVE_GEN
#include "pop_room.h"
#include "pop_vars.h"
#include "pop_draw.h"
#endif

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
			memset(fb, (uint8_t) Rng(), sizeof fb);
			LP_FbTouchAll();
		} else if (kind < 5) {
			Paint((int) (Rng() % 300) - 20, (int) (Rng() % 230) - 15,
			      (int) (Rng() % 48) + 1, (int) (Rng() % 64) + 1,
			      (uint8_t) Rng());
		} else if (kind == 5) {
			Paint((int) (Rng() % 256), 0, 3, POP_SCREEN_H, (uint8_t) Rng());
		}
		Present(back);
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

#ifdef POP_HAVE_GEN
// The cart gets the image blob from the assembler include; the host
// reads the same bytes from the generated file.
int pophost_load_blob(void)
{
	static uint8_t *blob;
	FILE *fh = fopen("src/pop_gen/pop_gfx.bin", "rb");
	size_t n;

	if (!fh) {
		perror("src/pop_gen/pop_gfx.bin");
		return 0;
	}
	blob = malloc(POP_GFX_BLOB_SIZE);
	n = fread(blob, 1, POP_GFX_BLOB_SIZE, fh);
	fclose(fh);
	if (n != POP_GFX_BLOB_SIZE) {
		fprintf(stderr, "pop_gfx.bin: %zu bytes, expected %u\n", n, POP_GFX_BLOB_SIZE);
		return 0;
	}
	pop_gfx_blob = blob;
	return 1;
}

static int Rooms(int level, const char *out)
{
	rng_seeded = 1;                 // the game has called rand before any room is drawn

	FILE *fh;
	int r;

	if (!pophost_load_blob())
		return 1;
	fh = fopen(out, "wb");
	if (!fh) {
		perror(out);
		return 1;
	}
	pop_level_load(level);
	pop_level_slots();
	for (r = 1; r <= pop_level.rooms; ++r) {
		pop_room_draw(r, 1);
		fwrite(pop_canvas, 1, sizeof pop_canvas, fh);
	}
	fclose(fh);
	printf("rooms: level %d, %d rooms -> %s\n", level, pop_level.rooms, out);
	return 0;
}
#endif

// The core's sound hooks (pop_char.h): on the host nothing plays.
int sound_loaded(int id)  { (void) id; return 1; }
uint32_t rng_clock_seed(void) { return 0; }        // the host runs deterministic replays
void sound_volume(int v)  { (void) v; }
int pop_cutscene_key(void) { return 0; }
int pop_demo_key(void)     { return 0; }

// The storage: in memory for the run (no file on the host).
static uint8_t storage[2][256];
static int storage_len[2];

int pop_storage_read(int what, void *dst, int len)
{
	if (storage_len[what] != len)
		return 0;
	memcpy(dst, storage[what], (size_t) len);
	return 1;
}

void pop_storage_write(int what, const void *src, int len)
{
	memcpy(storage[what], src, (size_t) len);
	storage_len[what] = len;
}

int Trace(int level, int frames, const char *keyfile, const char *seed, const char *playing, const char *out);
int Cutscene(int frames, const char *seed, const char *playing, const char *out, int level, int minutes);

int main(int argc, char **argv)
{
	if (argc >= 2 && strcmp(argv[1], "selftest") == 0)
		return Selftest();
#ifdef POP_HAVE_GEN
	if (argc >= 4 && strcmp(argv[1], "rooms") == 0)
		return Rooms(atoi(argv[2]), argv[3]);
	// cutscene FRAMES [SEEDHEX] [ORIGINAL.frames] [FRAME.bin] [LEVEL] [MINUTES]:
	// the intro (level 0) or the scene before LEVEL, with MINUTES left
	if (argc >= 3 && strcmp(argv[1], "cutscene") == 0)
		return Cutscene(atoi(argv[2]), argc >= 4 ? argv[3] : NULL, argc >= 5 ? argv[4] : NULL,
		                argc >= 6 && strcmp(argv[5], "-") != 0 ? argv[5] : NULL,
		                argc >= 7 ? atoi(argv[6]) : 0, argc >= 8 ? atoi(argv[7]) : 60);
	if (argc >= 4 && strcmp(argv[1], "trace") == 0)
		return Trace(atoi(argv[2]), atoi(argv[3]), argc >= 5 ? argv[4] : NULL, argc >= 6 ? argv[5] : NULL, argc >= 7 ? argv[6] : NULL, argc >= 8 ? argv[7] : NULL);
#endif
	fprintf(stderr, "usage: pophost selftest | rooms LEVEL OUT.bin | trace LEVEL FRAMES [KEYS.txt] [SEEDHEX] [ORIGINAL.frames] [FRAME.bin]\n");
	return 2;
}
