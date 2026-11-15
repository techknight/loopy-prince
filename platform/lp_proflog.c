// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// PROFLOG=1: every game and cutscene frame's time, logged into the cart's
// SRAM after the game's own blocks (the save at 0, the hall of fame at
// 0x40; both end before 0x100), for a console session with no serial
// cable: play (FULLRUN=1 plays the whole game by itself), dump the SRAM,
// read it with tools/proflog.py. From Loopy Puzzle Bobble's PROFLOG.
//
// The clock is the 2 ms tick (LP_ClockTicks), so a build runs the same
// under LoopyMSE, which cannot emulate the fine counter, and the two logs
// compare directly. A frame starts right after a tick (its spin ends on
// one), so each time is its true length rounded down to the tick.
//
// What a frame is split into: core (the game's step: its logic and its
// drawing into the framebuffer), blit (the palette and the framebuffer's
// changed bands sent to the VDP) and the wait for the vertical blank,
// which together are its total; late when the frame ended past its
// deadline. Each segment (the title and demo, a level, a cutscene) sums
// its frames; each frame that drew a new room, ran late, or a level's
// load, is kept as an event. Marks hold the clock at moments: each press
// of A (two of them, with a stopwatch started and stopped on them, time
// the console's clock), the end of the run, the name entry.
//
// A log whose run reached its end is kept at the next boot (nothing more
// is logged then), so turning the console off and on again does not lose
// it before it is dumped.
//

#include <string.h>

#include "loopy.h"

#include "lp_platform.h"
#include "lp_clock.h"
#include "lp_video.h"
#include "lp_proflog.h"

#ifdef LP_PROFLOG

#define SRAM_BASE   ((volatile uint8_t *) 0x02000000)
#define LOG_OFF     0x0200u
#define LOG_END     0x2000u     // SRAMSIZE = 8K
#define LOG_VERSION 1

#define SEG_CAP     32
#define MARK_CAP    24

#define FLAG_DONE   1u          // the run reached its end
#define FLAG_DEATH  2u          // a level restarted

typedef struct {
	char magic[4];          // "PPLG"
	uint16_t version;
	uint16_t tick_us;       // the clock's tick: 2000
	uint16_t seg_cap, nseg;
	uint16_t evt_cap, nevt;
	uint16_t mark_cap, nmark;
	uint32_t evt_lost;      // events past the cap
	uint32_t flags;
	uint32_t now;           // the clock at the last write
} hdr_t;

typedef struct {
	uint16_t what, arg;
	uint32_t tick;
} mark_t;

// Total-time histogram edges, in ticks: 1..5 fields of 16.7 ms (5 is a
// game frame's budget), then 100 and 133 ms.
static const uint16_t hist_edge[7] = { 9, 17, 25, 34, 42, 50, 67 };

typedef struct {
	uint16_t kind, late, entries, spare;
	uint32_t frames;
	uint32_t first, last;   // the clock at its first and last frame's end
	uint32_t core, blit, total;     // sums of ticks
	uint32_t budget3;       // sum of the frames' budgets, thirds of a tick
	uint32_t bytes;         // blitted
	uint32_t hash;          // FULLRUN: the frames' records, FNV-1a
	uint16_t max_core, max_total;
	uint16_t hist[8];
} seg_t;

typedef struct {
	uint16_t kind;
	uint8_t flags;          // 1 a new room, 2 late, 4 a level's load
	uint8_t room;
	uint32_t frame;         // the segment's frame
	uint16_t core, blit, total, budget3;
} evt_t;

#define EVT_ROOM 1
#define EVT_LATE 2
#define EVT_LOAD 4

_Static_assert(sizeof(hdr_t) == 32, "hdr_t");
_Static_assert(sizeof(mark_t) == 8, "mark_t");
_Static_assert(sizeof(seg_t) == 64, "seg_t");
_Static_assert(sizeof(evt_t) == 16, "evt_t");

#define MARK_OFF (LOG_OFF + sizeof(hdr_t))
#define SEG_OFF  (MARK_OFF + MARK_CAP * sizeof(mark_t))
#define EVT_OFF  (SEG_OFF + SEG_CAP * sizeof(seg_t))
#define EVT_CAP  ((LOG_END - EVT_OFF) / sizeof(evt_t))

static int on;
static hdr_t hdr;
static seg_t seg[SEG_CAP];
static uint32_t t0, tcore, tblit, bytes0;
static uint32_t hash = 2166136261u;
static int last_kind = -1, last_room = -1;

static void Put(uint32_t off, const void *src, unsigned n)
{
	const uint8_t *p = (const uint8_t *) src;

	while (n--)
		SRAM_BASE[off++] = *p++;
}

static void PutHdr(void)
{
	hdr.now = LP_ClockTicks();
	Put(LOG_OFF, &hdr, sizeof hdr);
}

void LP_ProfLogInit(void)
{
	hdr_t old;
	uint8_t *p = (uint8_t *) &old;
	unsigned i;

	for (i = 0; i < sizeof old; ++i)
		p[i] = SRAM_BASE[LOG_OFF + i];
	if (memcmp(old.magic, "PPLG", 4) == 0 && (old.flags & FLAG_DONE))
		return;                 // a finished run's log: kept for the dump
	for (i = LOG_OFF; i < LOG_END; ++i)
		SRAM_BASE[i] = 0;
	memcpy(hdr.magic, "PPLG", 4);
	hdr.version = LOG_VERSION;
	hdr.tick_us = LP_CLOCK_TICK_MS * 1000;
	hdr.seg_cap = SEG_CAP;
	hdr.evt_cap = (uint16_t) EVT_CAP;
	hdr.mark_cap = MARK_CAP;
	PutHdr();
	on = 1;
}

