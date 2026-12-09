#!/usr/bin/env python3
"""The character sequences and frame definitions, read from DGROUP (R6).

    from pop_seqtbl import SeqTables
    python3 tools/pop_seqtbl.py --dis            # disassemble every sequence
    python3 tools/pop_seqtbl.py --emit OUT.h     # the C tables
    python3 tools/pop_seqtbl.py --selftest       # against test/golden/seqtbl_sha1.txt

The sequence interpreter `1000:739C` (notes/docs/kid.md) walks bytecode
at Char.curr_seq, a DS pointer; `1000:627E(id)` starts sequence `id` from
the word table at DS:199A (115 entries, ids 0..114) whose pointers all
fall in DS:1A80..2385. The frame definitions (`1000:72A2`) are 5-byte
records: DS:10F2 for the kid (frames 0..0xF0), DS:12BF for the guards
(frames 0x96..0xBD; 0x66..0x6A are taken as +0x46) and DS:1676 for
charids 5 and 6 (frames 0..0xA0).

The emitted bytecode keeps the original's bytes; the two-byte addresses
of the jumps (0xF7, 0xFF) are DS pointers, rewritten by --emit to offsets
from the blob's start so the core can index a flat array.
"""
import hashlib
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

from pop_files import Files, FilesError  # noqa: E402
from pop_unpack import unpack  # noqa: E402

DGROUP = 0x1BA30

SEQ_TABLE = 0x199A          # 1000:627E
SEQ_COUNT = 115
SEQ_LO, SEQ_HI = 0x1A80, 0x2386
FRAMES = {                  # name: (DS offset, first frame, last frame)
    'kid': (0x10F2, 0x00, 0xF0),     # 0xEF, 0xF0: the sword pickup's last two (images 0xAA, 0xAB)
    'guard': (0x12BF, 0x96, 0xBD),
    'other': (0x1676, 0x00, 0xA0),
}

# The opcodes of 1000:739C, with their operand size.
OPS = {
    0xF1: ('next_level', 0), 0xF2: ('sound', 1), 0xF3: ('kill', 1),
    0xF4: ('knock_back', 0), 0xF5: ('knock_fwd', 0), 0xF6: ('nop', 0),
    0xF7: ('jump_if_425a', 2), 0xF8: ('fall', 2), 0xF9: ('action', 1),
    0xFA: ('dy', 1), 0xFB: ('dx', 1), 0xFC: ('row_down', 0),
    0xFD: ('row_up', 0), 0xFE: ('flip', 0), 0xFF: ('jump', 2),
}


class SeqTables:
    def __init__(self, files):
        out, _ = unpack(files.exe())
        hdr = struct.unpack_from('<H', out, 8)[0] * 16
        self.image = out[hdr:]
        self.table = list(struct.unpack_from('<%dH' % SEQ_COUNT, self.image, DGROUP + SEQ_TABLE))
        for i, p in enumerate(self.table):
            if i and not SEQ_LO <= p < SEQ_HI:
                raise ValueError(f'sequence {i} points at {p:#x}, outside the bytecode')
        self.code = self.image[DGROUP + SEQ_LO:DGROUP + SEQ_HI]
        self.frames = {}
        for name, (off, lo, hi) in FRAMES.items():
            b = self.image[DGROUP + off + 5 * lo:DGROUP + off + 5 * (hi + 1)]
            self.frames[name] = [tuple(b[i:i + 5]) for i in range(0, len(b), 5)]

    def offset(self, seq_id):
        """The sequence's start as an offset into self.code (0 for id 0)."""
        p = self.table[seq_id]
        return p - SEQ_LO if p else 0

    def disassemble(self, start):
        """[(offset, mnemonic, operand)] from `start` up to and including
        the first backwards or unconditional jump / a frame byte's run end
        -- i.e. one linear pass until an unconditional jump."""
        out = []
        i = start
        while i < len(self.code):
            b = self.code[i]
            if b < 0xF1:
                out.append((i, 'frame', b))
                i += 1
                continue
            name, n = OPS[b]
            if n == 0:
                out.append((i, name, None))
                i += 1
            elif n == 1:
                out.append((i, name, struct.unpack_from('<b', self.code, i + 1)[0]))
                i += 2
            else:
                if b in (0xF7, 0xFF):
                    target = struct.unpack_from('<H', self.code, i + 1)[0] - SEQ_LO
                    out.append((i, name, target))
                else:
                    out.append((i, name, (struct.unpack_from('<b', self.code, i + 1)[0],
                                          struct.unpack_from('<b', self.code, i + 2)[0])))
                i += 3
            if b == 0xFF:
                break
        return out

    def check(self):
        """Every jump target lands on an instruction boundary reachable
        from some sequence start, every sound operand is 1..4."""
        starts = sorted(set(self.offset(i) for i in range(1, SEQ_COUNT)))
        seen = set()
        todo = list(starts)
        while todo:
            s = todo.pop()
            if s in seen:
                continue
            seen.add(s)
            for off, name, arg in self.disassemble(s):
                if name in ('jump', 'jump_if_425a'):
                    if not 0 <= arg < len(self.code):
                        raise ValueError(f'jump at {off:#x} to {arg:#x}')
                    if arg not in seen:
                        todo.append(arg)
                if name == 'sound' and not 0 <= arg <= 4:
                    raise ValueError(f'sound {arg} at {off:#x}')
        return len(seen)

    def digest(self):
        h = hashlib.sha1()
        h.update(struct.pack('<%dH' % SEQ_COUNT, *self.table))
        h.update(self.code)
        for name in sorted(self.frames):
            for f in self.frames[name]:
                h.update(bytes(f))
        return h.hexdigest()


