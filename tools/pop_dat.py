#!/usr/bin/env python3
# Prince of Persia for the Casio Loopy
# Copyright (C) 2026 Derek Quenneville
# SPDX-License-Identifier: GPL-2.0-or-later
"""The game's DAT archives, read the way PRINCE.EXE reads them.

    from pop_dat import Dat
    dat = Dat(files, 'KID.DAT')
    dat.ids()                  # sorted resource ids
    dat.resource(1)            # the body bytes, checksum verified

    python3 tools/pop_dat.py --list [NAME ...]      # ids, offsets, sizes
    python3 tools/pop_dat.py --extract DIR [NAME]   # bodies as DIR/NAME/id.bin
    python3 tools/pop_dat.py --selftest             # every resource of every archive

The format, from the resource module in the executable (notes/docs/dat.md;
routines cited in Ghidra's addresses, base segment 0x1000):

  * File header, 6 bytes: `u32 index_offset, u16 index_length`
    (`1CC8:8947`..`8955` reads 6 bytes; `1CC8:8978` seeks to the u32;
    `1CC8:89AA` reads index_length bytes).
  * The index: `u16 count`, then `count` entries of 8 bytes, sorted by id
    as a SIGNED 16-bit value (the lookup `1CC8:8AA5` is a binary search
    whose compare branches with `JG`, `1CC8:8AE0`; PRINCE.DAT's first id
    is -1): `s16 id, u32 offset, u16 size` (`1CC8:8B00` `LES DX,[SI+2]`,
    `1CC8:8B26` `MOV CX,ES:[SI+6]`).
  * A resource body sits at `offset`, preceded by one checksum byte
    (`1CC8:8B0F` reads 1 byte at the offset); the body is the `size` bytes
    after it, and the checksum is the one's complement of the byte sum of
    the body (`1CC8:8B54`..`8B5D`: the bytes summed, `NOT`, compared).

All integers little-endian.  Anything outside this file that needs a
resource asks here, so the format lives in one place.
"""
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

from pop_files import Files, FilesError  # noqa: E402

DAT_NAMES = [
    'PRINCE.DAT', 'KID.DAT', 'GUARD.DAT', 'FAT.DAT', 'SKEL.DAT', 'SHADOW.DAT',
    'VIZIER.DAT', 'PV.DAT', 'VDUNGEON.DAT', 'VPALACE.DAT', 'TITLE.DAT',
    'LEVELS.DAT', 'GUARD1.DAT', 'GUARD2.DAT',
    'MIDISND1.DAT', 'MIDISND2.DAT', 'DIGISND1.DAT', 'DIGISND2.DAT',
    'DIGISND3.DAT', 'IBM_SND1.DAT', 'IBM_SND2.DAT',
]


class DatError(Exception):
    pass


class Dat:
    def __init__(self, files, name):
        self.name = name.upper()
        self.data = files.read(self.name)
        d = self.data
        if len(d) < 6:
            raise DatError(f'{self.name}: shorter than its 6-byte header')
        self.index_offset, self.index_length = struct.unpack_from('<IH', d, 0)
        if self.index_offset + self.index_length > len(d) or self.index_length < 2:
            raise DatError(f'{self.name}: index {self.index_offset:#x}+{self.index_length} '
                           f'lies outside the file ({len(d)} bytes)')
        count = struct.unpack_from('<H', d, self.index_offset)[0]
        if 2 + 8 * count != self.index_length:
            raise DatError(f'{self.name}: index says {count} entries but is '
                           f'{self.index_length} bytes long')
        self.entries = {}       # id -> (offset, size)
        self.order = []
        p = self.index_offset + 2
        last = -32769
        for _ in range(count):
            rid, off, size = struct.unpack_from('<hIH', d, p)
            p += 8
            if rid <= last:
                raise DatError(f'{self.name}: index not sorted at id {rid}')
            last = rid
            if off + 1 + size > len(d):
                raise DatError(f'{self.name}: resource {rid} at {off:#x}+{size} '
                               f'lies outside the file')
            self.entries[rid] = (off, size)
            self.order.append(rid)

    def ids(self):
        return list(self.order)

    def raw(self, rid):
        """(checksum byte, body) without verification."""
        off, size = self.entries[rid]
        return self.data[off], self.data[off + 1:off + 1 + size]

    def resource(self, rid):
        if rid not in self.entries:
            raise DatError(f'{self.name}: no resource {rid}')
        chk, body = self.raw(rid)
        if (~sum(body)) & 0xFF != chk:
            raise DatError(f'{self.name}: resource {rid} checksum {chk:#04x} '
                           f'does not match its {len(body)} bytes')
        return body

    def verify(self):
        for rid in self.order:
            self.resource(rid)
        return len(self.order)


def main(argv):
    import argparse
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--list', action='store_true')
    ap.add_argument('--extract', metavar='DIR')
    ap.add_argument('--selftest', action='store_true')
    ap.add_argument('names', nargs='*')
    a = ap.parse_args(argv)
    try:
        files = Files.open()
    except FilesError as e:
        print(f'pop_dat: {e}', file=sys.stderr)
        return 2
    names = [n.upper() for n in a.names] or DAT_NAMES
    rc = 0
    for name in names:
        try:
            dat = Dat(files, name)
        except DatError as e:
            print(f'pop_dat: {e}', file=sys.stderr)
            rc = 1
            continue
        if a.list:
            print(f'{name}: {len(dat.order)} resources, index at {dat.index_offset:#x} '
                  f'({dat.index_length} bytes)')
            for rid in dat.order:
                off, size = dat.entries[rid]
                print(f'  {rid:5d}  at {off:#8x}  {size:6d} bytes')
        if a.extract:
            d = os.path.join(a.extract, name)
            os.makedirs(d, exist_ok=True)
            for rid in dat.order:
                with open(os.path.join(d, f'{rid}.bin'), 'wb') as fh:
                    fh.write(dat.resource(rid))
            print(f'{name}: {len(dat.order)} resources -> {d}')
        if a.selftest:
            try:
                n = dat.verify()
                print(f'{name:14} {n:4d} resources, every checksum matches')
            except DatError as e:
                print(f'pop_dat: {e}', file=sys.stderr)
                rc = 1
    if a.selftest:
        print('pop_dat selftest:', 'ok' if rc == 0 else 'FAIL')
    return rc


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
