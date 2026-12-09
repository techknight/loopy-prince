#!/usr/bin/env python3
# Prince of Persia for the Casio Loopy
# Copyright (C) 2026 Derek Quenneville
# SPDX-License-Identifier: GPL-2.0-or-later
"""Undo Microsoft EXEPACK on PRINCE.EXE so the code can be disassembled.

PRINCE.EXE ships compressed by EXEPACK (the "Packed file is corrupt" stub
at its entry point).  Ghidra needs the program as it sits in memory after
the stub has run, so this rebuilds that image and writes it as an ordinary
MZ executable -- build/prince_unpacked.exe, never committed.

    python3 tools/pop_unpack.py                  # -> build/prince_unpacked.exe
    python3 tools/pop_unpack.py --info           # the packer's header fields
    python3 tools/pop_unpack.py --compare DUMP   # diff against a memory dump

The format, as the stub itself performs it (this is a re-statement of the
stub's algorithm, read from its code, not of any third-party unpacker):

  * The MZ header's CS:IP points at the EXEPACK segment.  At its offset 0
    lies the packer's header: real_ip, real_cs, mem_start, exepack_size,
    real_sp, real_ss, dest_len, [skip_len,] 'RB'.  The header is 16 bytes
    when the MZ entry IP is 0x10 and 18 bytes when it is 0x12.
  * The packed program is the load image before the EXEPACK segment, less
    skip_len-1 trailing paragraphs.  It is padded to a paragraph with 0xFF
    bytes, which the stub skips (it scans at most one paragraph of them).
  * Decompression runs backwards from the end of the packed data to the end
    of a dest_len-paragraph buffer (less the same skip_len-1 paragraphs).
    Each command byte, read backwards, is followed (still backwards) by a
    16-bit length whose HIGH byte sits next to the command; then
    0xB0 = fill: one value byte, written `length` times;
    0xB2 = copy: `length` bytes copied backwards.
    Bit 0 set on the command byte ends the stream.  (Read from the stub at
    its offsets 0x7C-0x9C: `lodsb; dec si; lodsw` reads the command and the
    length, `cmp al,0B0h` selects `lodsb / rep stosb`, `cmp al,0B2h` selects
    `rep movsb`.)
  * After the stub's code and its error string comes the relocation table:
    16 sections, one per 4 KiB segment step, each a 16-bit count and that
    many 16-bit offsets.  Applied entry: segment (i << 12), offset.

The MZ header of the output carries the real CS:IP and SS:SP, the rebuilt
relocation table, and a min-alloc that keeps the total memory the stub
would have asked for.
"""
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)

from pop_files import Files, FilesError  # noqa: E402

OUT_DEFAULT = os.path.join(REPO, 'build', 'prince_unpacked.exe')


class UnpackError(Exception):
    pass


def mz_header(data):
    if data[:2] not in (b'MZ', b'ZM'):
        raise UnpackError('not an MZ executable')
    f = struct.unpack_from('<14H', data, 2)
    names = ('e_cblp', 'e_cp', 'e_crlc', 'e_cparhdr', 'e_minalloc', 'e_maxalloc',
             'e_ss', 'e_sp', 'e_csum', 'e_ip', 'e_cs', 'e_lfarlc', 'e_ovno')
    h = dict(zip(names, f))
    h['image_start'] = h['e_cparhdr'] * 16
    size = h['e_cp'] * 512 - (512 - h['e_cblp'] if h['e_cblp'] else 0)
    h['image_end'] = size
    return h


def exepack_header(data, h):
    seg = h['image_start'] + h['e_cs'] * 16
    ip = h['e_ip']
    if ip == 0x10:
        fields = struct.unpack_from('<8H', data, seg)
        names = ('real_ip', 'real_cs', 'mem_start', 'exepack_size',
                 'real_sp', 'real_ss', 'dest_len', 'signature')
        hdr_len = 16
    elif ip == 0x12:
        fields = struct.unpack_from('<9H', data, seg)
        names = ('real_ip', 'real_cs', 'mem_start', 'exepack_size',
                 'real_sp', 'real_ss', 'dest_len', 'skip_len', 'signature')
        hdr_len = 18
    else:
        raise UnpackError(f'entry IP 0x{ip:X} is not an EXEPACK stub (expected 0x10 or 0x12)')
    e = dict(zip(names, fields))
    if e['signature'] != 0x4252:      # 'RB'
        raise UnpackError(f'no RB signature at the EXEPACK segment (got 0x{e["signature"]:04X})')
    e['hdr_len'] = hdr_len
    e['seg_off'] = seg                # file offset of the EXEPACK segment
    e.setdefault('skip_len', 1)
    return e


