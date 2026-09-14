#!/usr/bin/env python3
"""Print the decompilation of routines reachable from a start that no
source cites yet, in breadth-first call order, up to a byte budget.

    python3 tools/ghidra/dumpq.py 1000:1063 [--bytes 4000] [--skip N]
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..'))
import coverage  # noqa: E402


def main(argv):
    start = argv[0].lower()
    budget = int(argv[argv.index('--bytes') + 1]) if '--bytes' in argv else 4000
    skip = int(argv[argv.index('--skip') + 1]) if '--skip' in argv else 0
    funcs = coverage.graph()
    byname = {v[0]: k for k, v in funcs.items()}
    cited = coverage.cited()
    src = open(os.path.join(HERE, '..', '..', 'build', 'decomp', 'all.c'), encoding='utf-8', errors='replace').read()
    heads = {m.group(2) + ':' + m.group(3): m.start() for m in
             re.finditer(r'^// ---- (\S+) @ ([0-9a-f]{4}):([0-9a-f]{4}) \((\d+) bytes\)', src, re.M)}
    ends = sorted(heads.values()) + [len(src)]
    order = []
    seen = set()
    queue = [start]
    while queue:
        a = queue.pop(0)
        if a in seen or a not in funcs:
            continue
        seen.add(a)
        if a.startswith('1000:'):
            order.append(a)
        name, size, calls, named = funcs[a]
        queue.extend(sorted(calls))
        queue.extend(byname[n] for n in sorted(named) if n in byname)
    used = 0
    skipped = 0
    for a in order:
        if a in cited:
            continue
        if skipped < skip:
            skipped += 1
            continue
        st = heads[a]
        en = ends[ends.index(st) + 1]
        print(src[st:en])
        used += funcs[a][1]
        if used >= budget:
            break
    print(f'// dumped {used} bytes; {sum(funcs[a][1] for a in order if a not in cited)} uncited bytes reachable from {start}', file=sys.stderr)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
