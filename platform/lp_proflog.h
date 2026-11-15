// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// PROFLOG=1: frame times logged into the cart's SRAM, for a console
// session with no serial cable (platform/lp_proflog.c; read the dump
// with tools/proflog.py). Every call is a no-op in other builds.
//

#ifndef LP_PROFLOG_H
#define LP_PROFLOG_H

#include <stdint.h>

// Segment kinds: the title and its demo, a level, a cutscene.
#define LP_PROF_TITLE      0
#define LP_PROF_SCENE(n)   (0x20 + (n))

// Marks: the clock at a moment worth knowing.
#define LP_PROF_MARK_PRESS 1    // A pressed (the stopwatch marks; lp_input.c)
#define LP_PROF_MARK_END   2    // the whole game played (FULLRUN: the ending starts)
#define LP_PROF_MARK_NAME  3    // the hall of fame's name entry is up
#define LP_PROF_MARK_DEATH 4    // a level restarted (FULLRUN: the script lost); arg: the level

#ifdef LP_PROFLOG
void LP_ProfLogInit(void);
void LP_ProfFrameStart(void);
void LP_ProfFrameCore(void);
void LP_ProfBlitDone(void);
void LP_ProfFrameEnd(int kind, int room, uint32_t deadline3, uint32_t budget3);
void LP_ProfLoad(int kind, uint32_t t0);
void LP_ProfHash(uint16_t w);
void LP_ProfMark(int what, int arg);
void LP_ProfMarkIsr(int what);
#else
#define LP_ProfLogInit()                ((void) 0)
#define LP_ProfFrameStart()             ((void) 0)
#define LP_ProfFrameCore()              ((void) 0)
#define LP_ProfBlitDone()               ((void) 0)
#define LP_ProfFrameEnd(k, r, d, b)     ((void) 0)
#define LP_ProfLoad(k, t)               ((void) 0)
#define LP_ProfHash(w)                  ((void) 0)
#define LP_ProfMark(w, a)               ((void) 0)
#define LP_ProfMarkIsr(w)               ((void) 0)
#endif

#endif