def decompress(packed, dest_len, skip_len=1):
    """packed: the bytes before the EXEPACK segment.  -> dest_len*16 bytes."""
    src = bytearray(packed)
    skip = (skip_len - 1) * 16
    i = len(src) - 1 - skip
    stop = i - 16
    while i > stop and src[i] == 0xFF:
        i -= 1
    dst = bytearray(dest_len * 16)
    j = len(dst) - 1 - skip
    while True:
        if i < 2:
            raise UnpackError('ran off the start of the packed data')
        cmd = src[i]
        i -= 1
        length = (src[i] << 8) | src[i - 1]      # high byte sits next to the command
        i -= 2
        kind = cmd & 0xFE
        if kind == 0xB0:
            value = src[i]
            i -= 1
            if j - length < -1:
                raise UnpackError('fill run overflows the destination')
            for _ in range(length):
                dst[j] = value
                j -= 1
        elif kind == 0xB2:
            if j - length < -1 or i - length < -1:
                raise UnpackError('copy run overflows')
            for _ in range(length):
                dst[j] = src[i]
                j -= 1
                i -= 1
        else:
            raise UnpackError(f'bad command byte 0x{cmd:02X} at packed offset {i + 1}')
        if cmd & 1:
            break
    # The stub decompresses in place: whatever precedes the command stream
    # already sits at its final address and is left alone.
    dst[:i + 1] = src[:i + 1]
    if j + 1 != i + 1:
        raise UnpackError(f'stream ended with the write pointer at {j + 1:#x} '
                          f'but the read pointer at {i + 1:#x}; they must meet')
    return bytes(dst), j + 1, i + 1


def relocations(data, e):
    """The packed relocation table -> [(segment, offset)]."""
    # It follows the stub's code; the stub's size is not stated, so find the
    # error string the stub ends with and take the table from just after it.
    seg = e['seg_off']
    end = seg + e['exepack_size']
    marker = b'Packed file is corrupt'
    p = data.find(marker, seg, end)
    if p < 0:
        raise UnpackError('the stub\'s error string was not found; not EXEPACK?')
    p += len(marker)
    out = []
    for section in range(16):
        if p + 2 > end:
            raise UnpackError('relocation table runs past the EXEPACK segment')
        n = struct.unpack_from('<H', data, p)[0]
        p += 2
        for _ in range(n):
            off = struct.unpack_from('<H', data, p)[0]
            p += 2
            out.append((section << 12, off))
    return out


def unpack(data):
    h = mz_header(data)
    e = exepack_header(data, h)
    packed = data[h['image_start']:e['seg_off']]
    image, first, src_left = decompress(packed, e['dest_len'], e['skip_len'])
    relocs = relocations(data, e)
    # The stub keeps the total footprint: the packed image plus its
    # min-alloc.  Give the unpacked program the same total.
    packed_paras = (h['image_end'] - h['image_start'] + 15) // 16
    total = packed_paras + h['e_minalloc']
    minalloc = max(0, total - e['dest_len'])
    # Header: 0x1C fixed bytes, the relocation table, padded to a paragraph.
    reloc_bytes = b''.join(struct.pack('<HH', off, seg) for seg, off in relocs)
    hdr_len = (0x1C + len(reloc_bytes) + 15) // 16 * 16
    size = hdr_len + len(image)
    hdr = struct.pack('<2s13H', b'MZ',
                      size % 512, (size + 511) // 512, len(relocs), hdr_len // 16,
                      minalloc, h['e_maxalloc'],
                      e['real_ss'], e['real_sp'], 0, e['real_ip'], e['real_cs'],
                      0x1C, 0)
    out = hdr + reloc_bytes
    out += b'\0' * (hdr_len - len(out))
    out += image
    info = dict(h=h, e=e, relocs=len(relocs), image_len=len(image),
                first_written=first, src_left=src_left, minalloc=minalloc)
    return out, info


