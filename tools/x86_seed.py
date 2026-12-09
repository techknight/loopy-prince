#!/usr/bin/env python3
# Prince of Persia for the Casio Loopy
# Copyright (C) 2026 Derek Quenneville
# SPDX-License-Identifier: GPL-2.0-or-later
"""Census of the listing for the places reverse engineering starts from.

    python3 tools/x86_seed.py                 # -> build/decomp/seeds.txt
    python3 tools/x86_seed.py --print         # to stdout

Reads build/decomp/listing.txt (ExportDecomp.java) and reports:

  * every `INT 0x21` with the AH the code set just before it, grouped by
    DOS function -- AH=25h (set interrupt vector) names the interrupt
    handlers the game installs, AH=3Dh/3Fh/42h the file reads;
  * every `INT` other than 21h (10h video, 16h keyboard, 15h, 33h, 1Ah);
  * every port `OUT`/`IN`, grouped by port, when the port is an immediate
    or a `MOV DX,imm` within reach: PIT 40h-43h, keyboard/speaker 60h/61h,
    PIC 20h/21h, DMA 0xh/8xh, VGA 3C4h-3CFh/3D4h/3DAh, DAC 3C8h/3C9h, Adlib
    388h/389h, Sound Blaster 22xh, MPU-401 330h/331h, joystick 201h.

Each line names the function the instruction sits in, so the entries can
be read in the decompilation and, once understood, added by name to
tools/x86_entries.txt and cited in the notes.  Nothing here is a finding;
it is where to look.
"""
import os
import re
import sys
from collections import defaultdict

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
LISTING = os.path.join(REPO, 'build', 'decomp', 'listing.txt')
OUT = os.path.join(REPO, 'build', 'decomp', 'seeds.txt')

LINE = re.compile(r'^([0-9a-f]{4}:[0-9a-f]{4})\s+([0-9A-F]+)\s+(\S+)\s*(.*?)(?:\s+;.*)?$')
FUNC = re.compile(r'^(\S+):$')

PORTS = {
    0x20: 'PIC command', 0x21: 'PIC mask', 0xA0: 'PIC2 command', 0xA1: 'PIC2 mask',
    0x40: 'PIT ch0', 0x41: 'PIT ch1', 0x42: 'PIT ch2 (speaker)', 0x43: 'PIT control',
    0x60: 'keyboard data', 0x61: 'keyboard ctrl / speaker gate',
    0x201: 'joystick', 0x388: 'Adlib address', 0x389: 'Adlib data',
    0x330: 'MPU-401 data', 0x331: 'MPU-401 status',
    0x3C4: 'VGA sequencer index', 0x3C5: 'VGA sequencer data',
    0x3C6: 'VGA DAC mask', 0x3C7: 'VGA DAC read index', 0x3C8: 'VGA DAC write index', 0x3C9: 'VGA DAC data',
    0x3CE: 'VGA graphics index', 0x3CF: 'VGA graphics data',
    0x3D4: 'CRTC index', 0x3D5: 'CRTC data', 0x3DA: 'input status 1 (vretrace)',
    0x3C0: 'attribute controller', 0x3C2: 'misc output', 0x3CC: 'misc output read',
    0x3D8: 'CGA mode', 0x3D9: 'CGA colour', 0x3DE: 'Tandy', 0x3DF: 'Tandy',
}
for _c in range(0x00, 0x10):
    PORTS[_c] = 'DMA 8-bit'
for _c in range(0x80, 0x90):
    PORTS[_c] = 'DMA page'
for _c in (0x220, 0x226, 0x22A, 0x22C, 0x22E, 0x224, 0x225):
    PORTS[_c] = 'Sound Blaster'

DOS_FN = {
    0x25: 'set interrupt vector', 0x35: 'get interrupt vector', 0x3D: 'open', 0x3E: 'close',
    0x3F: 'read', 0x40: 'write', 0x42: 'lseek', 0x3C: 'create', 0x41: 'unlink',
    0x4C: 'exit', 0x30: 'get DOS version', 0x2C: 'get time', 0x2A: 'get date',
    0x4A: 'resize memory block', 0x48: 'allocate', 0x49: 'free', 0x44: 'ioctl',
    0x09: 'print string', 0x0B: 'check stdin', 0x4B: 'exec', 0x1A: 'set DTA',
    0x4E: 'find first', 0x4F: 'find next', 0x47: 'get cwd', 0x3B: 'chdir', 0x19: 'get drive',
}


def imm(s):
    m = re.fullmatch(r'0x([0-9a-fA-F]+)', s.strip())
    return int(m.group(1), 16) if m else None


def parse():
    """-> [(addr, mnemonic, operands, function)]"""
    out = []
    fn = '?'
    with open(LISTING, encoding='utf-8', errors='replace') as fh:
        for line in fh:
            line = line.rstrip('\n')
            m = FUNC.match(line)
            if m:
                fn = m.group(1)
                continue
            m = LINE.match(line)
            if m:
                out.append((m.group(1), m.group(3).upper(), m.group(4).strip(), fn))
                ops_bytes[m.group(1)] = m.group(2)
    return out


