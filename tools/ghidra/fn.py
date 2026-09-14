#!/usr/bin/env python3
# Prince of Persia for the Casio Loopy
# Copyright (C) 2026 Derek Quenneville
# SPDX-License-Identifier: GPL-2.0-or-later
"""Print functions from the Ghidra export (build/decomp/all.c) by address
or name, for reading without opening a large file.

    python3 tools/ghidra/fn.py 1cc8:8eac 1000:0000   # by address (seg:off)
    python3 tools/ghidra/fn.py main                   # by name
    python3 tools/ghidra/fn.py --callers 1000:0e52   # who calls it
    python3 tools/ghidra/fn.py --grep 'DAT_2e63_1234' # functions mentioning
    python3 tools/ghidra/fn.py --list                 # every function, by address
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
ALLC = os.path.join(REPO, 'build', 'decomp', 'all.c')

HEAD = re.compile(r'^// ---- (\S+) @ ([0-9A-Fa-f]{4}):([0-9A-Fa-f]{4}) \((\d+) bytes\)')


def norm(key):
    """'1cc8:8eac' -> '1CC8:8EAC'; anything else unchanged."""
    m = re.fullmatch(r'([0-9A-Fa-f]{1,4}):([0-9A-Fa-f]{1,4})', key)
    if m:
        return f'{int(m.group(1), 16):04X}:{int(m.group(2), 16):04X}'
    return key


def load():
    funcs = []   # (name, 'SEG:OFF', text)
    cur = None
    with open(ALLC, encoding='utf-8', errors='replace') as fh:
        for line in fh:
            m = HEAD.match(line)
            if m:
                if cur:
                    funcs.append((cur[0], cur[1], ''.join(cur[2])))
                cur = (m.group(1), f'{m.group(2).upper()}:{m.group(3).upper()}', [line])
            elif cur:
                if not line.startswith('/* WARNING'):
                    cur[2].append(line)
    if cur:
        funcs.append((cur[0], cur[1], ''.join(cur[2])))
    return funcs


def main(argv):
    if not argv:
        sys.exit(__doc__)
    funcs = load()
    if argv[0] == '--list':
        for name, addr, _ in funcs:
            print(f'{addr} {name}')
        return
    if argv[0] == '--callers':
        want = norm(argv[1])
        seg, off = want.split(':')
        pat = re.compile(r'\b(?:FUN|thunk_FUN)_%s_%s\b' % (seg, off), re.I)
        for name, addr, text in funcs:
            n = len(pat.findall(text))
            if n and addr != want:
                print(f'{addr} {name} ({n})')
        return
    if argv[0] == '--grep':
        pat = re.compile(argv[1])
        for name, addr, text in funcs:
            n = len(pat.findall(text))
            if n:
                print(f'{addr} {name} ({n})')
        return
    for key in argv:
        k = norm(key)
        for name, addr, text in funcs:
            if addr == k or name == key:
                print(text.rstrip() + '\n')
                break
        else:
            print(f'// {key}: not a function in the export (a bare label?)')


if __name__ == '__main__':
    main(sys.argv[1:])
