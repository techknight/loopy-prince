#!/usr/bin/env python3
# Prince of Persia for the Casio Loopy
# Copyright (C) 2026 Derek Quenneville
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compose a room the way `room_draw 1000:A1F1` composes it.

    python3 tools/pop_room.py --png build/rooms LEVEL [ROOM ...]   # 320x200 PNGs
    python3 tools/pop_room.py --sheet build/rooms LEVEL             # every room of the level
    python3 tools/pop_room.py --selftest

A transliteration of the tile drawers (notes/docs/room_draw.md): the same
context variables, the same tables (tools/pop_tables.py, from DGROUP), the
same draw lists and blit modes (the VGA driver, 1CC8:6384 and 1CC8:619B),
on a 320x200 byte canvas of DAC indices.  Where the original queues an
entry this draws it in order (the full draw runs with `[3F0E]` set, so it
draws at once too).  Static rooms only: no characters, the objects at
their initial states, door states as loaded.

Not yet carried: the palace wall patterns (`1000:C7A3`'s VGA branch reads
working arrays that a routine not yet read fills), the level-15 quiz.
"""
import hashlib
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)

from pop_files import Files, FilesError  # noqa: E402
from pop_dat import Dat  # noqa: E402
from pop_gfx import Image, ImageSet, rgb6, write_png  # noqa: E402
from pop_levels import Level  # noqa: E402
from pop_tables import Tables  # noqa: E402

GOLDEN = os.path.join(REPO, 'test', 'golden', 'rooms_sha1.txt')

W, H = 320, 200


class Rand:
    """The C runtime's rand(): `prandom 1CC8:0406`, seed at DS:4280."""

    def __init__(self):
        self.seed = 0

    def __call__(self, n):
        self.seed = (self.seed * 214013 + 2531011) & 0xFFFFFFFF
        return ((self.seed >> 16) & 0xFFFF) % (n + 1)


class ImageTable:
    """One slot of DS:4534: images by 1-based index, with the bank the
    4bpp pixels get (chtab_load 1CC8:104A: bank = lowest set bit of the
    mask; vga_expand_4bpp 1CC8:77FC adds 16*bank to nonzero nibbles)."""

    def __init__(self, dat, base, bank):
        hdr = ImageSet(dat.resource(base))
        self.count = hdr.count
        self.palette = hdr.vga
        self.bank = bank
        self.images = {}
        for i in range(1, hdr.count + 1):
            self.images[i] = Image(dat.resource(base + i))

    def patch(self, dat, first, last, base=1200):
        """level_extra_images 1000:15BF / 1CC8:12E8: images first..last
        (1-based) replaced by resources base+i."""
        for i in range(first, last + 1):
            self.images[i] = Image(dat.resource(base + i))

    def pixels(self, index):
        img = self.images[index]
        if img.empty:
            return None
        return img


class Canvas:
    def __init__(self):
        self.px = bytearray(W * H)

    def blit(self, mode, x, y, img):
        """blit_by_mode 1000:B747 -> the VGA driver. y is the top."""
        if img is None or img.empty:
            return
        bank = 0
        rows = img.pixels
        for yy in range(img.h):
            py = y + yy
            if py < 0 or py >= H:
                continue
            row = rows[yy]
            base = py * W
            for xx in range(img.w):
                pxx = x + xx
                if pxx < 0 or pxx >= W:
                    continue
                v = row[xx]
                if img.bpp == 4 and v:
                    v += 16 * self._bank
                elif img.bpp == 1:
                    v = 0xFF if v else 0
                i = base + pxx
                m = mode
                if m < 4:
                    if m == 0:
                        self.px[i] = v
                    elif m == 1:
                        self.px[i] &= v
                    elif m == 2:
                        self.px[i] |= v
                    else:
                        self.px[i] ^= v
                elif m == 9:
                    if v:
                        self.px[i] = 0
                elif m == 0x10:
                    if v:
                        self.px[i] = v
                else:
                    # 1CC8:619B with colour = mode & 0xBF, its mode 0: the
                    # image's shape in that colour.
                    if v:
                        self.px[i] = m & 0xBF & 0xFF

    _bank = 0


