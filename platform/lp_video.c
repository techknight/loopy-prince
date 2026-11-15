// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Casio Loopy video backend.
//
// The frame is composited into a plain byte array in work RAM and moved to
// VRAM by the on-chip DMAC, 8-row bands at a time and only the bands (and
// the span within them) that differ from what the page holds. Drawing
// straight into VRAM would mean read-modify-write over the VDP bus for
// every masked sprite pixel, far slower than main RAM even before the blit
// is counted -- the arrangement every sibling port converged on (SimCity's
// lp_video.c is the direct source of this file; Sopwith's DMA path is
// carried over unchanged).
//
// The bitmap layer has no base-address register. BM_MODE_8BPP_SHARED
// presents the whole 128 KB of bitmap VRAM as a 256x512 canvas, so two
// 200-row pages fit and a page flip is a single 16-bit write to
// BM_SCROLLY[0], made inside the blanking window.
//

#include <stdio.h>
#include <string.h>

#include "loopy.h"
#include "lp_platform.h"
#include "lp_band.h"
#include "lp_video.h"
#include "lp_proflog.h"

#include "pop_draw.h"

// The 200-row frame centred in the 224-line field.
#define PRESENT_Y ((224 - LP_FB_H) / 2)

// In shared mode VRAM reads as 256x512, i.e. two 256x256 pages of 0x10000
// bytes. A 200-row frame occupies the top of each.
#define VRAM_PAGE_STRIDE 0x10000
#define PAGE_SCROLLY(p)  ((p) ? 256 : 0)

// The frame under construction is the core's canvas itself: the game
// paints into it the original's way (peels and marked tiles, pop_draw.h)
// and reports every changed rectangle through pop_canvas_touch.
#define framebuffer pop_canvas
static int back_page;
static uint32_t frame_count;

// Bytes the blit has sent since boot. LoopyMSE prices a DMA transfer at
// zero cycles; the console charges by the byte (61,440 of them measured
// 8.1 ms on a Floopy Drive in the sibling port), so this is the number the
// profile reports.
static uint32_t stat_blit;

uint8_t *LP_Fb(void)
{
	return framebuffer;
}

uint32_t LP_FrameCount(void)
{
	return frame_count;
}

uint32_t LP_BlitBytes(void)
{
	return stat_blit;
}

// ---------------------------------------------------------------------------
// Palette
// ---------------------------------------------------------------------------

// Palette RAM is the VDP's memory, fetched for every visible pixel, and a
// CPU store landing during active display collides with that fetch: a
// one-frame row of random-coloured dots wherever the beam was, on hardware
// only (LoopyMSE models no bus contention). So the palette is staged here
// and published by LP_Present inside the blanking window, at the same flip
// that reveals the frame composed with it.
static uint16_t pal_shadow[256];
static uint32_t pal_dirty[8];        // one bit per slot

void LP_PalSet(unsigned slot, uint16_t rgb555)
{
	slot &= 0xFF;
	if (pal_shadow[slot] == rgb555)
		return;
	pal_shadow[slot] = rgb555;
	pal_dirty[slot >> 5] |= 1u << (slot & 31);
}

void LP_PalSetRange(unsigned slot, const uint16_t *rgb555, unsigned n)
{
	while (n--)
		LP_PalSet(slot++, *rgb555++);
}

static void PalPublish(void)
{
	unsigned w, b;

	for (w = 0; w < 8; ++w) {
		uint32_t m = pal_dirty[w];

		if (!m)
			continue;
		pal_dirty[w] = 0;
		for (b = 0; b < 32; ++b) {
			if (m & (1u << b)) {
				unsigned slot = w * 32 + b;

				VDP.PALETTE[slot] = pal_shadow[slot];
				// Index 0 is not a colour on the bitmap layer: a
				// zero pixel shows BACKDROP_A. Keep it equal to
				// slot 0 so the level palette's colour 0 is what
				// a zero pixel shows.
				if (slot == 0)
					VDP.BACKDROP_A = pal_shadow[0];
			}
		}
	}
}

// ---------------------------------------------------------------------------
// The blit
// ---------------------------------------------------------------------------

#ifdef LP_BLIT_CPU

// The escape hatch: if sound or input ever misbehave in a way that points
// at the DMAC, this isolates it in one flag. 16-bit units, because a band's
// span starts at an even column and not necessarily a multiple of four.
static void BlitRows(int page, unsigned off, unsigned words)
{
	const uint16_t *src = (const uint16_t *) (framebuffer + off);
	volatile uint16_t *dst = (volatile uint16_t *)
	    (&VDP.BITMAP_VRAM_8BIT[page * VRAM_PAGE_STRIDE] + off);

	while (words--) {
		*dst++ = *src++;
	}
}

static void BlitInit(void)
{
}

#else

// SH7021 on-chip DMAC, channel 0: DE (enable), 16-bit transfers to match
// the VDP's data bus, burst mode, auto-request, both addresses
// incrementing. Measured on the sibling ports at roughly 7.5 MB/s, about
// 3.6x the CPU copy. Bit 2 (interrupt enable) must stay clear -- LoopyMSE
// asserts on a DMA transfer with it set.
#define DMAC_CHCR_BLIT 0x5C19
#define DMAC_CHCR_TE   0x0002
#define DMA_SPIN_MAX   100000u