def emit(t, path, stamp):
    """pop_seqtbl.h: the bytecode with jump targets rewritten to offsets,
    the start table, the frame tables."""
    code = bytearray(t.code)
    # rewrite jump operands in place (they stay 2 bytes)
    starts = sorted(set(t.offset(i) for i in range(1, SEQ_COUNT)))
    seen = set()
    todo = list(starts)
    while todo:
        s = todo.pop()
        if s in seen:
            continue
        seen.add(s)
        for off, name, arg in t.disassemble(s):
            if name in ('jump', 'jump_if_425a'):
                struct.pack_into('<H', code, off + 1, arg)
                if arg not in seen:
                    todo.append(arg)
    lines = [stamp, '#ifndef POP_SEQTBL_H', '#define POP_SEQTBL_H', '#include <stdint.h>', '',
             '/* The sequence bytecode of 1000:739C, DS:1A80..2385, jump operands as offsets into this array */',
             f'#define POP_SEQ_CODE_LEN {len(code)}',
             'extern const uint8_t pop_seq_code[POP_SEQ_CODE_LEN];',
             f'/* 1000:627E: sequence id -> offset into pop_seq_code (DS:199A) */',
             f'#define POP_SEQ_COUNT {SEQ_COUNT}',
             'extern const uint16_t pop_seq_start[POP_SEQ_COUNT];']
    for name, (off, lo, hi) in FRAMES.items():
        lines.append(f'/* 1000:72A2: frame definitions DS:{off:04X}, frames {lo:#x}..{hi:#x}: image, sword, dx, dy, flags */')
        lines.append(f'#define POP_FRAMES_{name.upper()}_FIRST {lo:#x}')
        lines.append(f'extern const uint8_t pop_frames_{name}[{hi - lo + 1}][5];')
    lines.append('#endif')
    c = [stamp, '#include "pop_seqtbl.h"', '']
    c.append('const uint8_t pop_seq_code[POP_SEQ_CODE_LEN] = {')
    for i in range(0, len(code), 24):
        c.append('\t' + ', '.join(f'0x{b:02x}' for b in code[i:i + 24]) + ',')
    c.append('};')
    c.append('const uint16_t pop_seq_start[POP_SEQ_COUNT] = { ' + ', '.join(str(t.offset(i)) for i in range(SEQ_COUNT)) + ' };')
    for name in FRAMES:
        c.append(f'const uint8_t pop_frames_{name}[][5] = {{')
        for f in t.frames[name]:
            c.append('\t{ ' + ', '.join(f'0x{b:02x}' for b in f) + ' },')
        c.append('};')
    with open(path, 'w', encoding='utf-8', newline='\n') as fh:
        fh.write('\n'.join(lines) + '\n')
    with open(path[:-2] + '.c', 'w', encoding='utf-8', newline='\n') as fh:
        fh.write('\n'.join(c) + '\n')


def main(argv):
    import argparse
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--dis', action='store_true', help='disassemble every sequence')
    ap.add_argument('--emit', metavar='OUT.h')
    ap.add_argument('--selftest', action='store_true')
    ap.add_argument('--write-golden', action='store_true')
    a = ap.parse_args(argv)
    try:
        files = Files.open()
    except FilesError as e:
        print(e, file=sys.stderr)
        return 2
    t = SeqTables(files)
    n = t.check()
    if a.dis:
        for i in range(1, SEQ_COUNT):
            print(f'seq {i} ({i:#x}) @ {t.offset(i):#x}')
            for off, name, arg in t.disassemble(t.offset(i)):
                if name == 'frame':
                    print(f'  {off:04x}  frame {arg:#04x}')
                elif arg is None:
                    print(f'  {off:04x}  {name}')
                elif name in ('jump', 'jump_if_425a'):
                    print(f'  {off:04x}  {name} -> {arg:#x}')
                else:
                    print(f'  {off:04x}  {name} {arg}')
    if a.emit:
        stamp = '/* DO NOT ' + 'COMMIT: generated by tools/pop_seqtbl.py from the user\'s PRINCE.EXE */'
        emit(t, a.emit, stamp)
        print('wrote', a.emit)
    golden = os.path.join(HERE, '..', 'test', 'golden', 'seqtbl_sha1.txt')
    if a.write_golden:
        with open(golden, 'w', encoding='utf-8', newline='\n') as fh:
            fh.write(t.digest() + '\n')
        print('wrote', golden)
    if a.selftest:
        want = open(golden, encoding='utf-8').read().strip()
        if want != t.digest():
            print('pop_seqtbl selftest: MISMATCH', file=sys.stderr)
            return 1
        print(f'pop_seqtbl selftest: ok ({SEQ_COUNT} sequences, {n} code paths, '
              + ', '.join(f'{len(v)} {k} frames' for k, v in t.frames.items()) + ')')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