void LP_ProfFrameStart(void)
{
	t0 = LP_ClockTicks();
	tcore = tblit = 0;
	bytes0 = LP_BlitBytes();
}

void LP_ProfFrameCore(void)
{
	tcore = LP_ClockTicks();
}

void LP_ProfBlitDone(void)
{
	if (tblit == 0)
		tblit = LP_ClockTicks();
}

void LP_ProfHash(uint16_t w)
{
	hash = (hash ^ (w >> 8)) * 16777619u;
	hash = (hash ^ (w & 0xFF)) * 16777619u;
}

static seg_t *Seg(int kind)
{
	unsigned i;

	for (i = 0; i < hdr.nseg; ++i)
		if (seg[i].kind == kind)
			return &seg[i];
	if (hdr.nseg == SEG_CAP)
		return 0;
	seg[hdr.nseg].kind = (uint16_t) kind;
	seg[hdr.nseg].hash = 2166136261u;
	return &seg[hdr.nseg++];
}

static uint16_t Clamp16(uint32_t v)
{
	return v > 0xFFFF ? 0xFFFF : (uint16_t) v;
}

static void Event(int kind, int flags, int room, uint32_t frame,
                  uint32_t core, uint32_t blit, uint32_t total, uint32_t budget3)
{
	evt_t e;

	if (hdr.nevt >= EVT_CAP) {
		++hdr.evt_lost;
		return;
	}
	e.kind = (uint16_t) kind;
	e.flags = (uint8_t) flags;
	e.room = (uint8_t) room;
	e.frame = frame;
	e.core = Clamp16(core);
	e.blit = Clamp16(blit);
	e.total = Clamp16(total);
	e.budget3 = Clamp16(budget3);
	Put(EVT_OFF + hdr.nevt * sizeof e, &e, sizeof e);
	++hdr.nevt;
}

void LP_ProfFrameEnd(int kind, int room, uint32_t deadline3, uint32_t budget3)
{
	uint32_t t3 = LP_ClockTicks();
	uint32_t core, blit, total;
	int late, entry, flags, b;
	seg_t *s;

	if (!on)
		return;
	if (tcore == 0)
		tcore = tblit ? tblit : t3;
	if (tblit == 0)
		tblit = tcore;
	core = tcore - t0;
	blit = tblit - tcore;
	total = t3 - t0;
	late = (int32_t) (t3 * 3u - deadline3) > 0;
	entry = kind == last_kind && room != last_room;
	last_kind = kind;
	last_room = room;

	s = Seg(kind);
	if (!s)
		return;
	if (s->frames == 0)
		s->first = t3;
	s->last = t3;
	++s->frames;
	s->late += (uint16_t) late;
	s->entries += (uint16_t) entry;
	s->core += core;
	s->blit += blit;
	s->total += total;
	s->budget3 += budget3;
	s->bytes += LP_BlitBytes() - bytes0;
	s->hash = (s->hash ^ hash) * 16777619u;
	hash = 2166136261u;
	if (core > s->max_core)
		s->max_core = Clamp16(core);
	if (total > s->max_total)
		s->max_total = Clamp16(total);
	for (b = 0; b < 7 && total >= hist_edge[b]; ++b)
		;
	if (s->hist[b] != 0xFFFF)
		++s->hist[b];

	flags = (entry ? EVT_ROOM : 0) | (late ? EVT_LATE : 0);
	if (flags)
		Event(kind, flags, room, s->frames, core, blit, total, budget3);
	Put(SEG_OFF + (uint32_t) (s - seg) * sizeof *s, s, sizeof *s);
	PutHdr();
}

// A level's load (pop_level_begin: its rooms' set-up and the first room's
// drawing), from t (the clock before it) to now.
void LP_ProfLoad(int kind, uint32_t t)
{
	if (!on)
		return;
	Event(kind, EVT_LOAD, 0, 0, LP_ClockTicks() - t, 0, LP_ClockTicks() - t, 0);
	last_kind = -1;
	PutHdr();
}

static void Mark(int what, int arg)
{
	mark_t m;

	if (!on || hdr.nmark >= MARK_CAP)
		return;
	m.what = (uint16_t) what;
	m.arg = (uint16_t) arg;
	m.tick = LP_ClockTicks();
	Put(MARK_OFF + hdr.nmark * sizeof m, &m, sizeof m);
	++hdr.nmark;
	if (what == LP_PROF_MARK_END)
		hdr.flags |= FLAG_DONE;
	if (what == LP_PROF_MARK_DEATH)
		hdr.flags |= FLAG_DEATH;
	PutHdr();
}

void LP_ProfMark(int what, int arg)
{
	uint32_t sr = IrqBlock();

	Mark(what, arg);
	IrqRestore(sr);
}

// From the pad sampler, inside the clock's interrupt (lp_input.c).
void LP_ProfMarkIsr(int what)
{
	Mark(what, 0);
}

#endif // LP_PROFLOG
