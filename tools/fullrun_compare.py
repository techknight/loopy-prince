#!/usr/bin/env python3
# Prince of Persia for the Casio Loopy
# Copyright (C) 2026 Derek Quenneville
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare a FULLRUN=1 cartridge's run (LoopyMSE --verbose log) with pophost
playing each level's keys: level by level, the cartridge's records (after
each 0x1E7E LEVEL marker) against HOSTDIR/run_lN.txt.

    python3 tools/fullrun_compare.py LOG HOSTDIR

The kid's and the guard's "repeat" bytes are left out (they show how a
level was started: pophost starts each level as "prince improved" does),
and so are the hit points of levels 13 and 14 (the game carries level 12's
into 13; pophost starts 13 afresh). 0xBAD5 after a level's marker means the
cartridge's seed was not the original's there and was replaced.
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from autopilot_compare import host_rows, explain, N_WORDS  # noqa: E402


def levels(path):
    words = []
    pat = re.compile(r'BM0_BUFFER_CTRL: ([0-9A-Fa-f]{4})')
    with open(path, encoding='utf-8', errors='replace') as fh:
        for line in fh:
            m = pat.search(line)
            if m:
                words.append(int(m.group(1), 16))
    out = {}
    cur = None
    over = False
    i = 0
    while i < len(words):
        w = words[i]
        if w == 0xFEED and i + N_WORDS < len(words) + 1 and cur is not None:
            r = words[i + 1:i + 1 + N_WORDS]
            if len(r) < N_WORDS:
                break
            kid = b''.join(x.to_bytes(2, 'big') for x in r[1:8])
            guard = b''.join(x.to_bytes(2, 'big') for x in r[8:15])
            hp = r[15] - 0x10000 if r[15] & 0x8000 else r[15]
            ghp = r[16] - 0x10000 if r[16] & 0x8000 else r[16]
            out[cur]['rows'][r[0]] = {'kid': kid.hex(), 'guard': guard.hex(), 'hp': hp, 'ghp': ghp,
                                      'seed': '%04x%04x' % (r[17], r[18]), 'room': r[19]}
            i += 1 + N_WORDS
            continue
        if w == 0x1E7E and i + 1 < len(words):
            cur = words[i + 1]
            out[cur] = {'rows': {}, 'reseeded': None}
            i += 2
            if i < len(words) and words[i] == 0xBAD5:
                out[cur]['reseeded'] = '%04x%04x' % (words[i + 1], words[i + 2])
                i += 3
            continue
        if w == 0xE417:
            over = True
        i += 1
    return out, over


def strip(r, level):
    k = bytearray.fromhex(r['kid'])
    g = bytearray.fromhex(r['guard'])
    k[10] = g[10] = 0                       # repeat
    s = dict(r, kid=k.hex(), guard=g.hex())
    if level >= 13:
        s['hp'] = 0
    return s


def main(argv):
    if len(argv) < 2:
        print(__doc__, file=sys.stderr)
        return 2
    run, over = levels(argv[0])
    bad = 0
    for level in sorted(run):
        rows = run[level]['rows']
        p = os.path.join(argv[1], f'run_l{level}.txt')
        if not os.path.exists(p):
            p = os.path.join(argv[1], f'l{level}.frames')     # the original's run (trace_align.py)
        if not os.path.exists(p) or not rows:
            print(f'level {level}: {len(rows)} records, no host trace to compare')
            continue
        host, _ = host_rows(p)
        common = sorted(set(rows) & set(host))
        note = f' (seed replaced: the cartridge had {run[level]["reseeded"]})' if run[level]['reseeded'] else ''
        diffs = [f for f in common if strip(rows[f], level) != strip(host[f], level)]
        if not diffs:
            print(f'level {level}: {len(common)} frames identical{note}')
        else:
            bad += 1
            d = diffs[0]
            print(f'level {level}: {len(diffs)} of {len(common)} frames differ{note}, the first ({d}): '
                  f'{explain(strip(rows[d], level), strip(host[d], level))}')
            if '--show' in argv and int(argv[argv.index('--show') + 1]) == level:
                for f in diffs:
                    print(f'  {f}: {explain(strip(rows[f], level), strip(host[f], level))}')
    print('the run reached the ending' if over else 'the run did not reach the ending')
    return 1 if bad or not over else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
