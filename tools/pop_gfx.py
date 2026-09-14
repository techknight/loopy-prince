#!/usr/bin/env python3
# Prince of Persia for the Casio Loopy
# Copyright (C) 2026 Derek Quenneville
# SPDX-License-Identifier: GPL-2.0-or-later
"""The game's images and palettes, decoded the way PRINCE.EXE decodes them.

    from pop_gfx import Image, ImageSet, is_image
    img = Image(dat.resource(401))     # img.w, img.h, img.bpp, img.pixels (rows of ints)
    pal = ImageSet(dat.resource(400))  # pal.count, pal.vga (16 (r,g,b) 6-bit triplets)

    python3 tools/pop_gfx.py --png build/gfx        # a sheet per archive, for eyes
    python3 tools/pop_gfx.py --dump KID.DAT 401     # one image as text
    python3 tools/pop_gfx.py --report               # what every resource is
    python3 tools/pop_gfx.py --selftest             # decode everything, check the golden
    python3 tools/pop_gfx.py --write-golden

Formats, from the image module in the executable (notes/docs/gfx.md; Ghidra
addresses, base segment 0x1000):

  * An image resource: `u16 height, u16 width, u16 flags`, then the packed
    rows.  Bits 12-14 of flags are the bits per pixel minus one when bit 15
    is set, else the image is 1 bit per pixel (`1CC8:83F6`: row bytes =
    (bpp * width + 7) / 8); bits 8-11 select the unpacker (`1CC8:7C54`):
      0  stored          rows copied
      1  RLE             `1CC8:75AC`: a signed count byte n; n < 0 repeats the
                         next byte -n times, else copies n+1 literal bytes
      2  RLE, columns    `1CC8:75E2`: the same stream, written down the
                         columns (each byte advances one row; after `height`
                         bytes, back to the top of the next column)
      3  LZ              `1CC8:79C0`: a 1024-byte ring initialised to zero,
                         written from position 0x3BE; flag bytes read one bit
                         at a time, low bit first; bit 1 = one literal byte,
                         bit 0 = two bytes b0 b1: copy ((b0 >> 2) + 3) bytes
                         from ring position ((b0 << 8 | b1) & 0x3FF)
      4  LZ, columns     `1CC8:7A73`: the same, written down the columns
    Unpacking stops after `height * rowbytes` output bytes.  A resource
    whose height is zero is an empty image (`1CC8:1216`).
  * The VGA conversion to one byte per pixel (`1CC8:81B6`): 4bpp nibbles,
    high nibble first, each nonzero one plus 16 times the palette bank
    (`1CC8:77FC`); 8bpp bytes keep their low nibble and have their high
    nibble remapped through the bank list (`1CC8:8450`); 1bpp bits become
    0x00 / 0xFF (`1CC8:777D`, the pair at `1CC8:77FA`).  This module keeps
    the raw values (0..15 for 4bpp, 0 = transparent) and leaves the bank
    to the port's own palette plan.
  * An image-set header resource (`1CC8:104A` reads it into a local; the
    images are the `count` ids after the header's own): `u8 count`,
    `u16 default_banks`, `u8 colours`, then at +4 the VGA palette, 16 RGB
    triplets of 6-bit values (`1CC8:8572` sends 16 entries per bank to the
    DAC from +4 + 48 * k); the 48 bytes at +52 serve the CGA/EGA/Tandy
    conversions (`1CC8:80AA`) and are not decoded here.
"""
import hashlib
import os
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)

from pop_files import Files, FilesError  # noqa: E402
from pop_dat import Dat, DAT_NAMES  # noqa: E402

GOLDEN = os.path.join(REPO, 'test', 'golden', 'gfx_sha1.txt')

IMAGE_DATS = ['KID.DAT', 'GUARD.DAT', 'FAT.DAT', 'SKEL.DAT', 'SHADOW.DAT', 'VIZIER.DAT',
              'PV.DAT', 'VDUNGEON.DAT', 'VPALACE.DAT', 'TITLE.DAT', 'PRINCE.DAT']


