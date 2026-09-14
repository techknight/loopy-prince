#!/usr/bin/env python3
# Prince of Persia for the Casio Loopy
# Copyright (C) 2026 Derek Quenneville
# SPDX-License-Identifier: GPL-2.0-or-later
"""Diff Ghidra's function list against what the notes cite.

    python3 tools/cited.py build/decomp/functions.txt ../notes/docs/*.md [more files...]

FUNCTIONS is the index ExportDecomp.java wrote (SEG:OFF size name).  Every
`FUN_SSSS_OOOO` / `LAB_SSSS_OOOO` label and every bare `SSSS:OOOO` address
in the named files counts as a citation of the function whose extent
contains it.  Two lists come out:

  * reached but never cited -- functions the analysis found that no
    document has read, biggest first.  This is the unread-code queue.
  * cited but inside no function -- a doc names an address the analysis
    does not know: either an entry is missing from tools/x86_entries.txt
    or the doc is wrong.

(Adapted from loopy-shanghai's SH-2 version; the coverage report there was
the port's own tracer, here it is Ghidra's function list plus the gap
report ExportGaps.java writes beside it.)
"""
import bisect
import re
import sys

LABEL = re.compile(r'\b(?:FUN|LAB|thunk_FUN)_([0-9A-Fa-f]{4})_([0-9A-Fa-f]{4})\b')
ADDR = re.compile(r'(?<![0-9A-Za-z_])([0-9A-Fa-f]{4}):([0-9A-Fa-f]{4})(?![0-9A-Za-z_])')
INDEX = re.compile(r'([0-9A-Fa-f]{4}):([0-9A-Fa-f]{4})\s+(\d+)\s+(\S+)')


def linear(seg, off):
    return int(seg, 16) * 16 + int(off, 16)


def load_index(path):
    funcs = {}           # linear -> (size, name, 'SEG:OFF')
    for line in open(path, encoding='utf-8'):
        m = INDEX.match(line)
        if m:
            funcs[linear(m.group(1), m.group(2))] = (
                int(m.group(3)), m.group(4), f'{m.group(1).upper()}:{m.group(2).upper()}')
    return funcs


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    funcs = load_index(sys.argv[1])
    starts = sorted(funcs)
    cited = set()
    strays = set()
    for path in sys.argv[2:]:
        text = open(path, encoding='utf-8', errors='replace').read()
        addrs = set()
        for m in LABEL.finditer(text):
            addrs.add(linear(m.group(1), m.group(2)))
        for m in ADDR.finditer(text):
            addrs.add(linear(m.group(1), m.group(2)))
        for a in addrs:
            i = bisect.bisect_right(starts, a) - 1
            if i < 0:
                strays.add(a)
                continue
            s = starts[i]
            size = funcs[s][0]
            if a < s + max(size, 1):
                cited.add(s)
            else:
                strays.add(a)
    unread = [(funcs[s][0], s) for s in funcs if s not in cited]
    unread.sort(reverse=True)
    print(f'; functions {len(funcs)}, cited {len(cited)}, '
          f'uncited {len(unread)} ({sum(b for b, _ in unread)} bytes)')
    print('; --- reached but never cited (bytes, name) ---')
    for nbytes, s in unread:
        _, name, addr = funcs[s]
        print(f'{addr}  {nbytes:6d}  {name}')
    print('; --- cited but inside no function ---')
    for a in sorted(strays):
        print(f'{a >> 4:04X}:{a & 0xF:04X}  (linear {a:#x})')


if __name__ == '__main__':
    main()
