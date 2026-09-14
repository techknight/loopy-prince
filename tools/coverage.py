#!/usr/bin/env python3
"""Which routines reachable from the level loop are not yet cited by the
port's sources (the transliteration queue).

    python3 tools/coverage.py [--from SEG:OFF] [--seg 1000] [--todo]

Reads build/decomp/all.c (the Ghidra export) for the call graph, walks it
from the start routine, and greps src/ and platform/ for `seg:off`
citations (any case).
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.join(HERE, '..')


def graph():
    src = open(os.path.join(REPO, 'build', 'decomp', 'all.c'), encoding='utf-8', errors='replace').read()
    heads = re.compile(r'^// ---- (\S+) @ ([0-9a-f]{4}):([0-9a-f]{4}) \((\d+) bytes\)', re.M)
    pos = [(m.start(), m.group(1), m.group(2) + ':' + m.group(3), int(m.group(4))) for m in heads.finditer(src)]
    funcs = {}
    for i, (st, name, addr, size) in enumerate(pos):
        end = pos[i + 1][0] if i + 1 < len(pos) else len(src)
        body = src[st:end]
        calls = {a + ':' + b for a, b in re.findall(r'FUN_([0-9a-f]{4})_([0-9a-f]{4})\(', body)}
        named = set(re.findall(r'\b([a-z_][a-z0-9_]+)\(', body))
        funcs[addr] = (name, size, calls, named)
    return funcs


def reach(funcs, start):
    byname = {v[0]: k for k, v in funcs.items()}
    seen = set()
    todo = [start]
    while todo:
        a = todo.pop()
        if a in seen or a not in funcs:
            continue
        seen.add(a)
        name, size, calls, named = funcs[a]
        todo.extend(calls)
        todo.extend(byname[n] for n in named if n in byname)
    return seen


def cited():
    out = set()
    for d in ('src', 'platform', 'tools'):
        for root, _, files in os.walk(os.path.join(REPO, d)):
            for f in files:
                if f.startswith('pop_todo'):
                    continue            # the stubs name what is NOT carried
                if f.endswith(('.c', '.h', '.py')):
                    text = open(os.path.join(root, f), encoding='utf-8', errors='replace').read()
                    out.update(m.lower() for m in re.findall(r'\b([0-9A-Fa-f]{4}:[0-9A-Fa-f]{4})\b', text))
    return out


def main(argv):
    start = '1000:5170'
    seg = '1000'
    todo = '--todo' in argv
    if '--from' in argv:
        start = argv[argv.index('--from') + 1].lower()
    if '--seg' in argv:
        seg = argv[argv.index('--seg') + 1].lower()
    funcs = graph()
    r = sorted(a for a in reach(funcs, start) if a.startswith(seg + ':'))
    c = cited()
    done = [a for a in r if a in c]
    left = [a for a in r if a not in c]
    print(f'from {start}: {len(r)} routines in segment {seg}, {sum(funcs[a][1] for a in r)} bytes; '
          f'cited {len(done)} ({sum(funcs[a][1] for a in done)} bytes), '
          f'left {len(left)} ({sum(funcs[a][1] for a in left)} bytes)')
    if todo:
        for a in left:
            print(f'{a} {funcs[a][1]:5d} {funcs[a][0]}')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
