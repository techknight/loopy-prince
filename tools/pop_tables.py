#!/usr/bin/env python3
# Prince of Persia for the Casio Loopy
# Copyright (C) 2026 Derek Quenneville
# SPDX-License-Identifier: GPL-2.0-or-later
"""The executable's data tables the port reproduces, read from DGROUP.

    from pop_tables import Tables
    t = Tables(files)            # t.get('tile_table') -> bytes, t.u16s('col_x') -> [..]

    python3 tools/pop_tables.py --dump            # every table as hex
    python3 tools/pop_tables.py --emit FILE       # C header (src/pop_gen/pop_tables.h)
    python3 tools/pop_tables.py --selftest        # check the golden

Each table is a DGROUP offset, a size and the routine that indexes it
(notes/docs/room_draw.md, levels.md; Ghidra addresses, base 0x1000).
DGROUP is the program's segment 0x1BA3 = image offset 0x1BA30 (disasm.md).
The bytes come from the user's executable at build time and are never
committed; test/golden/tables_sha1.txt pins their hash.
"""
import hashlib
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)

from pop_files import Files, FilesError  # noqa: E402
from pop_unpack import unpack  # noqa: E402

GOLDEN = os.path.join(REPO, 'test', 'golden', 'tables_sha1.txt')
DGROUP = 0x1BA30

# name: (DS offset, byte length, element ('u8'/'s8'/'u16'), what, cited by)
TABLES = {
    # levels.md
    'level_row_base':   (0x2386, 6, 'u16', 'row -> row*10, the tile index base', '1000:A3CA, 1000:C7A3'),
    'guard_type_by_level': (0x392, 32, 's16', 'level -> guard archive (0 GUARD .. 4 SHADOW, -1 none)', '1000:0E70'),
    'guard_palette_by_level': (0x3B2, 32, 's16', 'level -> palette index into PRINCE.DAT resource 20', '1000:0E70'),
    'level_type':       (0x256, 16, 'u8', 'level -> 0 dungeon, 1 palace ([10B0]+0x256)', '1000:0E70, 1000:A736'),
    # room_draw.md
    'col_x':            (0x25D8, 20, 'u16', 'column -> x in 8-pixel units', '1000:A487'),
    'tile_table':       (0x26AE, 31 * 12, 'u8', '12 bytes per tile type 0..30: +0 front image (AB5A), +2 y offset, +3 image A, +4 flag, +5 y of A, +6 palace extra, +7 below-left piece (A626), +8 lower piece (AA3D), +9 foreground image, +10 fore x, +11 fore y (ADE1)', '1000:A736 .. 1000:ADE1'),
    'loose_top':        (0x2822, 12, 'u8', 'loose floor state -> top image (AB5A)', '1000:AB5A, 1000:B0C2'),
    'loose_back':       (0x282E, 12, 'u8', 'loose floor state -> image (A981)', '1000:A981, 1000:B0C2'),
    'loose_front':      (0x283A, 12, 'u8', 'loose floor state -> image (AB04)', '1000:AB04'),
    'tbl_2846':         (0x2846, 12, 'u8', '(to read)', ''),
    'chomper_index':    (0x2852, 8, 'u8', 'chomper modifier 0..6 -> frame index', '1000:ABF7, 1000:ADE1'),
    'chomper_top':      (0x285A, 6, 'u8', 'frame -> image drawn at [4522]-chomper_y', '1000:ABF7'),
    'chomper_back':     (0x2860, 6, 'u8', 'frame -> image at [4522]', '1000:ABF7'),
    'chomper_y':        (0x2866, 6, 'u8', 'frame -> y offset', '1000:ABF7'),
    'chomper_fore':     (0x286C, 6, 'u8', 'frame -> foreground image', '1000:ADE1'),
    'spikes_back':      (0x2872, 10, 'u8', 'spikes state -> image (ABF7)', '1000:ABF7'),
    'spikes_left':      (0x287C, 10, 'u8', 'spikes state -> image (A981)', '1000:A981'),
    'spikes_fore':      (0x2886, 10, 'u8', 'spikes state -> foreground image (ADE1)', '1000:ADE1'),
    'gate_frames':      (0x2890, 8, 'u8', 'open gate bars frame (A69D)', '1000:A69D'),
    'gate_tops':        (0x2898, 8, 'u8', 'gate piece by remaining height (B883)', '1000:B883'),
    'tbl_28a0':         (0x28A0, 4, 'u8', 'left type 7/0xC palace image by modifier', '1000:A736'),
    'tbl_28a4':         (0x28A4, 4, 'u8', 'below-left type 7/0xC palace image by modifier', '1000:A626'),
    'empty_right':      (0x28A8, 4, 'u8', 'left type 0, modifier -> image', '1000:A736'),
    'empty_right_y':    (0x28AC, 4, 's8', 'left type 0, modifier -> y offset', '1000:A736'),
    'floor_right_var':  (0x28B0, 4, 'u8', 'left type 1, modifier -> variant image', '1000:A736'),
    'wall_lower':       (0x28B4, 4, 'u8', 'wall modifier -> slot-7 lower image (AA3D)', '1000:AA3D'),
    'wall_fore':        (0x28B8, 4, 'u8', 'wall modifier -> slot-7 foreground image (ADE1)', '1000:ADE1'),
    'potion_frames':    (0x28BC, 8, 'u8', 'potion modifier & 0xF -> image', '1000:ABF7'),
    'wall_rows_y':      (0x28FE, 10, 'u16', 'wall pattern piece -> y (AFDE)', '1000:AFDE'),
    'wall_rows_y2':     (0x2908, 12, 'u16', 'wall pattern piece -> y (B05A)', '1000:B05A'),
    'hud_x':            (0x25BD, 12, 'u8', 'column -> x for the start/guard position (4E1B)', '1000:4E1B'),
    # room_draw.md "Level patches"
    'patch_flags':      (0x186, 128, 'u8', 'group k applies to the level when [16*k + level] is set', '1000:15BF'),
    'patch_first':      (0x3DE, 8, 'u8', 'group k -> first replaced image (1-based)', '1000:15BF'),
    'patch_last':       (0x3E6, 8, 'u8', 'group k -> last replaced image', '1000:15BF'),
}


