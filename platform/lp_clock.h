// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Free-running millisecond clock for the Casio Loopy build.
//

#ifndef __LP_CLOCK_H__
#define __LP_CLOCK_H__

#include <stdint.h>

// Start the hardware clock. Safe to call more than once.
void LP_ClockInit(void);

// Milliseconds since LP_ClockInit(). Counts real elapsed time whatever the
// CPU is doing, which is the whole point -- see lp_clock.c.
uint32_t LP_ClockMS(void);

// Raw compare-match ticks since LP_ClockInit(), in LP_CLOCK_TICK_MS units.
// LP_ClockMS() is this scaled; the unscaled count exists for the profiler,
// which accumulates deltas across many frames and only divides at the end.
uint32_t LP_ClockTicks(void);

// The same clock under the tick: ticks times the counts in a tick plus
// the live counter, in counts of F_CPU/8 (LP_CLOCK_FINE_HZ). For the
// profiler on the console only: LoopyMSE asserts on a 16-bit read of
// TCNT, and its 2 ms tick alone is aliased against the 16.67 ms field.
#define LP_CLOCK_FINE_HZ (F_CPU / 8)
uint32_t LP_ClockFine(void);

// Duration of one tick. Deliberately exposed rather than assumed: this is the
// resolution of every measurement taken through LP_ClockTicks().
#define LP_CLOCK_TICK_MS 2

// Interrupts per tick. Each interrupt sends one MIDI byte, so 2 runs the
// wire at 1000 bytes a second (1 ms a byte) while the tick, and everything
// timed in it, stays 2 ms. 1 is the 500 a second the port shipped with.
#ifndef LP_CLOCK_SUBTICKS
#define LP_CLOCK_SUBTICKS 2
#endif

// ITU4 compare-match handler. Referenced by the vector table in boot/.
void LP_ClockISR(void);

#endif