def reg_before(ins, i, reg, window=12):
    """The immediate last moved into `reg` within `window` instructions
    before ins[i], or None.  AH is also set by MOV AX,imm (its high byte)."""
    for k in range(i - 1, max(-1, i - window), -1):
        _, mn, ops, _ = ins[k]
        if mn == 'MOV':
            parts = [p.strip() for p in ops.split(',', 1)]
            if len(parts) == 2:
                dst, src = parts
                if dst.upper() == reg:
                    return imm(src)
                if reg == 'AH' and dst.upper() == 'AX':
                    v = imm(src)
                    return None if v is None else (v >> 8) & 0xFF
                if reg == 'AL' and dst.upper() == 'AX':
                    v = imm(src)
                    return None if v is None else v & 0xFF
                if reg == 'DX' and dst.upper() == 'DX':
                    return imm(src)
        if mn in ('CALL', 'CALLF', 'RET', 'RETF', 'JMP', 'JMPF', 'INT'):
            break
    return None


def near_targets(ins):
    """Near CALL/JMP targets computed from the instruction bytes, for the
    ones the listing has no instruction at.

    Ghidra renders a near target as `base:offset` with the offset wrapped
    to 16 bits of the *block's* segment, and when the true target lies
    past that segment's 64 KiB window it resolves to the wrong place and
    never disassembles the real one (found on 1cc8:88da, the archive
    builder).  The encoding is unambiguous: E8/E9 rel16 from the next
    instruction, within the caller's segment.
    """
    have = set(a for a, _, _, _ in ins)
    out = {}
    for addr, mn, ops, fn in ins:
        seg, off = addr.split(':')
        m = re.match(r'^(E8|E9)([0-9A-F]{4})$', ops_bytes.get(addr, ''))
        if not m:
            continue
        rel = int(m.group(2)[2:4] + m.group(2)[0:2], 16)
        if rel >= 0x8000:
            rel -= 0x10000
        target = (int(off, 16) + 3 + rel) & 0xFFFF
        t = f'{seg}:{target:04x}'
        if t not in have:
            out.setdefault(t, []).append((addr, fn, mn))
    return out


ops_bytes = {}


def main(argv):
    ins = parse()
    dos = defaultdict(list)
    ints = defaultdict(list)
    ports = defaultdict(list)
    for i, (addr, mn, ops, fn) in enumerate(ins):
        if mn == 'INT':
            n = imm(ops)
            if n == 0x21:
                ah = reg_before(ins, i, 'AH')
                al = reg_before(ins, i, 'AL') if ah == 0x25 or ah == 0x35 else None
                dos[ah].append((addr, fn, al))
            else:
                ints[n].append((addr, fn, reg_before(ins, i, 'AH')))
        elif mn in ('OUT', 'IN'):
            parts = [p.strip() for p in ops.split(',')]
            port_s = parts[0] if mn == 'OUT' else (parts[1] if len(parts) > 1 else '')
            port = imm(port_s)
            if port is None and port_s.upper() == 'DX':
                port = reg_before(ins, i, 'DX', 24)
            ports[port].append((addr, mn, fn))

    lines = []
    lines.append('; INT 21h by DOS function (AH); for 25h/35h the AL is the vector')
    for ah in sorted(dos, key=lambda x: (x is None, x)):
        name = DOS_FN.get(ah, '')
        lines.append(f'AH={ah:02X}  {name}' if ah is not None else 'AH=??  (not an immediate)')
        for addr, fn, al in dos[ah]:
            extra = f'  vector {al:02X}h' if al is not None else ''
            lines.append(f'    {addr}  {fn}{extra}')
    lines.append('')
    lines.append('; other software interrupts')
    for n in sorted(ints, key=lambda x: (x is None, x)):
        lines.append(f'INT {n:02X}h' if n is not None else 'INT ??')
        for addr, fn, ah in ints[n]:
            extra = f'  AH={ah:02X}' if ah is not None else ''
            lines.append(f'    {addr}  {fn}{extra}')
    lines.append('')
    lines.append('; port I/O by port')
    for p in sorted(ports, key=lambda x: (x is None, x)):
        name = PORTS.get(p, '') if p is not None else '(port in DX, not an immediate nearby)'
        lines.append(f'port {p:03X}h  {name}' if p is not None else f'port ???  {name}')
        for addr, mn, fn in ports[p]:
            lines.append(f'    {addr}  {mn:3} {fn}')
    lines.append('')
    lines.append('; near CALL/JMP targets with no instruction in the listing (seed these)')
    missing = near_targets(ins)
    for t in sorted(missing, key=lambda a: (a.split(':')[0], int(a.split(':')[1], 16))):
        callers = missing[t]
        lines.append(f'{t}  from {len(callers)}: ' + ', '.join(f'{a} ({fn})' for a, fn, _ in callers[:4]))
    with open(os.path.join(REPO, 'build', 'decomp', 'seeds_calls.txt'), 'w',
              encoding='utf-8', newline='\n') as fh:
        fh.write('# near-call targets the listing lacks; SeedEntries reads this beside x86_entries.txt\n')
        for t in sorted(missing, key=lambda a: (a.split(':')[0], int(a.split(':')[1], 16))):
            fh.write(f'{t}\n')
    text = '\n'.join(lines) + '\n'
    if '--print' in argv:
        sys.stdout.write(text)
    else:
        with open(OUT, 'w', encoding='utf-8', newline='\n') as fh:
            fh.write(text)
        print(f'x86_seed: {len(ins)} instructions; wrote {os.path.relpath(OUT, REPO)}')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
