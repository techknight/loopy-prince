#!/usr/bin/env python3
# Prince of Persia for the Casio Loopy
# Copyright (C) 2026 Derek Quenneville
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare an AUTOPILOT=1 cartridge's run with pophost trace's.

    python3 tools/autopilot_compare.py EMULATOR.log HOST.trace [--show N]

EMULATOR.log is LoopyMSE's standard output (it logs each write to the
trace register as "BM0_BUFFER_CTRL: XXXX"); the cartridge leaves a record
per game frame there (platform/lp_scene_game.c ApEmit): 0xFEED, the frame,
the kid's and the guard's record bytes 0..13, the hit points, the seed and
the drawn room. HOST.trace is pophost trace's output for the same keys and
seed (POP_TRACE_DUR=1, as the route was made). Prints the frames compared
and the first that differs, field by field; exit status 1 on a difference.
"""
import re
import sys

N_WORDS = 1 + 7 + 7 + 5      # after the marker


def rom_rows(path):
    words = []
    pat = re.compile(r'BM0_BUFFER_CTRL: ([0-9A-Fa-f]{4})')
    with open(path, encoding='utf-8', errors='replace') as fh:
        for line in fh:
            m = pat.search(line)
            if m:
                words.append(int(m.group(1), 16))
    rows = {}
    exit_after = None
    i = 0
    while i < len(words):
        if words[i] == 0xFEED and i + N_WORDS < len(words) + 1:
            w = words[i + 1:i + 1 + N_WORDS]
            if len(w) < N_WORDS:
                break
            f = w[0]
            kid = b''.join(x.to_bytes(2, 'big') for x in w[1:8])
            guard = b''.join(x.to_bytes(2, 'big') for x in w[8:15])
            hp = w[15] - 0x10000 if w[15] & 0x8000 else w[15]
            ghp = w[16] - 0x10000 if w[16] & 0x8000 else w[16]
            rows[f] = {'kid': kid.hex(), 'guard': guard.hex(), 'hp': hp, 'ghp': ghp,
                       'seed': '%04x%04x' % (w[17], w[18]), 'room': w[19]}
            i += 1 + N_WORDS
            continue
        if words[i] == 0xE417 and exit_after is None and rows:
            exit_after = max(rows)
        if words[i] == 0xBAD5:
            print('cartridge: the seed after the level start is not the script\'s')
        i += 1
    return rows, exit_after


def host_rows(path):
    rows = {}
    exit_at = None
    with open(path, encoding='utf-8') as fh:
        for line in fh:
            if line.startswith('exit at'):
                exit_at = int(line.split()[2].rstrip(':'))
                continue
            p = line.rstrip('\n').split(',')
            if not p[0].isdigit() or len(p) < 10:
                continue
            rows[int(p[0])] = {'kid': p[1][:28], 'guard': p[2][:28], 'hp': int(p[7]), 'ghp': int(p[8]),
                               'seed': p[9], 'room': int(p[3])}
    return rows, exit_at


FIELDS = ('frame', 'x', 'y', 'dir', 'col', 'row', 'action', 'fall_x', 'fall_y', 'room', 'repeat',
          'charid', 'sword', 'alive')


def explain(a, b):
    out = []
    for name in ('kid', 'guard'):
        if a[name] != b[name]:
            x, y = bytes.fromhex(a[name]), bytes.fromhex(b[name])
            out += [f'{name}.{FIELDS[k]} rom {x[k]} host {y[k]}' for k in range(14) if x[k] != y[k]]
    for name in ('hp', 'ghp', 'seed', 'room'):
        if a[name] != b[name]:
            out.append(f'{name} rom {a[name]} host {b[name]}')
    return '; '.join(out)


def main(argv):
    if len(argv) < 2:
        print(__doc__, file=sys.stderr)
        return 2
    rom, rom_exit = rom_rows(argv[0])
    host, host_exit = host_rows(argv[1])
    if not rom:
        print('no frame records in the emulator log')
        return 1
    common = sorted(set(rom) & set(host))
    print(f'cartridge: frames {min(rom)}..{max(rom)}' + (f', exit after {rom_exit}' if rom_exit else ', no exit'))
    print(f'host:      frames {min(host)}..{max(host)}' + (f', exit at {host_exit}' if host_exit else ', no exit'))
    for f in common:
        if rom[f] != host[f]:
            print(f'first difference at frame {f}: {explain(rom[f], host[f])}')
            return 1
    print(f'{len(common)} frames identical')
    if rom_exit != host_exit:
        # the end waits for the exit's tune (1000:5170 via pop_game.c), whose
        # length the host only models (POP_TRACE_DUR)
        print('the exits differ (the level ends when the exit tune does: sound timing)')
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