def main(argv):
    import argparse
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('-o', '--out', default=OUT_DEFAULT)
    ap.add_argument('--info', action='store_true')
    ap.add_argument('--compare', metavar='DUMP',
                    help='a memory dump starting at the program\'s load segment; '
                         'report where the unpacked image differs')
    a = ap.parse_args(argv)
    try:
        files = Files.open()
    except FilesError as ex:
        print(f'pop_unpack: {ex}', file=sys.stderr)
        return 2
    data = files.exe()
    try:
        out, info = unpack(data)
    except UnpackError as ex:
        print(f'pop_unpack: {ex}', file=sys.stderr)
        return 2
    h, e = info['h'], info['e']
    if a.info:
        print(f'{"packed exe":14} {len(data)} bytes, header {h["e_cparhdr"] * 16}, image '
              f'{h["image_start"]:#x}..{h["image_end"]:#x}, entry {h["e_cs"]:04X}:{h["e_ip"]:04X}')
        print(f'{"exepack":14} header {e["hdr_len"]} bytes at file {e["seg_off"]:#x}, '
              f'exepack_size {e["exepack_size"]:#x}, skip_len {e["skip_len"]}')
        print(f'{"real entry":14} {e["real_cs"]:04X}:{e["real_ip"]:04X}   '
              f'stack {e["real_ss"]:04X}:{e["real_sp"]:04X}')
        print(f'{"unpacked":14} {info["image_len"]} bytes ({e["dest_len"]:#x} paragraphs); '
              f'decompression wrote from {info["first_written"]:#x}, '
              f'{info["src_left"]} packed bytes unread')
        print(f'{"relocations":14} {info["relocs"]}')
        print(f'{"minalloc":14} {info["minalloc"]:#x} paragraphs (was {h["e_minalloc"]:#x})')
    if a.compare:
        # The dump is DOS conventional memory from address 0, taken while
        # the game ran (notes/bizhawk/image_dump.lua). Locate the image by
        # a stretch of DGROUP that holds no relocation (the file-name
        # table), apply the relocations for that load segment, and diff.
        with open(a.compare, 'rb') as fh:
            dump = fh.read()
        hdr_len = struct.unpack_from('<H', out, 8)[0] * 16
        nrel = struct.unpack_from('<H', out, 6)[0]
        relo = struct.unpack_from('<H', out, 24)[0]
        image = bytearray(out[hdr_len:])
        key = b'PRINCE.DAT\0DIGISND1.DAT\0'
        k = image.find(key)
        j = dump.find(key)
        if k < 0 or j < 0:
            print('compare: the file-name table was not found in the dump')
            return 2
        base = j - k
        ls = base >> 4
        for r in range(nrel):
            off, seg = struct.unpack_from('<HH', out, relo + 4 * r)
            p = seg * 16 + off
            v = struct.unpack_from('<H', image, p)[0]
            struct.pack_into('<H', image, p, (v + ls) & 0xFFFF)
        n = len(image)
        got = dump[base:base + n]
        diffs = [i for i in range(n) if got[i] != image[i]]
        print(f'image at dump offset {base:#x} (load segment {ls:04X}); compared {n} bytes '
              f'with {nrel} relocations applied: {len(diffs)} differ')
        runs = []
        for i in diffs:
            if runs and i == runs[-1][1] + 1:
                runs[-1][1] = i
            else:
                runs.append([i, i])
        dgroup = 0x1BA30       # notes/docs/disasm.md
        below = [r for r in runs if r[0] < dgroup]
        print(f'  {len(runs)} runs, {len(below)} below DGROUP (code, and the asm modules\' variables):')
        for s_, t in below[:40]:
            print(f'    {s_ >> 4:04X}:{s_ & 0xF:04X} .. +{t - s_ + 1}')
        above = [r for r in runs if r[0] >= dgroup]
        print(f'  {len(above)} runs in DGROUP ({sum(t - s_ + 1 for s_, t in above)} bytes): the program\'s own writes')
    os.makedirs(os.path.dirname(a.out), exist_ok=True)
    with open(a.out, 'wb') as fh:
        fh.write(out)
    if not a.info and not a.compare:
        print(f'wrote {a.out} ({len(out)} bytes, {info["relocs"]} relocations, '
              f'entry {e["real_cs"]:04X}:{e["real_ip"]:04X})')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