class GfxError(Exception):
    pass


# --- unpackers (1CC8:7C54) -------------------------------------------------

def unpack_rle(src, n):
    out = bytearray()
    i = 0
    while len(out) < n:
        if i >= len(src):
            raise GfxError('RLE stream ran out')
        c = src[i]
        i += 1
        if c >= 0x80:
            cnt = 0x100 - c
            out += bytes([src[i]]) * min(cnt, n - len(out))
            i += 1
        else:
            cnt = min(c + 1, n - len(out))
            out += src[i:i + cnt]
            i += cnt
    return bytes(out[:n])


def unpack_lz(src, n):
    ring = bytearray(0x400)
    wp = 0x3BE
    out = bytearray()
    i = 0
    flags = 0
    nbits = 0
    while len(out) < n:
        if nbits == 0:
            if i >= len(src):
                raise GfxError('LZ stream ran out')
            flags = src[i]
            i += 1
            nbits = 8
        bit = flags & 1
        flags >>= 1
        nbits -= 1
        if bit:
            b = src[i]
            i += 1
            out.append(b)
            ring[wp] = b
            wp = (wp + 1) & 0x3FF
        else:
            b0, b1 = src[i], src[i + 1]
            i += 2
            pos = ((b0 << 8) | b1) & 0x3FF
            cnt = (b0 >> 2) + 3
            for _ in range(cnt):
                b = ring[pos]
                pos = (pos + 1) & 0x3FF
                out.append(b)
                ring[wp] = b
                wp = (wp + 1) & 0x3FF
                if len(out) == n:
                    break
    return bytes(out[:n])


def columns_to_rows(data, height, rowbytes):
    """The column-major unpackers write byte k to row k % height, column
    k // height; give the rows back in row-major order."""
    rows = bytearray(height * rowbytes)
    k = 0
    for c in range(rowbytes):
        for r in range(height):
            rows[r * rowbytes + c] = data[k]
            k += 1
    return bytes(rows)


UNPACKERS = {
    0: ('stored', False), 1: ('rle', False), 2: ('rle-columns', True),
    3: ('lz', False), 4: ('lz-columns', True),
}


class Image:
    def __init__(self, body):
        if len(body) < 2:
            raise GfxError('too short for an image')
        self.h = struct.unpack_from('<H', body, 0)[0]
        if self.h == 0:
            self.w = 0
            self.bpp = 0
            self.method = 0
            self.pixels = []
            self.empty = True
            return
        if len(body) < 6:
            raise GfxError('too short for an image header')
        self.empty = False
        self.w, self.flags = struct.unpack_from('<HH', body, 2)
        self.bpp = ((self.flags >> 12) & 7) + 1 if self.flags & 0x8000 else 1
        self.method = (self.flags >> 8) & 0xF
        if self.method not in UNPACKERS:
            raise GfxError(f'unknown unpack method {self.method}')
        self.rowbytes = (self.bpp * self.w + 7) >> 3
        n = self.h * self.rowbytes
        packed = body[6:]
        name, columns = UNPACKERS[self.method]
        if self.method == 0:
            data = packed[:n]
            if len(data) < n:
                raise GfxError('stored image shorter than its rows')
        elif self.method in (1, 2):
            data = unpack_rle(packed, n)
        else:
            data = unpack_lz(packed, n)
        if columns:
            data = columns_to_rows(data, self.h, self.rowbytes)
        self.rows = data
        self.pixels = [self._row(r) for r in range(self.h)]

    def _row(self, r):
        row = self.rows[r * self.rowbytes:(r + 1) * self.rowbytes]
        if self.bpp == 4:
            px = []
            for b in row:
                px.append(b >> 4)
                px.append(b & 0xF)
            return px[:self.w]
        if self.bpp == 8:
            return list(row[:self.w])
        if self.bpp == 1:
            px = []
            for b in row:
                for k in range(7, -1, -1):
                    px.append((b >> k) & 1)
            return px[:self.w]
        raise GfxError(f'{self.bpp} bits per pixel: no conversion read yet')