// One transfer. Burst mode holds the bus until the count expires, stalling
// the CPU so interrupts cannot land; a whole frame would be several missed
// ticks of the 500 Hz ITU1 handler that clocks both MIDI output and input
// sampling. Eight rows is 1024 words, roughly 0.27 ms, inside one tick.
static void BlitRows(int page, unsigned off, unsigned words)
{
	uint32_t spin = 0;

	DMAC_SAR0 = (uint32_t) (framebuffer + off);
	DMAC_DAR0 = (uint32_t)
	    (&VDP.BITMAP_VRAM_8BIT[page * VRAM_PAGE_STRIDE] + off);
	DMAC_TCR0 = (uint16_t) words;
	DMAC_CHCR0 = DMAC_CHCR_BLIT;   // writing DE=1 kicks the burst

	// Bounded: a DMAC that never raises TE would hang the console
	// outright, and a torn frame is a better failure than a dead one.
	while (!(DMAC_CHCR0 & DMAC_CHCR_TE) && spin < DMA_SPIN_MAX) {
		++spin;
	}
}

static void BlitInit(void)
{
	sys_setDmaEnabled(true);
}

#endif // LP_BLIT_CPU

// One band's rows into the page. `lo`/`hi` are already even and clipped.
static void BlitBand(int page, unsigned band, unsigned lo, unsigned hi)
{
	unsigned off = band * (FB_BAND * LP_FB_W);
	unsigned row;

	if (hi - lo >= BLIT_FULL_W) {
		stat_blit += FB_BAND * LP_FB_W;
		BlitRows(page, off, FB_BAND * (LP_FB_W / 2));
		return;
	}
	stat_blit += (hi - lo) * FB_BAND;
	for (row = 0; row < FB_BAND; ++row, off += LP_FB_W) {
		BlitRows(page, off + lo, (hi - lo) / 2);
	}
}

static void BlitToPage(int page)
{
	unsigned band;
	int all_of_it = 0;

#ifdef LP_BLIT_ALL
	// BLITALL=1: the whole-frame blit back, for an A/B against a build
	// that sends bands.
	all_of_it = 1;
#endif

	for (band = 0; band < FB_BANDS; ++band) {
		unsigned lo, hi;

#ifdef LP_PAGETEST_FAULT
		// PAGETEST=2: one band withheld on purpose, so the test below
		// is shown to be able to fail.
		if (band == 5) {
			continue;
		}
#endif
		if (all_of_it) {
			lo = 0;
			hi = LP_FB_W;
		} else if (!LP_BandPlan(page, band, &lo, &hi)) {
			continue;
		}
		BlitBand(page, band, lo, hi);
	}

	LP_BandPublish(page);
}

void LP_Present(void)
{
	uint32_t sr;

	// Build into the page the VDP is not scanning out. This deliberately
	// runs during active display; that is the point of having two pages.
	BlitToPage(back_page);

#ifdef LP_PAGETEST
	// PAGETEST=1: read one band of the page back per frame and compare it
	// with the framebuffer. A painter that forgets LP_FbTouch() leaves
	// stale pixels on the page and nothing else would notice. The first
	// disagreeing byte is reported once and the check disarms, so the
	// serial log holds the failure rather than a flood of it.
	{
		static unsigned probe;
		static int armed = 1;

		if (armed) {
			const volatile uint8_t *v =
			    &VDP.BITMAP_VRAM_8BIT[back_page * VRAM_PAGE_STRIDE];
			unsigned off = probe * (FB_BAND * LP_FB_W);
			unsigned i;

			for (i = 0; i < FB_BAND * LP_FB_W; ++i) {
				if (v[off + i] == framebuffer[off + i]) {
					continue;
				}
				printf("PAGETEST page %d band %u byte %u:"
				       " vram %02x fb %02x (row %u col %u)\r\n",
				       back_page, probe, i,
				       (unsigned) v[off + i],
				       (unsigned) framebuffer[off + i],
				       (off + i) / LP_FB_W,
				       (off + i) % LP_FB_W);
				armed = 0;
				break;
			}
			probe = (probe + 1u) % FB_BANDS;
		}
	}
#endif

	LP_ProfBlitDone();              // PROFLOG=1: the frame's work ends here

	// The frame sync that works on real hardware (the vblank IRQ1 does
	// not fire there). It also refreshes the BIOS's pad copy, and blocks
	// interrupts for stretches inside -- which is why the pad is sampled
	// from the ITU1 tick and not from here.
	bios_vsync();

	// Everything the VDP re-reads while drawing is published here, inside
	// the blanking window bios_vsync() just entered. Interrupts are held
	// off so the 2 ms tick cannot push the tail of the burst out into
	// active display; the whole publish is a few dozen 16-bit stores.
	sr = IrqBlock();

	PalPublish();

	// The flip. One 16-bit store: the VDP re-reads this register every
	// scanline and nothing latches it, so a write landing mid-frame is a
	// raster split rather than a flip. Writing BM_SCROLLY[0] alone keeps
	// it a 16-bit access -- the adjacent BM_SCROLLY[1] is precisely why
	// the VDP struct is volatile, so GCC cannot fold the pair into one
	// 32-bit store that the hardware decodes as a different operation.
	VDP.BM_SCROLLY[0] = PAGE_SCROLLY(back_page);

	IrqRestore(sr);

	back_page ^= 1;
	frame_count++;
}

