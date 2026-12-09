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
    'cheat_msgs':       (0x270, 32, 'u8', 'the cheat keys\' position messages: 0270 "R%d A%d B%d" (c: the rooms right, above, below), 027C "AL%d AR%d BL%d BR%d" (C: the diagonal rooms)', '1000:0809, 1000:07CA'),
    'msg_version':      (0x112, 24, 'u8', '"PRINCE OF PERSIA  V1.3" (Ctrl-V)', '1000:07A5'),
    'messages_ui':      (0xB1E, 0x90, 'u8', 'the key messages, NUL-terminated: 0B1E "SOUND ON", 0B28 "SOUND OFF", 0B32 "JOYSTICK UNAVAILABLE", 0B48 "JOYSTICK MODE", 0B56 "JOYSTICK NOT FOUND", 0B6A "KEYBOARD MODE", 0B78 "GAME PAUSED", 0B84 "Graphics mode not available.", 0BA2 "GAME SAVED"', '1000:05A1, 1000:07A5, 1000:1650, 1000:1F13'),
    'messages':         (0xA5A, 100, 'u8', 'the level and time messages, NUL-terminated printf formats: 0A5A "1 SECOND LEFT", 0A68 "%d SECONDS LEFT", 0A78 "%d MINUTES LEFT", 0A88 "TIME HAS EXPIRED!", 0A9A "LEVEL %d", 0AA4 "Press Button to Continue"', '1000:C5BC, 1000:C6BC, 1000:0AA3'),
    'cutscene_flames':  (0xED4, 36, 'u16', 'the six flickering pixels of the cutscene room: x, y, colour phase (1000:378B)', '1000:378B, 1000:3638'),
    'cutscene_flame_colours': (0xEF8, 5, 'u8', 'the flames\' colour cycle (1000:378B)', '1000:378B'),
    'hourglass_minutes': (0xEFE, 8, 'u16', 'minutes-left thresholds of the hourglass\'s sand level (1000:313D)', '1000:313D'),
    'sand_streams':     (0xF06, 12, 'u16', 'the two sand streams: x / 8 [2], x % 8 [2], first frame [2] (1000:316B)', '1000:316B'),
    'hof_rects':        (0xEA4, 6 * 8, 's16', 'the hall of fame\'s six text rects: top, left, bottom, right (1000:3803, 333A)', '1000:3803, 1000:333A'),
    'climb_ledge_img':  (0x297C, 16, 'u16', 'kid frame 0x89..0x90 (climbing) -> the ledge image drawn over him: the word table at DS:286A indexed by the frame, whose only entries used lie here between the error strings', '1000:BF06, 1000:52C5'),
    'spikes_left':      (0x287C, 10, 'u8', 'spikes state -> image (A981)', '1000:A981'),
    'spikes_fore':      (0x2886, 10, 'u8', 'spikes state -> foreground image (ADE1)', '1000:ADE1'),
    'gate_frames':      (0x2890, 8, 'u8', 'open gate bars frame (A69D)', '1000:A69D'),
    'gate_tops':        (0x2898, 8, 'u8', 'gate piece by remaining height (B883)', '1000:B883'),
    # The characters' position tables (kid.md).
    'row_tilebase':     (0x2386, 3 * 2, 'u16', 'row -> first tile index of the row (row*10)', '1000:9910, 1000:714E'),
    'y_rows_238c':      (0x238C, 5 * 2, 's16', 'row-1 .. row 3 -> y (-1, 62, 125, 188, 251)', '1000:C7A3'),
    'y_rows_2396':      (0x2396, 5 * 2, 's16', '(2, 65, 128, 191, 254)', ''),
    'dir_front':        (0x23A0, 2, 's8', 'direction (-1, 0) -> the column step in front (index dir + 1)', '1000:7C54, 1000:6D6F'),
    'dir_behind':       (0x23A2, 2, 's8', 'direction (-1, 0) -> the column step behind', '1000:7CAE'),
    'tbl_23a4':         (0x23A4, 2, 's16', '', ''),
    'y_rows_23a6':      (0x23A6, 4 * 2, 's16', '(3, 66, 129, 192)', ''),
    'tbl_23ae':         (0x23AE, 2, 's16', '(-8)', ''),
    'y_land':           (0x23B0, 4 * 2, 's16', 'row -> the y a character stands at (55, 118, 181; 244 for the row below the room, read while falling out: 1000:62A4)', '1000:3C12, 1000:552E, 1000:62A4'),
    'tbl_23b6':         (0x23B6, 2, 's16', '(244)', ''),
    'x_to_col':         (0x23B8, 256, 's8', 'x - 7 -> column (-5..14, 14 px each)', '1000:7538'),
    'x_in_col':         (0x24B8, 256, 'u8', 'x - 7 -> x within the column (0..13)', '1000:7538 -> [4814]'),
    'col_to_x':         (0x25B8, 20, 'u8', 'column + 5 -> left x of the column (58 + 14*col); read unsigned wherever it feeds an int (1000:55DD, 5939, 61C4, 5B32)', '1000:55DD, 1000:67EC, 1000:61C4 (as 25BD[col])'),
    'edge_x_25cc':      (0x25CC, 6, 's8', 'tile class (8117: 1 wall-ish, 2 0xD, 3 0x12, 4 0x14) -> edge offset, facing right', '1000:61C4'),
    'edge_x_25d2':      (0x25D2, 6, 's8', 'the same facing left', '1000:61C4'),
    'tbl_25d8':         (0x25D8, 8 * 2, 'u16', '(4, 8, .. 32)', ''),
    'guard_refresh':    (0x0FBC, 12 * 2, 'u16', 'guard skill -> [452C] on entering a room', '1000:47D4'),
    'sound_prio':       (0x2626, 58, 'u8', 'sound id -> priority, lower wins the frame', '1000:1480'),
    'sound_flag':       (0x2660, 58, 'u8', 'sound id -> plays even when its resource is not loaded', '1000:1480'),
    'loose_sound':      (0x2846, 128, 'u8', 'loose floor shake state (mod & 0x7F) -> plays the creak (1000:9852); the state runs past the 10-entry table into what follows, so the whole reach is kept', '1000:9852'),
    'loose_fallen_mod': (0x0256, 16, 'u8', 'level -> the modifier of the tile a fallen loose floor leaves (1000:98B5)', '1000:98B5'),
    'gate_speed':       (0x28C4, 9, 'u8', 'gate trob state 3..8 -> the closing speed per frame (1000:8F22)', '1000:8F22'),
    'leveldoor_speed':  (0x28CA, 8, 'u8', 'level door trob state -> the closing speed (1000:8FF1)', '1000:8FF1'),
    'gate_open_speed':  (0x28D2, 3, 's8', 'gate trob state 0..2 -> the opening step (1000:8F22)', '1000:8F22'),
    'sound_interrupt':  (0x25EC, 58, 'u8', 'sound id -> a new sound may cut it (1000:14BF)', '1000:14BF'),
    'guard_strike_prob':   (0x0F44, 12 * 2, 'u16', 'skill -> strike chance / 256 (1000:4673)', '1000:4673'),
    'guard_restrike_prob': (0x0F5C, 12 * 2, 'u16', 'skill -> strike again after a strike (1000:4673)', '1000:4673'),
    'guard_block_prob':    (0x0F74, 12 * 2, 'u16', 'skill -> block chance (1000:461D)', '1000:461D'),
    'guard_impblock_prob': (0x0F8C, 12 * 2, 'u16', 'skill -> block chance while the block timer runs (1000:461D)', '1000:461D'),
    'guard_advance_prob':  (0x0FA4, 12 * 2, 'u16', 'skill -> advance chance (1000:45F5)', '1000:45F5'),
    'guard_type_by_level': (0x0392, 16 * 2, 's16', 'level -> the guard set: 0 GUARD, 1 FAT, 2 SKEL, 3 VIZIER, 4 SHADOW, -1 none (load_level 1000:0E70, 1000:3C12)', '1000:0E70'),
    'shadow_l6':           (0x0FFC, 8, 'u8', 'the shadow record prefix on level 6 (1000:3B64)', '1000:3B64'),
    'shadow_l5':           (0x1004, 8, 'u8', 'level 5 (1000:3B64)', '1000:3B64'),
    'shadow_l12':          (0x100C, 8, 'u8', 'level 12 (1000:3B64, 1000:4B82)', '1000:3B64'),
    'shadow_script_l5':    (0x1014, 14 * 2, 's16', '(frame, move) pairs the level 5 shadow follows (1000:4A3F): 8 pairs, then what 4A3F reads past them up to its frame 0xFE (the demo script and the data after it)', '1000:4B1A'),
    'demo_script':         (0x1034, 92 * 2, 's16', '(frame, move) pairs of the attract demo (1000:7E9D): 25 pairs ending (233, -1), then what 4A3F reads past them up to its frame 0xFE (the surface DS:1098, the rect DS:10A8, the cutscene pointers DS:10B2: moves of 0 or none)', '1000:7E9D'),
    'guard_hp_by_skill':   (0x0FD4, 12 * 2, 'u16', 'skill -> hit points (1000:3B44)', '1000:3B44'),
    'guard_hp_by_level':   (0x0FEC, 16, 'u8', 'level -> hit points added (1000:3B44)', '1000:3B44'),
    'cutscene_for_level':  (0x10B2, 16 * 4, 'u16', 'level -> far pointer of the cutscene before it (as word pairs; 0 none)', '1000:4CCC'),
    'slot_faces_left':  (0x269A, 10, 'u8', 'image slot -> its pictures face left and flip to face right (list_add_sprite 1000:B206, list_draw_sprite 1000:B4D8)', '1000:B206'),
    'sword_table':      (0x1824, 64 * 3, 'u8', 'a frame definition sword index -> (image of slot 0, dx, dy) (1000:88F8)', '1000:88F8'),
    'y_rows_23a4':      (0x23A4, 5 * 2, 's16', 'row + 1 -> the clip top when the character stands under a floor (1000:8385)', '1000:8385'),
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