class ImageSet:
    """The header resource an image set begins with."""

    def __init__(self, body):
        if len(body) < 52:
            raise GfxError('too short for an image-set header')
        self.count = body[0]
        self.default_banks = struct.unpack_from('<H', body, 1)[0]
        self.colours = body[3]
        self.vga = [tuple(body[4 + 3 * i:7 + 3 * i]) for i in range(16)]
        self.tail = body[52:]


def is_image_set(body):
    return len(body) == 100 and body[0] != 0 and all(v < 64 for v in body[4:52])


def is_image(body):
    if len(body) < 2:
        return False
    h = struct.unpack_from('<H', body, 0)[0]
    if h == 0:
        return len(body) == 2
    if len(body) < 6:
        return False
    w, flags = struct.unpack_from('<HH', body, 2)
    return 0 < w <= 320 and h <= 200 and ((flags >> 8) & 0xF) in UNPACKERS and (flags & 0xFF) == 0


def classify(name, rid, body):
    if body[:4] == b'MThd':
        return 'midi'
    if is_image_set(body):
        return 'image-set'
    if is_image(body):
        return 'image'
    return 'other'


# --- PNG ---------------------------------------------------------------------

def rgb6(t):
    return tuple(min(255, v * 255 // 63) for v in t)


def write_png(path, w, h, rows_rgb):
    raw = b''.join(b'\0' + bytes(v for px in row for v in px) for row in rows_rgb)

    def chunk(tag, data):
        c = tag + data
        return struct.pack('>I', len(data)) + c + struct.pack('>I', zlib.crc32(c) & 0xFFFFFFFF)

    with open(path, 'wb') as fh:
        fh.write(b'\x89PNG\r\n\x1a\n')
        fh.write(chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)))
        fh.write(chunk(b'IDAT', zlib.compress(raw, 9)))
        fh.write(chunk(b'IEND', b''))