// ---------------------------------------------------------------------------
// Init
// ---------------------------------------------------------------------------

// Bitmap VRAM's memory control (0x0C05E000; the Hardware Megadoc's
// BM_MEM_CTRL, bit 0 FBM): the VDP holds the CPU's wait one cycle shorter on
// every bitmap access. Measured on a console by Loopy Attorney's BENCH=mem
// (2026-10-26): a DMA from work RAM into the bitmap 4.4 cycles a word
// normally and 3.4 with it, and data written and read in either mode came
// back right; that port has run with it on since. The BIOS's own fast DMA
// list type sets it too. The blit is that DMA, so it costs about a fifth
// less. Set with the registers bios_vdpMode() may rewrite.
#define BM_MEM_FAST 1u

// An OAM entry parked off-screen in both axes: x = 384, y = 240. Real
// hardware powers up with OAM holding garbage -- 128 random sprites -- and
// the emulator clears it, which is exactly why leaving it alone looked
// fine there. Off-screen in Y as well as X matters for cost: the OBJ fetch
// budget is spent on Y coverage before any X culling. (LoopyDOOM's value,
// hardware-verified by the sibling ports.)
#define OAM_PARKED 0x00F00180u

//
// Everything `bios_vdpMode()` is known to disturb, in one place. That BIOS
// call reprograms the VDP and tramples whatever was written first (found
// on a console: BG_CTRL written before the call came back holding 16-pixel
// tiles). LoopyMSE does not model it. `BM_SCROLLY[0]` is deliberately
// absent: it is the page flip and LP_Present() writes it every frame.
//
void LP_VideoProgramRegs(void)
{
	VDP.BG_CTRL       = 0;
	VDP.OBJ_CTRL      = OBJ_FORMAT_4BPP;
	VDP.OBJ_SUBPAL[0] = 0;
	VDP.OBJ_SUBPAL[1] = 0;
	VDP.CHARBASE      = 0;

	VDP.BLEND         = BLEND_MATH;
	VDP.BM_SCROLLX[0] = 0;
	VDP.BM_SCREENX[0] = 0;
	VDP.BM_SCREENY[0] = PRESENT_Y;
	VDP.BM_WIDTH[0]   = LP_FB_W - 1;
	VDP.BM_HEIGHT[0]  = LP_FB_H - 1;
	VDP.BM_CTRL       = BM_MODE_8BPP_SHARED;
	// Must be explicit: the sub-palette selector offsets every index the
	// bitmap layer looks up.
	VDP.BM_SUBPAL     = BM_SUBPAL(0, 0, 0, 0);
	VDP.BM_COL_LATCH[0] = 0;
	VDP.UNK_5E000     = BM_MEM_FAST;

	VDP.SCREENPRIO = SCREEN_A_ENABLE | PRIORITY_BM_A | PRIORITY_BG0_A |
	                 PRIORITY_OBJ0_A;
	VDP.LAYER_CTRL = LAYER_SCREEN(LAYER_SCREEN_A, LAYER_SCREEN_A,
	                              LAYER_SCREEN_A, LAYER_SCREEN_A) |
	                 LAYER_ENABLE_BM0;
}

void LP_VideoInit(void)
{
	int i;

	memset(framebuffer, 0, sizeof framebuffer);
	memset(pal_shadow, 0, sizeof pal_shadow);
	for (i = 0; i < 8; i++)
		pal_dirty[i] = 0xFFFFFFFFu;     // publish the whole palette once

	// Blank the display while reprogramming it.
	VDP.SCREENPRIO = 0;
	VDP.BACKDROP_A = 0;
	VDP.BACKDROP_B = 0;

	// The BIOS wants a few fields with scanning off to detect the device.
	bios_vdpMode(CONTROL_MODE_NONE, 0);

	// Park every OAM slot (see OAM_PARKED).
	for (i = 0; i < (int) (sizeof VDP.OAM / sizeof VDP.OAM[0]); i++)
		VDP.OAM[i] = OAM_PARKED;

	// The mode before the registers (see LP_VideoProgramRegs). 224 lines:
	// the original's 200 rows sit centred with 12 blank rows above and
	// below.
	bios_vdpMode(CONTROL_MODE_GAMEPAD, VIDEO_HEIGHT_224P);

	LP_VideoProgramRegs();

	BlitInit();

	// Prime both pages so the first flip cannot expose uninitialised VRAM.
	LP_FbTouchAll();
	BlitToPage(0);
	BlitToPage(1);
	back_page = 1;
}
