#!/usr/bin/env python3
# Prince of Persia for the Casio Loopy
# Copyright (C) 2026 Derek Quenneville
# SPDX-License-Identifier: GPL-2.0-or-later
"""Diff Ghidra's function list against what the notes cite.

    python3 tools/cited.py build/decomp/functions.txt ../notes/docs/*.md [more files...]
    python3 tools/cited.py --baseline tools/cited_baseline.txt build/decomp/functions.txt FILES...

With --baseline, only the uncited functions the list does not explain are
printed (and those it lists that are cited now); the exit status is 1 when
there are any.  The list's header gives the files it was measured against.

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


def load_baseline(path):
    known = {}
    for line in open(path, encoding='utf-8'):
        if line.startswith('#') or not line.strip():
            continue
        f = line.split(None, 3)
        known[f[0].upper()] = f[2]
    return known


def main():
    args = sys.argv[1:]
    baseline = None
    if args[:1] == ['--baseline']:
        baseline = load_baseline(args[1])
        args = args[2:]
    if len(args) < 2:
        sys.exit(__doc__)
    funcs = load_index(args[0])
    starts = sorted(funcs)
    cited = set()
    strays = set()
    for path in args[1:]:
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
    if baseline is not None:
        now = {funcs[s][2] for _, s in unread}
        new = [(b, s) for b, s in unread if funcs[s][2] not in baseline]
        gone = sorted(a for a in baseline if a not in now)
        kinds = {}
        for a in now & set(baseline):
            kinds[baseline[a]] = kinds.get(baseline[a], 0) + 1
        print(f'; functions {len(funcs)}, cited {len(cited)}, uncited {len(unread)}: '
              f'{len(unread) - len(new)} in the baseline ('
              + ', '.join(f'{k} {v}' for k, v in sorted(kinds.items(), key=lambda kv: -kv[1]))
              + f'), {len(new)} new')
        print('; --- uncited and not in the baseline ---')
        for nbytes, s in new:
            print(f'{funcs[s][2]}  {nbytes:6d}  {funcs[s][1]}')
        print('; --- in the baseline but cited now (drop them from it) ---')
        for a in gone:
            print(a)
        return 1 if new else 0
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
    sys.exit(main())