def sheet(images, palette, cols=16, gap=2, bg=(255, 0, 255)):
    """images: [(label, Image)]; -> (w, h, rows)"""
    cw = max([img.w for _, img in images] + [8])
    ch = max([img.h for _, img in images] + [8])
    n = len(images)
    rows_n = (n + cols - 1) // cols
    W = cols * (cw + gap) + gap
    H = rows_n * (ch + gap) + gap
    grid = [[bg] * W for _ in range(H)]
    for k, (_, img) in enumerate(images):
        x0 = gap + (k % cols) * (cw + gap)
        y0 = gap + (k // cols) * (ch + gap)
        for y in range(img.h):
            for x in range(img.w):
                v = img.pixels[y][x]
                if img.bpp == 1:
                    c = (255, 255, 255) if v else (0, 0, 0)
                else:
                    c = rgb6(palette[v & 15]) if v else (0, 0, 0)
                grid[y0 + y][x0 + x] = c
    return W, H, grid


# --- driving ---------------------------------------------------------------

def decode_all(files, names=None):
    """-> {name: [(rid, kind, obj)]}, decoding every image."""
    out = {}
    for name in names or IMAGE_DATS:
        dat = Dat(files, name)
        items = []
        for rid in dat.ids():
            body = dat.resource(rid)
            kind = classify(name, rid, body)
            obj = None
            if kind == 'image':
                obj = Image(body)
            elif kind == 'image-set':
                obj = ImageSet(body)
            items.append((rid, kind, obj, body))
        out[name] = items
    return out


def digest(decoded):
    """One SHA-1 line per archive over every decoded pixel and palette."""
    lines = []
    for name in sorted(decoded):
        h = hashlib.sha1()
        for rid, kind, obj, body in decoded[name]:
            if kind == 'image':
                h.update(struct.pack('<hHHBB', rid, obj.w, obj.h, obj.bpp, obj.method))
                for row in obj.pixels:
                    h.update(bytes(row))
            elif kind == 'image-set':
                h.update(struct.pack('<hB', rid, obj.count) + bytes(v for t in obj.vga for v in t))
        lines.append(f'{name} {h.hexdigest()}')
    return lines


def main(argv):
    import argparse
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--png', metavar='DIR')
    ap.add_argument('--dump', nargs=2, metavar=('DAT', 'ID'))
    ap.add_argument('--report', action='store_true')
    ap.add_argument('--selftest', action='store_true')
    ap.add_argument('--write-golden', action='store_true')
    a = ap.parse_args(argv)
    try:
        files = Files.open()
    except FilesError as e:
        print(f'pop_gfx: {e}', file=sys.stderr)
        return 2
    if a.dump:
        dat = Dat(files, a.dump[0])
        img = Image(dat.resource(int(a.dump[1])))
        print(f'{a.dump[0]} {a.dump[1]}: {img.w}x{img.h} {img.bpp}bpp method {img.method}')
        for row in img.pixels:
            print(''.join('.' if v == 0 else '0123456789ABCDEF'[v & 15] for v in row))
        return 0
    try:
        decoded = decode_all(files)
    except (GfxError, Exception) as e:
        print(f'pop_gfx: {e}', file=sys.stderr)
        return 1
    if a.report:
        for name, items in decoded.items():
            kinds = {}
            for rid, kind, obj, body in items:
                kinds[kind] = kinds.get(kind, 0) + 1
            print(f'{name:14} ' + ', '.join(f'{k} {v}' for k, v in sorted(kinds.items())))
            for rid, kind, obj, body in items:
                if kind == 'image-set':
                    print(f'    set {rid}: {obj.count} images, {obj.colours} colours, banks {obj.default_banks:#06x}')
                elif kind == 'other':
                    print(f'    other {rid}: {len(body)} bytes {body[:8].hex()}')
            methods = {}
            for rid, kind, obj, body in items:
                if kind == 'image' and not obj.empty:
                    key = (obj.bpp, obj.method)
                    methods[key] = methods.get(key, 0) + 1
            print('    images by (bpp, method): ' + ', '.join(f'{k}: {v}' for k, v in sorted(methods.items())))
    if a.png:
        os.makedirs(a.png, exist_ok=True)
        for name, items in decoded.items():
            pal = None
            group = []
            groups = []
            for rid, kind, obj, body in items:
                if kind == 'image-set':
                    if group:
                        groups.append((pal, group))
                    pal = obj.vga
                    group = []
                elif kind == 'image' and not obj.empty:
                    group.append((rid, obj))
            if group:
                groups.append((pal, group))
            for gi, (p, g) in enumerate(groups):
                p = p or [(0, 0, 0)] + [(63, 63, 63)] * 15
                W, H, grid = sheet(g, p)
                path = os.path.join(a.png, f'{name[:-4].lower()}_{gi}_{g[0][0]}.png')
                write_png(path, W, H, grid)
                print(f'{path}: {len(g)} images, {W}x{H}')
    if a.selftest or a.write_golden:
        lines = digest(decoded)
        if a.write_golden:
            os.makedirs(os.path.dirname(GOLDEN), exist_ok=True)
            with open(GOLDEN, 'w', encoding='utf-8', newline='\n') as fh:
                fh.write('# SHA-1 of the decoded pixels and palettes per archive (tools/pop_gfx.py)\n')
                fh.write('\n'.join(lines) + '\n')
            print(f'wrote {GOLDEN}')
        else:
            want = [l for l in open(GOLDEN, encoding='utf-8').read().splitlines()
                    if l and not l.startswith('#')]
            n = sum(1 for items in decoded.values() for _, k, _, _ in items if k == 'image')
            if want != lines:
                print('pop_gfx selftest: FAIL (decoded pixels differ from test/golden/gfx_sha1.txt)')
                for w_, g in zip(want, lines):
                    if w_ != g:
                        print(f'  golden {w_}\n  got    {g}')
                return 1
            print(f'pop_gfx selftest: ok ({n} images in {len(decoded)} archives)')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
