// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Casio Loopy video backend: a 256x200 8bpp frame composed in work RAM,
// moved to the bitmap layer in 8-row bands by the DMAC, page-flipped in
// vblank. Structure and the band plan follow the sibling ports (SimCity's
// lp_video.c/lp_band.c, themselves from Shanghai, Puzzle Bobble and
// Sopwith); every hardware finding cited in those files applies here.
//

#ifndef LP_VIDEO_H
#define LP_VIDEO_H

#include <stdint.h>

#include "pop_screen.h"

#define LP_FB_W POP_SCREEN_W
#define LP_FB_H POP_SCREEN_H

void LP_VideoInit(void);

//
// Re-assert every VDP register `bios_vdpMode()` disturbs. That BIOS call
// reprograms the VDP over whatever was written before it (found on a
// console by the sibling ports; LoopyMSE models none of it).
//
void LP_VideoProgramRegs(void);

// The frame under construction: LP_FB_W * LP_FB_H bytes, one palette slot
// per pixel. It persists between frames so only changed regions need
// redrawing.
uint8_t *LP_Fb(void);

//
// Stage palette entries. Published by LP_Present() inside the blanking
// window: palette RAM is fetched for every visible pixel and a CPU store
// during active display collides with that fetch (a one-frame row of
// coloured dots on hardware; never in LoopyMSE).
//
void LP_PalSet(unsigned slot, uint16_t rgb555);
void LP_PalSetRange(unsigned slot, const uint16_t *rgb555, unsigned n);

//
// Say that a rectangle of the framebuffer was drawn into. Only the 8-row
// bands (and the horizontal span within them) that differ from what the
// VRAM page holds are sent; a painter that forgets this leaves stale
// pixels on screen, which PAGETEST=1 exists to catch. Clipping is done
// here. Declared in lp_band.h, restated here for readers.
//
void LP_FbTouch(int x, int y, int w, int h);
void LP_FbTouchAll(void);

// Blit the dirty bands to the back page, wait for vblank, publish the
// palette, flip.
void LP_Present(void);

// Frames presented since boot, and bytes the blit has sent (the console
// charges by the byte; LoopyMSE charges nothing).
uint32_t LP_FrameCount(void);
uint32_t LP_BlitBytes(void);

#endif