class RoomDrawer:
    def __init__(self, files, level_no):
        self.files = files
        self.t = Tables(files)
        self.level_no = level_no
        self.level = Level(Dat(files, 'LEVELS.DAT').resource(2000 + level_no)).fixup(level_no)
        ltype = self.t.get('level_type')[level_no]
        self.palace = ltype != 0
        room_dat = Dat(files, 'VPALACE.DAT' if self.palace else 'VDUNGEON.DAT')
        # load_level 1000:0E70: slot 6 = set 200 with mask 0x20 (bank 5),
        # slot 7 = set 360 with mask 0x40 (bank 6); game_init_data
        # 1000:02FE: slot 1 = PRINCE.DAT set 150 with mask 8 (bank 3).
        self.slots = {
            6: ImageTable(room_dat, 200, 5),
            7: ImageTable(room_dat, 360, 6),
            1: ImageTable(Dat(files, 'PRINCE.DAT'), 150, 3),
        }
        # The level's patches into the room set (1000:15BF).
        flags = self.t.image[0x1BA30 + 0x186:0x1BA30 + 0x186 + 0x80]
        first = self.t.image[0x1BA30 + 0x3DE:0x1BA30 + 0x3DE + 8]
        last = self.t.image[0x1BA30 + 0x3E6:0x1BA30 + 0x3E6 + 8]
        for k in range(8):
            if flags[k * 16 + level_no]:
                self.slots[6].patch(room_dat, first[k], last[k])
        self.tile_table = self.t.get('tile_table')
        self.tables = {n: self.t.get(n) for n in ('loose_top', 'loose_back', 'loose_front', 'chomper_index',
                       'chomper_top', 'chomper_back', 'chomper_y', 'chomper_fore', 'spikes_back',
                       'spikes_left', 'spikes_fore', 'gate_frames', 'gate_tops', 'tbl_28a0',
                       'tbl_28a4', 'empty_right', 'empty_right_y', 'floor_right_var', 'wall_lower',
                       'wall_fore', 'potion_frames')}
        self.wall_rows_y = self.t.u16s('wall_rows_y')
        self.wall_rows_y2 = self.t.u16s('wall_rows_y2')
        self.col_x = self.t.u16s('col_x')
        self.rand = Rand()
        # The DAC as the game leaves it before a room draw: each set's
        # palette at its bank (1CC8:8572), entries 6 and 12 from
        # game_init_data (1000:02FE), the rest black.
        self.dac = [(0, 0, 0)] * 256
        for slot, tab in self.slots.items():
            for i, c in enumerate(tab.palette):
                self.dac[16 * tab.bank + i] = c
        self.dac[12] = (0x38, 0, 0x0C)
        self.dac[6] = (0x30, 0x26, 0x14)
        # Levels whose room palettes come from PRINCE.DAT resource 20
        # (load_level 1000:0E70: banks 5 and 6 from palettes k-1 and
        # type+k-1, 48 bytes each).
        k = self.t.s16s('guard_palette_by_level')[level_no]
        if k:
            pal20 = Dat(files, 'PRINCE.DAT').resource(20)
            for i in range(16):
                self.dac[80 + i] = tuple(pal20[(k - 1) * 48 + 3 * i:(k - 1) * 48 + 3 * i + 3])
                j = (1 if self.palace else 0) + k - 1
                self.dac[96 + i] = tuple(pal20[j * 48 + 3 * i:j * 48 + 3 * i + 3])

    # --- tile access (tile_get 1000:A3CA) --------------------------------

    def tile_get(self, default, row, col, room):
        if col == -1:
            t, m = self.left_cache[row]
        elif room == 0:
            return default, 0
        else:
            pos = row * 10 + col
            t = self.level.tiles[room][pos] & 0x1F
            m = self.level.mods[room][pos]
        if t == 6 and self.door_state(m) > 1:
            t = 5
        elif t == 0xF and self.door_state(m) > 1:
            t, m = 1, 0
        return t, m

    def door_state(self, mod):
        # 1000:95B3: door table 2 entry, low five bits (the initial table
        # as loaded; no events have run in a static room).
        return self.level.doors2[mod] & 0x1F

    # --- the draw lists ----------------------------------------------------

    def add(self, listname, mode, ybottom, xlo, xhi, image, slot):
        """list_add_back / fore (1000:B0E3 / B174): image is 1-based; an
        image of 0 adds nothing."""
        if image == 0:
            return
        tab = self.slots[slot]
        img = tab.pixels(image)
        if img is None:
            return
        y = ybottom - img.h + 1
        x = xhi * 8 + xlo
        self.lists[listname].append((mode, x, y, img, tab.bank))

    def hook(self, mode, ybottom, xlo, xhi, image, slot):
        """`[28F2]`: list_add_back unless a pass redirected it."""
        self.add(self.hook_list, mode, ybottom, xlo, xhi, image, slot)

    # --- one tile (tile_draw_all 1000:A293) ---------------------------------

    def tt(self, typ, field):
        return self.tile_table[typ * 12 + field]

    def tts(self, typ, field):
        v = self.tile_table[typ * 12 + field]
        return v - 256 if v >= 128 else v

    def draw_tile(self, top_row=False):
        c = self.ctx
        self.a5c6()
        self.a69d()
        self.a736()
        if not top_row:
            self.a981()
        self.aa3d(0)
        self.ab04()
        if not top_row:
            self.ab5a()
            self.abf7()
        self.ade1()

    def a606(self):
        return self.ctx['type'] in (0, 9, 0xC, 0x1A)

    def a626(self):
        c = self.ctx
        bt, bm = self.below[c['col']]          # [5B40] entry col
        if bt in (7, 0xC):
            if not self.palace:
                return
            img, slot = self.tables['tbl_28a4'][bm], 6
        elif bt == 0x14:
            img, slot = 2, 7
        else:
            img, slot = self.tt(bt, 7), 6
        self.add('back', 2, c['y2'], 0, c['xh'], img, slot)

    def a5c6(self):
        c = self.ctx
        if self.a606():
            self.a626()
            if self.tt(c['ltype'], 4) != 0:
                self.add('back', 9, self.tts(1, 5) + c['y'], 0, c['xh'], 0x2A, 6)

    def a69d(self):
        c = self.ctx
        bt, bm = self.below[c['col']]
        if c['type'] in (0, 9, 0xC) and bt == 4:
            self.add('back', 0x40, c['y2'], 0, c['xh'], 0x44, 6)
            m = min(bm, 0xBC)
            self.add('back', 2, c['y2'], 0, c['xh'], self.tables['gate_frames'][(m >> 2) % 8], 6)

    def a736(self):
        c = self.ctx
        if c['type'] == 0x14:
            return
        lt, lm = c['ltype'], c['lmod']
        if lt == 0:
            if lm > 3:
                return
            self.add('back', 2, self.s8(self.tables['empty_right_y'][lm]) + c['y'], 0, c['xh'],
                     self.tables['empty_right'][lm], 6)
            return
        if lt == 1:
            self.hook(0x10, self.tts(lt, 5) + c['y'], 0, c['xh'], 0x2A, 6)
            m = lm if lm <= 3 else 0
            if (self.palace and m == 1) or (not self.palace and m == 0):
                return
            self.add('back', 2, c['y'] - 0x14, 0, c['xh'], self.tables['floor_right_var'][m], 6)
            return
        if lt in (7, 0xC):
            if not self.palace:
                return
            self.add('back', 2, self.tts(lt, 5) + c['y'], 0, c['xh'], self.tables['tbl_28a0'][lm], 6)
            return
        if lt == 0x14:
            if self.palace and not (lm & 0x80):
                self.add('back', 0, c['y'] - 0x1B, 0, c['xh'] + 3, 0x54, 6)
            self.add('back', 2, self.tts(lt, 5) + c['y'], 0, c['xh'], 1, 7)
            return
        img = self.tt(lt, 3)
        if img != 0:
            if lt == 5:
                mode = 0x10
                if c['type'] in (0, 5):
                    img = 0x2A
            else:
                mode = 2
            self.add('back', mode, self.tts(lt, 5) + c['y'], 0, c['xh'], img, 6)
        if self.palace:
            self.add('back', 2, c['y'] - 0x1B, 0, c['xh'], self.tt(lt, 6), 6)
        if lt in (0x13, 0x1E):
            self.add('back', 0, c['y2'] - 0x1C, 0, c['xh'], 0x92, 6)

    @staticmethod
    def s8(v):
        return v - 256 if v >= 128 else v

    @staticmethod
    def a96c(m):
        return 5 if m & 0x80 else m

    @staticmethod
    def b0c2(m):
        if m & 0x80:
            m &= 0x7F
            if m > 10:
                m = 1
        return m

    def a981(self):
        c = self.ctx
        lt, lm = c['ltype'], c['lmod']
        if lt == 2:
            self.add('back', 0x10, c['y'] - 7, 0, c['xh'], self.tables['spikes_left'][self.a96c(lm)], 6)
        elif lt == 4:
            self.b883()
        elif lt == 0xB:
            self.add('back', 2, c['y2'] - 1, 0, c['xh'], self.tables['loose_back'][self.b0c2(lm)], 6)
        elif lt == 0x10:
            self.bdf5()
        elif lt in (0x13, 0x1E):
            if lm <= 8:
                self.add('back', 0, c['y'] - 0x28, 0, c['xh'] + 1, lm + 1, 1)

    def aa3d(self, force):
        c = self.ctx
        t, m = c['type'], c['mod']
        img, slot, mode = 0, 6, 0
        if t == 0xC:
            mode = 2
        elif t == 0x14:
            if not self.palace:
                img = self.tables['wall_lower'][m & 0x7F]
            slot = 7
        else:
            img = self.tt(t, 8)
        self.hook(mode, c['y2'], 0, c['xh'], img, slot)
        if slot == 7:
            self.c7a3(0, 0)

    def ab04(self):
        c = self.ctx
        if c['type'] == 0xB:
            img = self.tables['loose_front'][self.b0c2(c['mod'])]
            self.add('back', 0, c['y2'], 0, c['xh'], img, 6)
            self.add('fore', 0, c['y2'], 0, c['xh'], img, 6)

    def ab5a(self):
        c = self.ctx
        t = c['type']
        y = c['y']
        if c['ltype'] == 0x1A and t == 0xC:
            img = 6
            y += 3
        elif t == 0xB:
            img = self.tables['loose_top'][self.b0c2(c['mod'])]
        elif t == 0xF and c['ltype'] == 0 and not self.palace:
            img = 0x94
        else:
            img = self.tt(t, 0)
        self.hook(0x10, self.tts(t, 2) + y, 0, c['xh'], img, 6)

    def abf7(self):
        c = self.ctx
        t, m = c['type'], c['mod']
        if t == 2:
            self.hook(0x10, c['y'] - 2, 0, c['xh'], self.tables['spikes_back'][self.a96c(m)], 6)
        elif t == 0x12:
            i = self.tables['chomper_index'][min(m & 0x7F, 6)]
            self.add('back', 0x10, c['y'], 0, c['xh'], self.tables['chomper_back'][i], 6)
            if m & 0x80:
                self.add('back', 0x4C, c['y'] - 6, 4, c['xh'] + 1, i + 0x72, 6)
            self.add('back', 0x10, c['y'] - self.tables['chomper_y'][i], 0, c['xh'],
                     self.tables['chomper_top'][i], 6)
        elif t == 0x16:
            self.lists['sprite'].append(None)   # a sprite-list entry: the mirror? (to read)
        elif t == 0xA:
            hi = m & 0xE0
            raised, colour = 0, 12
            if hi == 0x40:
                raised = 1
            elif hi in (0x60, 0x80):
                raised, colour = 1, 10
            elif hi in (0xA0, 0xC0):
                colour = 9
            elif hi == 0:
                return
            self.add('back', 0x40, c['y'] - 4 * raised - 0xF, 1, c['xh'] + 3, 0x17, 1)
            self.add('fore', 0x40 + colour, c['y'] - 4 * raised - 0xF, 1, c['xh'] + 3,
                     self.tables['potion_frames'][m & 0xF], 1)

    def ade1(self):
        c = self.ctx
        t, m = c['type'], c['mod']
        if t == 2:
            self.add('fore', 0x10, c['y'] - 2, 0, c['xh'], self.tables['spikes_fore'][self.a96c(m)], 6)
            return
        if t == 0x12:
            i = self.tables['chomper_index'][min(m & 0x7F, 6)]
            self.add('fore', 0x10, c['y'], 0, c['xh'], self.tables['chomper_fore'][i], 6)
            if m & 0x80:
                self.add('fore', 0x4C, c['y'] - 6, 4, c['xh'] + 1, i + 0x77, 6)
            return
        if t == 0x14:
            if not self.palace:
                self.add('fore', 0, c['y'], 0, c['xh'], self.tables['wall_fore'][m & 0x7F], 7)
            self.c7a3(1, 1)
            return
        img = self.tt(t, 9)
        if img == 0:
            return
        if t == 0xA and 0x40 <= (m & 0xE0) < 0xA0:
            img = 0xD
        x = self.tts(t, 10) + c['xh']
        y = self.tts(t, 11) + c['y']
        if t == 0xA:
            if self.palace:
                img += 2
            self.add('fore', 6, y, 0, x, img, 1)
        elif (t == 3 and not self.palace) or 0x1A < t < 0x1E:
            self.add('fore', 0, y, 0, x, img, 6)
        else:
            self.add('fore', 0x10, y, 0, x, img, 6)

    # gates (1000:B85A, B883, B98A)
    def b85a(self):
        c = self.ctx
        c['507c'] = c['y2'] - 0x3E
        m = min(c['lmod'], 0xBC)
        c['4ea6'] = (m >> 2) + 1
        c['456a'] = c['y'] - c['4ea6']

    def b883(self):
        c = self.ctx
        self.b85a()
        if c['456a'] + 0xC < c['y']:
            self.add('back', 0, c['456a'], 0, c['xh'], 0x32, 6)
        else:
            self.add('back', 0, self.tts(4, 5) + c['y'], 0, c['xh'], self.tt(4, 3), 6)
            if self.a606():
                self.a626()
            self.aa3d(0)
            self.ab04()
            self.ab5a()
            self.add('back', 0x10, c['456a'] - 2, 0, c['xh'], 0x33, 6)
        y = c['456a'] - 0xC
        if y < 0xC0:
            while y >= 0 and y > 7 and c['507c'] < y - 7:
                self.add('back', 0, y, 0, c['xh'], 0x34, 6)
                y -= 8
            k = y - c['507c'] + 1
            if 0 < k < 9:
                self.add('back', 0, y, 0, c['xh'], self.tables['gate_tops'][y - c['507c']], 6)

    def bdf5(self):
        c = self.ctx
        y = c['y']
        y3 = y - 0xD
        self.add('back', 0, y3, 0, c['xh'] + 1, 99, 6)
        if self.level.start[0] != c['room'] and c['lmod'] != 0:
            self.add('back', 0, y - 0x11, 0, c['xh'] + 1, 0x90, 6)
        yy = y3 - (c['lmod'] & 3) - 0x30
        while True:
            self.add('back', 0, yy, 0, c['xh'] + 1, 0x21, 6)
            if y3 - c['lmod'] <= yy:
                break
            yy += 4
        self.add('back', 0, y - 0x40, 0, c['xh'] + 1, 0x22, 6)

    # The palace wall shades (1000:18FE, run on every room change in the
    # palace, 1000:0AA3): seeded with the room number, three rows of four
    # groups of eleven DAC indices 0x66+rand(3) (even groups) or
    # 0x61+rand(3) (odd), never repeating the previous entry.
    def wall_init(self, room):
        self.rand.seed = room & 0xFFFFFFFF
        self.rand(1)
        self.wall = [[[0] * 11 for _ in range(4)] for _ in range(3)]
        for row in range(3):
            for g in range(4):
                base = 0x66 if g % 2 == 0 else 0x61
                last = -1
                for i in range(11):
                    while True:
                        v = base + self.rand(3)
                        if v != last:
                            break
                    self.wall[row][g][i] = v
                    last = v

    def rect(self, colour, w, h, ybottom, xh, fore):
        """list_add_rect 1000:B320 -> list_draw_rect 1000:B7FC -> the VGA
        fill: x0 = xh*8, x1 = x0 + 8*w, y1 = ybottom + 1, y0 = y1 - h."""
        self.lists['fore' if fore else 'back'].append(('rect', colour, xh * 8, ybottom + 1 - h, xh * 8 + 8 * w, ybottom + 1))

    # walls (1000:C7A3)
    def c7a3(self, fore, full):
        c = self.ctx
        saved = self.hook_list
        self.hook_list = 'fore' if fore else 'back'
        self.rand.seed = (c['row'] * 10 + c['room'] + c['col']) & 0xFFFFFFFF
        r = self.rand
        r(1)                                    # the first draw is discarded
        if self.palace:
            w = self.wall[c['row']]
            col = c['col']
            if full:
                self.rect(w[0][col], 4, 0x14, c['y'] - 0x28, c['xh'], fore)
                self.rect(w[1][col], 2, 0x15, c['y'] - 0x13, c['xh'], fore)
                self.rect(w[1][col + 1], 2, 0x15, c['y'] - 0x13, c['xh'] + 2, fore)
                self.rect(w[2][col], 1, 0x13, c['y'], c['xh'], fore)
                self.rect(w[2][col + 1], 3, 0x13, c['y'], c['xh'] + 1, fore)
                self.hook(0x46, c['y'] - 0x35, 0, c['xh'] + 3, r(2) + 3, 7)
                self.hook(0x46, c['y'] - 0x22, 0, c['xh'], r(2) + 6, 7)
                self.hook(0x46, c['y'] - 0xD, 0, c['xh'], r(2) + 9, 7)
                self.hook(0x46, c['y'], 0, c['xh'], r(2) + 0xC, 7)
            self.rect(w[3][col], 4, 3, c['y2'], c['xh'], fore)
            self.hook(0x46, c['y2'], 0, c['xh'], r(2) + 0xF, 7)
            self.hook_list = saved
            return
        i6, i7, i8, i9 = r(1), r(4), r(1), r(4)
        m = c['mod'] & 0x7F
        if m == 3:
            if full:
                if r(4) == 0:
                    self.hook(0, c['y2'] - 0x2A, 0, c['xh'], 0xD, 7)
                self.hook(0x10, c['y2'] - 0x15, i7, c['xh'] + 1, i6 + 0xB, 7)
            self.hook(0x10, c['y2'], i9, c['xh'], i8 + 0xB, 7)
            if full:
                if r(4) == 0:
                    self.b05a(i7, r(3))
                if r(4) == 0:
                    self.afde(i9 - i8, i7 - i6, r(4))
        elif m == 0:
            if full and r(6) == 0:
                self.afde(i9 - i8, i7 - i6, r(1))
        elif m == 1:
            if full:
                if r(4) == 0:
                    self.hook(0, c['y2'] - 0x2A, 0, c['xh'], 0xD, 7)
                self.hook(0x10, c['y2'] - 0x15, i7, c['xh'] + 1, i6 + 0xB, 7)
                if r(4) == 0:
                    self.b05a(i7, r(3))
                if r(4) == 0:
                    self.afde(i9 - i8, i7 - i6, r(3))
        elif m == 2:
            if full:
                self.hook(0x10, c['y2'] - 0x15, i7, c['xh'] + 1, i6 + 0xB, 7)
            self.hook(0x10, c['y2'], i9, c['xh'], i8 + 0xB, 7)
            if full:
                if r(4) == 0:
                    self.b05a(i7, r(1) + 2)
                if r(4) == 0:
                    self.afde(i9 - i8, i7 - i6, r(4))
        self.hook_list = saved

    def afde(self, a, b, piece):
        c = self.ctx
        img = 0xF if piece % 2 else 0xE
        xlo = 0
        if piece > 3:
            xlo = a + 6
        elif piece > 1:
            xlo = b + 6
        xh = c['xh'] + (1 if piece in (2, 3) else 0)
        self.hook(0x10, c['y2'] - self.wall_rows_y[piece], xlo, xh, img, 7)

    def b05a(self, a, piece):
        c = self.ctx
        img = 0x11 if piece % 2 else 0x10
        xlo = 0x18 if piece < 2 else a - 3
        xh = c['xh'] + (1 if piece > 1 else 0)
        self.hook(0x10, c['y2'] - self.wall_rows_y2[piece], xlo, xh, img, 7)

    # --- the room (room_draw 1000:A1F1) ------------------------------------

    def row_below(self, row, room):
        """row_below_cache 1000:A52C -> entries col+1 = (type, mod) of the
        row below; entry 0 = the column left of it."""
        L = self.level
        if row == 2:
            r, rl, rr = L.links[room][3] if room else 0, 0, 0
            rl = L.links[room][3] and L.links[L.links[room][3]][0] if False else self.diag_dl
            brow = 0
        else:
            r = room
            rl = L.links[room][0] if room else 0
            brow = row + 1
        out = [None] * 11
        for i in range(1, 10):
            out[i] = self.tile_get(0, brow, i - 1, r)
        out[0] = self.tile_get(0x14, brow, 9, rl)
        out[10] = self.tile_get(0, brow, 9, r)      # column 9 (for col 10 lookups)
        return out

    def draw_room(self, room):
        L = self.level
        self.lists = {'back': [], 'fore': [], 'sprite': []}
        self.hook_list = 'back'
        if self.palace:
            self.wall_init(room)
        left = L.links[room][0]
        up = L.links[room][2]
        down = L.links[room][3]
        # room_neighbours 1000:A101: the diagonal below-left.
        self.diag_dl = L.links[down][0] if down else (L.links[left][3] if left else 0)
        # left_column_cache 1000:A4E6: the left room's column 9 per row.
        self.left_cache = [self.tile_get(0x14, r, 9, left) for r in range(3)]
        for row in (2, 1, 0):
            self.below = self.row_below(row, room)
            for col in range(10):
                self.ctx = self.context(row, col, room, row * 63 + 62, row * 63 + 65)
                self.draw_tile()
        # The room above's bottom row, at the top edge.
        if up:
            up_left = L.links[up][0]
            self.left_cache = [self.tile_get(0x14, r, 9, up_left) for r in range(3)]
            self.diag_dl = left
            self.below = self.row_below(2, up)
            for col in range(10):
                self.ctx = self.context(2, col, up, -1, 2)
                self.draw_tile(top_row=True)
        else:
            # room 0 above: tiles read as walls with the row-2 default of
            # floor... tile_get(room=0) gives the default: 0x14 (row 2
            # uses 1). tile_context 1000:A487 uses default 1 for row 2.
            self.left_cache = [(0x14, 0)] * 3
            self.diag_dl = left
            self.below = self.row_below(2, 0) if False else [(0, 0)] * 11
            for col in range(10):
                self.ctx = self.context(2, col, 0, -1, 2)
                self.draw_tile(top_row=True)
        canvas = Canvas()
        for listname in ('back', 'fore'):
            for e in self.lists[listname]:
                if e is None:
                    continue
                if e[0] == 'rect':
                    _, colour, x0, y0, x1, y1 = e
                    for yy in range(max(0, y0), min(H, y1)):
                        for xx in range(max(0, x0), min(W, x1)):
                            canvas.px[yy * W + xx] = colour
                    continue
                mode, x, y, img, bank = e
                canvas._bank = bank
                canvas.blit(mode, x, y, img)
        return canvas

    def context(self, row, col, room, y, y2):
        default = 1 if row == 2 else 0x14
        t, m = self.tile_get(default, row, col, room)
        lt, lm = self.tile_get(default, row, col - 1, room)
        return {'row': row, 'col': col, 'room': room, 'type': t, 'mod': m,
                'ltype': lt, 'lmod': lm, 'xh': self.col_x[col], 'y': y, 'y2': y2}

    # --- output ------------------------------------------------------------

    def rgb(self, canvas):
        rows = []
        for y in range(H):
            rows.append([rgb6(self.dac[canvas.px[y * W + x]]) for x in range(W)])
        return rows