class Tables:
    def __init__(self, files):
        out, _ = unpack(files.exe())
        hdr = struct.unpack_from('<H', out, 8)[0] * 16
        self.image = out[hdr:]

    def get(self, name):
        off, n, _, _, _ = TABLES[name]
        return self.image[DGROUP + off:DGROUP + off + n]

    def u16s(self, name):
        b = self.get(name)
        return list(struct.unpack('<%dH' % (len(b) // 2), b))

    def s16s(self, name):
        b = self.get(name)
        return list(struct.unpack('<%dh' % (len(b) // 2), b))

    def s8s(self, name):
        return list(struct.unpack('<%db' % len(self.get(name)), self.get(name)))

    def digest(self):
        h = hashlib.sha1()
        for name in sorted(TABLES):
            h.update(name.encode() + self.get(name))
        return h.hexdigest()


def emit(t, path, stamp):
    """path is the .h; the definitions go to the .c beside it."""
    types = {'u16': 'uint16_t', 's16': 'int16_t', 's8': 'int8_t', 'u8': 'uint8_t'}
    h = [stamp, '#ifndef POP_TABLES_H', '#define POP_TABLES_H', '#include <stdint.h>', '']
    c = [stamp, '#include "pop_tables.h"', '']
    for name in TABLES:
        off, n, el, what, cite = TABLES[name]
        if el == 'u16':
            vals = [str(v) for v in t.u16s(name)]
        elif el == 's16':
            vals = [str(v) for v in t.s16s(name)]
        elif el == 's8':
            vals = [str(v) for v in t.s8s(name)]
        else:
            vals = [f'0x{v:02x}' for v in t.get(name)]
        h.append(f'/* DS:{off:04X}: {what} ({cite}) */')
        h.append(f'extern const {types[el]} pop_{name}[{len(vals)}];')
        c.append(f'const {types[el]} pop_{name}[{len(vals)}] = {{ ' + ', '.join(vals) + ' };')
    h.append('#endif')
    with open(path, 'w', encoding='utf-8', newline='\n') as fh:
        fh.write('\n'.join(h) + '\n')
    with open(path[:-2] + '.c', 'w', encoding='utf-8', newline='\n') as fh:
        fh.write('\n'.join(c) + '\n')


def main(argv):
    import argparse
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--dump', action='store_true')
    ap.add_argument('--emit', metavar='FILE')
    ap.add_argument('--selftest', action='store_true')
    ap.add_argument('--write-golden', action='store_true')
    a = ap.parse_args(argv)
    try:
        t = Tables(Files.open())
    except FilesError as e:
        print(f'pop_tables: {e}', file=sys.stderr)
        return 2
    if a.dump:
        for name in TABLES:
            off, n, el, what, cite = TABLES[name]
            b = t.get(name)
            print(f'{name:22} DS:{off:04X} {n:4d}  {what}')
            for i in range(0, n, 24):
                print('    ' + ' '.join(f'{v:02x}' for v in b[i:i + 24]))
    if a.emit:
        stamp = 'DO NOT' + ' COMMIT: generated by tools/pop_tables.py from the executable.'
        emit(t, a.emit, '// ' + stamp)
        print(f'wrote {a.emit}')
    if a.selftest or a.write_golden:
        line = f'tables {t.digest()} ({len(TABLES)} tables)'
        if a.write_golden:
            with open(GOLDEN, 'w', encoding='utf-8', newline='\n') as fh:
                fh.write('# SHA-1 over the extracted data tables (tools/pop_tables.py)\n' + line + '\n')
            print(f'wrote {GOLDEN}')
        else:
            want = [l for l in open(GOLDEN, encoding='utf-8').read().splitlines() if l and not l.startswith('#')]
            if want != [line]:
                print(f'pop_tables selftest: FAIL\n  golden {want}\n  got    {line}')
                return 1
            print(f'pop_tables selftest: ok ({len(TABLES)} tables)')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
