#!/usr/bin/env python3
# Prince of Persia for the Casio Loopy
# Copyright (C) 2026 Derek Quenneville
# SPDX-License-Identifier: GPL-2.0-or-later
"""The levels, read the way PRINCE.EXE lays them out in memory.

    from pop_levels import Level
    lv = Level(dat.resource(2000 + n))
    lv.tiles[room][pos]          # rooms 1..24, pos 0..29 (three rows of ten)
    lv.mods[room][pos], lv.links[room] (left, right, up, down), lv.start, lv.guards

    python3 tools/pop_levels.py --dump [N ...]     # every room of the level(s) as text
    python3 tools/pop_levels.py --selftest         # decode all 16, check the golden
    python3 tools/pop_levels.py --write-golden
    python3 tools/pop_levels.py --emit FILE        # C header: the 16 records as bytes

The record (notes/docs/levels.md): `load_level 1000:1027` loads resource
2000 + level from LEVELS.DAT into DS:5174, 0x901 bytes.  Offsets are the
consumers' (Ghidra addresses, base segment 0x1000):

  +000  tiles      24 rooms x 30 bytes; `1000:BED8` sets the room's row at
                   0x5156 + 30*room for room 1..24 (a 1-based table whose
                   room 0 does not exist).  `1000:BA5A` reads the tile
                   type as the low five bits.
  +2D0  modifiers  24 x 30, likewise at 0x5426 + 30*room.
  +5A0  door table 1, 256 bytes (`1000:02FE` sets DS:4E58 = 0x5714)
  +6A0  door table 2, 256 bytes (DS:4E5A = 0x5814)
  +7A0  links      24 x 4 bytes at 0x5910 + 4*room: +0 left room, +1 right
                   room (`1000:BA03` and `1000:BA5A` use them to look at the
                   neighbouring room's tiles); +2, +3 the other two (up,
                   down: inferred, to confirm in the room-change code).
  +800  u8 number of rooms (`1000:BA03` loops 1..[0x5974])
  +840  start: room (0x59B4), tile position (0x59B5), direction byte
                   (0x59B6, inverted into DS:3F21) -- `1000:4E1B`
  +846  seven guard arrays of 24 bytes, indexed by the room number (entry 0 unused,
        room 24's entry is the next array's first byte, as 1000:3C12 reads them)
                   (`1000:3C12`): tile position at +846 (0x59BA; 30 =
                   none), +85E (0x59D2 -> DS:3F21), +876 (0x59EA ->
                   DS:3F1F), +88E (0x5A02), +8A6 skill (0x5A1A -> DS:4566,
                   clipped to 3 above 11), +8BE (0x5A32), +8D6 colour
                   (0x5A4A -> DS:5A7A, VGA guard palette).
  +8EE  unused to +900.

Tile and modifier meanings are R8's; this module keeps them as bytes.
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

GOLDEN = os.path.join(REPO, 'test', 'golden', 'levels_sha1.txt')
RECORD = 0x901
ROOMS = 24
TILES = 30


class LevelError(Exception):
    pass


class Level:
    def __init__(self, body):
        if len(body) > RECORD:
            raise LevelError(f'level record is {len(body)} bytes, more than {RECORD}')
        # dat_load_into takes up to 0x901 bytes; level 15's resource is
        # 2304, so the last byte stays whatever the buffer held (unused).
        self.short = RECORD - len(body)
        body = body + bytes(self.short)
        self.body = body
        self.tiles = {r: list(body[(r - 1) * TILES:r * TILES]) for r in range(1, ROOMS + 1)}
        self.mods = {r: list(body[0x2D0 + (r - 1) * TILES:0x2D0 + r * TILES]) for r in range(1, ROOMS + 1)}
        self.doors1 = body[0x5A0:0x6A0]
        self.doors2 = body[0x6A0:0x7A0]
        self.links = {r: tuple(body[0x7A0 + (r - 1) * 4:0x7A0 + r * 4]) for r in range(1, ROOMS + 1)}
        self.rooms = body[0x800]
        self.start = (body[0x840], body[0x841], body[0x842])
        names = ('pos', 'dir', 'f876', 'f88e', 'skill', 'f8be', 'colour')
        self.guards = {}
        for r in range(1, ROOMS + 1):
            self.guards[r] = {n: body[0x846 + k * 24 + r] for k, n in enumerate(names)}   # indexed by the room number (1000:3C12)
        self.tail = body[0x8EE:]

    def fixup(self, level_no):
        """level_fixup_all 1000:BA03 / level_fixup_tile 1000:BA5A, as run
        after loading: the modifiers the game keeps in memory.

        For every room 1..count and tile 0..29, by type (tile & 0x1F):
          4  (gate)      modifier 1 -> 0xBC, else 0
          10 (potion)    modifier <<= 5 (the kind moves to the top bits;
                         level 15's quiz potion is not reproduced)
          11             modifier = 0
          0x14 (wall)    modifier <<= 7, then bit 1 if the left neighbour
                         is a wall (the left room's tile pos+9 at column 0;
                         no room = wall) and bit 0 if the right neighbour is
        """
        for room in self.used_rooms():
            tiles = self.tiles[room]
            mods = self.mods[room]
            left, right = self.links[room][0], self.links[room][1]
            for pos in range(TILES):
                t = tiles[pos] & 0x1F
                if t == 4:
                    mods[pos] = 0xBC if mods[pos] == 1 else 0
                elif t == 10:
                    mods[pos] = (mods[pos] << 5) & 0xFF
                elif t == 11:
                    mods[pos] = 0
                elif t == 0x14:
                    m = (mods[pos] << 7) & 0xFF
                    if pos % 10 == 0:
                        lw = (self.tiles[left][pos + 9] & 0x1F) == 0x14 if left else True
                    else:
                        lw = (tiles[pos - 1] & 0x1F) == 0x14
                    if pos % 10 == 9:
                        rw = (self.tiles[right][pos - 9] & 0x1F) == 0x14 if right else True
                    else:
                        rw = (tiles[pos + 1] & 0x1F) == 0x14
                    if lw:
                        m |= 2
                    if rw:
                        m |= 1
                    mods[pos] = m
        return self

    def used_rooms(self):
        # The count byte exceeds 24 on some levels (25); the tables hold
        # 24 rooms, and 1000:BA03's loop over the count then touches the
        # modifiers as a 25th room's tiles -- harmless there, clamped here.
        return range(1, min(self.rooms, ROOMS) + 1)


def dump(n, lv):
    out = [f'level {n}: {lv.rooms} rooms, start room {lv.start[0]} pos {lv.start[1]} dir {lv.start[2]:#04x}']
    for r in lv.used_rooms():
        l, rt, u, d = lv.links[r]
        g = lv.guards[r]
        gtxt = (f'  guard pos {g["pos"]} dir {g["dir"]:#04x} skill {g["skill"]} colour {g["colour"]}'
                if g['pos'] < TILES else '')
        out.append(f'  room {r:2d}  links L{l:2d} R{rt:2d} U{u:2d} D{d:2d}{gtxt}')
        for row in range(3):
            t = lv.tiles[r][row * 10:row * 10 + 10]
            m = lv.mods[r][row * 10:row * 10 + 10]
            out.append('    ' + ' '.join(f'{v & 0x1F:02x}' + ('*' if v & 0xE0 else ' ') for v in t)
                       + '   ' + ' '.join(f'{v:02x}' for v in m))
    return '\n'.join(out)


def main(argv):
    import argparse
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--dump', action='store_true')
    ap.add_argument('--selftest', action='store_true')
    ap.add_argument('--write-golden', action='store_true')
    ap.add_argument('--emit', metavar='FILE')
    ap.add_argument('levels', nargs='*', type=int)
    a = ap.parse_args(argv)
    try:
        files = Files.open()
        dat = Dat(files, 'LEVELS.DAT')
    except FilesError as e:
        print(f'pop_levels: {e}', file=sys.stderr)
        return 2
    ids = dat.ids()
    levels = {}
    for rid in ids:
        try:
            levels[rid - 2000] = Level(dat.resource(rid))
        except LevelError as e:
            print(f'pop_levels: resource {rid}: {e}', file=sys.stderr)
            return 1
    if a.dump:
        for n in a.levels or sorted(levels):
            print(dump(n, levels[n]))
    if a.emit:
        stamp = '// DO NOT' + ' COMMIT: generated by tools/pop_levels.py from levels.dat.'
        lines = [stamp, '#ifndef POP_LEVELS_H', '#define POP_LEVELS_H', '#include <stdint.h>',
                 f'#define POP_LEVEL_COUNT {len(levels)}', f'#define POP_LEVEL_RECORD {RECORD}',
                 '/* levels 0..15 as loaded to DS:5174 (notes/docs/levels.md) */',
                 f'static const uint8_t pop_level_data[{len(levels)}][{RECORD}] = {{']
        for n in sorted(levels):
            b = levels[n].body
            lines.append('  { ' + ', '.join(f'0x{v:02x}' for v in b) + ' },')
        lines += ['};', '#endif']
        with open(a.emit, 'w', encoding='utf-8', newline='\n') as fh:
            fh.write('\n'.join(lines) + '\n')
        print(f'wrote {a.emit}')
    if a.selftest or a.write_golden:
        h = hashlib.sha1()
        for n in sorted(levels):
            h.update(struct.pack('<h', n) + levels[n].body)
        line = f'levels {h.hexdigest()} ({len(levels)} levels, rooms ' + \
               ','.join(str(levels[n].rooms) for n in sorted(levels)) + ')'
        if a.write_golden:
            with open(GOLDEN, 'w', encoding='utf-8', newline='\n') as fh:
                fh.write('# SHA-1 over the level records (tools/pop_levels.py)\n' + line + '\n')
            print(f'wrote {GOLDEN}')
        else:
            want = [l for l in open(GOLDEN, encoding='utf-8').read().splitlines() if l and not l.startswith('#')]
            if want != [line]:
                print(f'pop_levels selftest: FAIL\n  golden {want}\n  got    {line}')
                return 1
            print(f'pop_levels selftest: ok ({len(levels)} levels)')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