def main(argv):
    import argparse
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--png', metavar='DIR')
    ap.add_argument('--sheet', metavar='DIR')
    ap.add_argument('--selftest', action='store_true')
    ap.add_argument('--write-golden', action='store_true')
    ap.add_argument('--bin', metavar='OUT', help='every room of LEVEL, squashed 4:5 to 256x200 bytes, '
                    'as pophost rooms writes them')
    ap.add_argument('args', nargs='*', type=int)
    a = ap.parse_args(argv)
    try:
        files = Files.open()
    except FilesError as e:
        print(f'pop_room: {e}', file=sys.stderr)
        return 2
    if a.bin:
        level_no = a.args[0]
        rd = RoomDrawer(files, level_no)
        keep = [x for x in range(W) if x % 5 != 4]
        with open(a.bin, 'wb') as fh:
            for r in rd.level.used_rooms():
                cv = rd.draw_room(r)
                out = bytearray()
                for y in range(H):
                    row = cv.px[y * W:(y + 1) * W]
                    out += bytes(row[x] for x in keep)
                fh.write(out)
        print(f'{a.bin}: level {level_no}, {len(list(rd.level.used_rooms()))} rooms')
        return 0
    if a.png or a.sheet:
        level_no = a.args[0]
        rd = RoomDrawer(files, level_no)
        rooms = a.args[1:] or list(rd.level.used_rooms())
        outdir = a.png or a.sheet
        os.makedirs(outdir, exist_ok=True)
        if a.png:
            for r in rooms:
                cv = rd.draw_room(r)
                path = os.path.join(outdir, f'l{level_no}_r{r}.png')
                write_png(path, W, H, rd.rgb(cv))
                print(path)
        else:
            cols = 4
            n = len(rooms)
            SW, SH = cols * (W + 4) + 4, ((n + cols - 1) // cols) * (H + 4) + 4
            grid = [[(255, 0, 255)] * SW for _ in range(SH)]
            for k, r in enumerate(rooms):
                cv = rd.draw_room(r)
                x0 = 4 + (k % cols) * (W + 4)
                y0 = 4 + (k // cols) * (H + 4)
                px = rd.rgb(cv)
                for y in range(H):
                    grid[y0 + y][x0:x0 + W] = px[y]
            path = os.path.join(outdir, f'l{level_no}_sheet.png')
            write_png(path, SW, SH, grid)
            print(path)
    if a.selftest or a.write_golden:
        lines = []
        for level_no in range(1, 15):
            rd = RoomDrawer(files, level_no)
            h = hashlib.sha1()
            for r in rd.level.used_rooms():
                h.update(bytes(rd.draw_room(r).px))
            lines.append(f'level {level_no} {h.hexdigest()}')
        if a.write_golden:
            with open(GOLDEN, 'w', encoding='utf-8', newline='\n') as fh:
                fh.write('# SHA-1 of every composed room per level (tools/pop_room.py)\n' + '\n'.join(lines) + '\n')
            print(f'wrote {GOLDEN}')
        else:
            want = [l for l in open(GOLDEN, encoding='utf-8').read().splitlines() if l and not l.startswith('#')]
            if want != lines:
                print('pop_room selftest: FAIL')
                for w_, g in zip(want, lines):
                    if w_ != g:
                        print(f'  golden {w_}\n  got    {g}')
                return 1
            print('pop_room selftest: ok (14 levels)')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
