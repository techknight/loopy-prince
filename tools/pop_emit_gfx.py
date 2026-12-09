#!/usr/bin/env python3
# Prince of Persia for the Casio Loopy
# Copyright (C) 2026 Derek Quenneville
# SPDX-License-Identifier: GPL-2.0-or-later
"""The image sets as the cartridge carries them: 4:5 phase variants.

    python3 tools/pop_emit_gfx.py --stats                  # ROM cost per set
    python3 tools/pop_emit_gfx.py --emit src/pop_gen       # pop_gfx.h, pop_gfx_blob.s, pop_gfx.bin

The port composes a 256-wide frame by dropping every source column x with
x % 5 == 4 (DIFFERENCES.md "Screen"). An image drawn at original column x
keeps its columns i with (x + i) % 5 != 4, so each image is stored in
**five variants**, one per phase p = x % 5, variant p dropping the columns
i with (i + p) % 5 == 4. The blitter picks variant x % 5 and draws it at
x - x // 5 (pop_screen.h POP_DROP5_X).

Pixels are the decoder's raw values (pop_gfx.py): 4bpp nibbles (0 =
transparent in the masked modes; the palette bank is added at draw time
as the VGA expansion did), 1bpp bits stored as nibbles 0/1 and expanded to
0x00/0xFF at draw time. Two pixels to a byte, rows padded to a whole
byte, so a variant is (w' + 1) / 2 * h bytes.

Layout: one binary blob (pop_gfx.bin, `.incbin`'d by pop_gfx.s into
.rodata) and a header of tables:

    typedef struct { uint16_t h, w; uint16_t ws[5]; uint8_t bpp; uint32_t off[5]; } pop_image_t;
    typedef struct { uint16_t count; const pop_image_t *img; const uint16_t *pal; } pop_set_t;

A set's images are 1-based (img[0] is index 1) like the game's tables; an
empty image has h == 0. The palette is the set header's, as RGB555.
"""
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)

from pop_files import Files, FilesError  # noqa: E402
from pop_dat import Dat  # noqa: E402
from pop_gfx import Image, ImageSet  # noqa: E402
from pop_unpack import unpack  # noqa: E402

# (name, archive, header id, extra patch base or None)
# The sets drawn mirrored as well: the character sets face left in the
# files and list_draw_sprite 1000:B4D8 flips them (DS:269A per slot) to
# face right, so both directions are pre-scaled (a flipped image drops
# other columns than the unflipped one at the same x).
FLIPPED = {'font', 'kid', 'guard', 'fat', 'skel', 'shadow', 'vizier', 'pv800', 'pv850', 'pv900'}   # the cutscenes' princess, vizier and mouse are characters too (slots 3 and 4, DS:269A)

# The pictures of text, by (set, 1-based image): TITLE.DAT 40's story pages
# and credits (1000:19B8's images 1..4), 50's captions ("presents", "a
# game by") and copyright line (its 1, 2, 4). Their dropped columns are
# chosen line by line (text_keep).
TEXT_PICTURES = {('title40', 2), ('title40', 3), ('title40', 4), ('title40', 5),
                 ('title50', 2), ('title50', 3), ('title50', 5)}

# Pixels set by hand in a text picture's drawn variant, after the rules,
# where the user judged one still wrong: (set, image) -> {phase: [(column,
# row, value)]}, in the variant's own columns and rows. The pages are
# drawn at x 0x18 (phase 4).
TEXT_TOUCHUPS = {
    # the first story page: JAFFAR's first A, its crossbar meeting the left
    # stroke (2026-11-15, the user's picture of how it should look)
    ('title40', 2): {4: [(158, 30, 1)]},
}

SETS = [
    ('dungeon', 'VDUNGEON.DAT', 200, 1200),
    ('dungeon2', 'VDUNGEON.DAT', 360, None),
    ('palace', 'VPALACE.DAT', 200, 1200),
    ('palace2', 'VPALACE.DAT', 360, None),
    ('misc', 'PRINCE.DAT', 150, None),
    ('font', 'PRINCE.DAT', 700, None),
    ('kid', 'KID.DAT', 400, None),
    ('guard', 'GUARD.DAT', 750, None),
    ('fat', 'FAT.DAT', 750, None),
    ('skel', 'SKEL.DAT', 750, None),
    ('shadow', 'SHADOW.DAT', 750, None),
    ('vizier', 'VIZIER.DAT', 750, None),
    ('pv800', 'PV.DAT', 800, None),
    ('pv850', 'PV.DAT', 850, None),
    ('pv900', 'PV.DAT', 900, None),
    ('pv950', 'PV.DAT', 950, None),
    ('pv980', 'PV.DAT', 980, None),
    ('title40', 'TITLE.DAT', 40, None),
    ('title50', 'TITLE.DAT', 50, None),
]


def _opaque(rows, col):
    return {y for y, r in enumerate(rows) if r[col] & 0xF}


def _touch(a, b):
    return any(abs(y - z) <= 1 for y in a for z in b)


def bridge(rows, w, phase):
    """The port's (DIFFERENCES.md "Screen"): a thin line through a dropped
    column. For each run of pixels down a dropped column, the pixels of its
    two kept neighbours beside it (its rows and one more each way): when
    both sides have some and no pair of them touches -- a steep stroke, a
    sword's tip, that the column alone held together -- the run's pixels
    move into the left neighbour on the rows both neighbours leave clear,
    so the line stays joined. Anything else drops as the plain rule drops
    it."""
    rows = [list(r) for r in rows]
    h = len(rows)
    for c in range(1, w - 1):
        if (c + phase) % 5 != 4:
            continue
        y = 0
        while y < h:
            if not rows[y][c] & 0xF:
                y += 1
                continue
            a = y
            while y < h and rows[y][c] & 0xF:
                y += 1
            b = y - 1                       # the run is rows a..b
            near = range(max(0, a - 1), min(h, b + 2))
            left = {r for r in near if rows[r][c - 1] & 0xF}
            right = {r for r in near if rows[r][c + 1] & 0xF}
            if left and right and not _touch(left, right):
                for r in range(a, b + 1):
                    if not rows[r][c - 1] & 0xF and not rows[r][c + 1] & 0xF:
                        rows[r][c - 1] = rows[r][c]
    return rows


def text_damage(rows, w, c, band, splits_only=False):
    """What losing column c does to the letters over the rows `band`,
    counted where it happens: a gap one pixel wide that closes (two letters
    touch, a hole fills), a stroke one pixel wide that goes (a hole opens,
    a stem is cut), a thin line that splits (its run here was all that
    joined the two sides, as bridge finds); only the splits when asked."""
    def ink(r, k):
        return 0 <= k < w and bool(rows[r][k] & 0xF)

    n = 0
    for r in band:
        if splits_only:
            break
        if ink(r, c - 1) and ink(r, c + 1) and not ink(r, c):
            n += 1                          # a one-pixel gap closes
        elif not ink(r, c - 1) and not ink(r, c + 1) and ink(r, c):
            n += 1                          # a one-pixel stroke goes
    rs = list(band)
    i = 0
    while i < len(rs):
        if not ink(rs[i], c):
            i += 1
            continue
        j = i
        while j < len(rs) and ink(rs[j], c):
            j += 1
        near = [r for r in range(rs[i] - 1, rs[j - 1] + 2) if rs[0] <= r <= rs[-1]]
        left = {r for r in near if ink(r, c - 1)}
        right = {r for r in near if ink(r, c + 1)}
        if left and right and not _touch(left, right):
            n += 2                          # a thin line splits
        i = j
    return n


def text_keep(rows, w, phase, ink_value=None):
    # the letters alone: in the 4-bit captions and copyright line they are
    # colour 15 on a pattern (ink_value), in the 1-bit pages any set pixel
    rows = [[1 if ((v & 0xF) == ink_value if ink_value is not None else v & 0xF) else 0
             for v in r] for r in rows]
    return _text_keep(rows, w, phase)


def _text_keep(rows, w, phase):
    """The port's (DIFFERENCES.md "Screen"), for the pictures of text (the
    story pages, the credits, the title's captions and copyright line):
    which columns each row keeps. The width and every group of five
    columns stay as the plain rule has them -- each group still loses one
    column, centred on the plain rule's, so the letters stay where they
    were -- but which one is chosen for each line of text the group
    crosses (its rows with ink near the group, between rows without: a
    drop cap beside two lines leaves them two), the one whose loss changes
    the letters least; the plain rule's on a tie, never beside the last
    group's in the same rows."""
    h = len(rows)

    def px(y, c):
        return rows[y][c] & 0xF if 0 <= c < w else 0

    drops = [set() for _ in range(h)]       # each row's dropped columns
    # each group of five is centred on the plain rule's column
    c0 = (4 - phase) % 5 - 2 - 5
    for g in range(c0, w, 5):
        cols = [c for c in range(g, g + 5) if 0 <= c < w]
        default = [c for c in cols if (c + phase) % 5 == 4]
        if not default:
            continue                        # a part group at the edge loses none
        d = default[0]
        near = range(max(0, g - 4), min(w, g + 9))

        def inked(r):
            return any(px(r, c) for c in near)

        y = 0
        while y < h:
            if not inked(y):
                # no letter here: the plain column (or its neighbour, not
                # beside the last group's)
                drops[y].add(d if d - 1 not in drops[y] else d + 1 if d + 1 < w else d)
                y += 1
                continue
            a = y
            while y < h and inked(y):
                y += 1
            band = range(a, y)

            def blank(k):
                return 0 <= k < w and not any(px(r, k) for r in band)

            def change(c):
                # ink and background alike: a pixel both neighbours repeat
                # costs nothing, one that only one repeats (a stroke or a
                # gap two wide thins) 1, one neither repeats (a lone pixel,
                # a gap one wide) 10; a thin line's split 20. A column with
                # no ink at all is a space between words: the narrower the
                # space, the dearer it is to narrow
                if blank(c):
                    lo = hi = c
                    while blank(lo - 1):
                        lo -= 1
                    while blank(hi + 1):
                        hi += 1
                    run = hi - lo + 1
                    return {1: 200, 2: 60, 3: 30, 4: 8}.get(run, 0)
                n = 0
                for r in band:
                    # colours, not ink alone: the captions are letters on
                    # a pattern
                    v, lv, rv = px(r, c), px(r, c - 1), px(r, c + 1)
                    if v != lv and v != rv:
                        n += 10
                    elif v != lv or v != rv:
                        n += 1
                return n + 10 * text_damage(rows, w, c, band, splits_only=True)

            # the four columns the group's five become, as a true 4:5
            # shrink would cover them: output j takes original columns
            # g + 1.25 j .. g + 1.25 (j + 1), each by its overlap
            def target(r):
                t = []
                for j in range(4):
                    lo, hi = g + 1.25 * j, g + 1.25 * (j + 1)
                    s = 0.0
                    for c in range(int(lo), int(hi) + 1):
                        ov = min(hi, c + 1) - max(lo, c)
                        if ov > 0:
                            s += ov * (1 if px(r, c) else 0)
                    t.append(s / 1.25)
                return t

            targets = {r: target(r) for r in band}

            def error(c):
                kept = [k for k in range(g, g + 5) if k != c]
                e = 0.0
                for r in band:
                    t = targets[r]
                    for j, k in enumerate(kept):
                        v = 1 if px(r, k) else 0
                        e += (v - t[j]) ** 2
                # and the damage the shrink cannot weigh: a hole opened, a
                # gap closed, a line split
                return e + 20 * text_damage(rows, w, c, band)

            free = [c for c in cols if not any(c - 1 in drops[r] for r in band)] or [d]
            if len(cols) == 5:
                best = min(free, key=lambda c: (round(error(c), 6), abs(c - d)))
            else:
                best = min(free, key=lambda c: (change(c), abs(c - d)))
            for r in band:
                drops[r].add(best)
    return [[c for c in range(w) if c not in drops[r]] for r in range(h)]


def text_rescue(rows, w, keeps, ink_value=None):
    """After text_keep: a letter's pixel in a row's dropped column with no
    ink either side of it in that row (a one-pixel diagonal stroke crossing
    the whole group, which any choice cuts somewhere) moves into the kept
    column to its left, or else its right, where that is clear, so the
    stroke stays joined."""
    def ink(r, c):
        if not 0 <= c < w:
            return False
        v = rows[r][c] & 0xF
        return v == ink_value if ink_value is not None else bool(v)

    out = [list(r) for r in rows]
    for r, keep in enumerate(keeps):
        kept = set(keep)
        for c in range(w):
            if c in kept or not ink(r, c) or ink(r, c - 1) or ink(r, c + 1):
                continue
            for k in (c - 1, c + 1):
                if k in kept and not ink(r, k):
                    out[r][k] = rows[r][c]
                    break
    return out


def variant(img, phase, flipped=False, bridged=False, text=False, touchups=()):
    """The image's pixels (mirrored when asked) with the dropped columns
    removed, packed 4bpp; `bridged` keeps thin lines joined (bridge),
    `text` chooses the dropped columns line by line (text_keep),
    `touchups` sets pixels of the result by hand (TEXT_TOUCHUPS)."""
    keep = [i for i in range(img.w) if (i + phase) % 5 != 4]
    w = len(keep)
    rowbytes = (w + 1) // 2
    out = bytearray(rowbytes * img.h)
    rows = [r[::-1] if flipped else r for r in img.pixels]
    if bridged:
        rows = bridge(rows, img.w, phase)
    keeps = (text_keep(rows, img.w, phase, 15 if img.bpp == 4 else None) if text
             else [keep] * img.h)
    if text:
        rows = text_rescue(rows, img.w, keeps, 15 if img.bpp == 4 else None)
    for y, row in enumerate(rows):
        keep = keeps[y]
        assert len(keep) == w
        base = y * rowbytes
        for k, i in enumerate(keep):
            v = row[i] & 0xF
            if k & 1:
                out[base + k // 2] |= v
            else:
                out[base + k // 2] = v << 4
    for x, y, v in touchups:
        b = y * rowbytes + x // 2
        out[b] = (out[b] & 0xF0) | v if x & 1 else (out[b] & 0x0F) | (v << 4)
    return w, bytes(out)


def rgb555(t):
    r, g, b = t
    return ((r >> 1) << 10) | ((g >> 1) << 5) | (b >> 1)


class Emitted:
    def __init__(self):
        self.blob = bytearray()
        self.sets = []      # (name, count, [image records], palette)

    def add_set(self, name, dat, base, patch_base=None):
        if base in dat.entries:
            hdr = ImageSet(dat.resource(base))
            count, palette = hdr.count, hdr.vga
        else:
            # GUARD.DAT has no header resource (gfx.md): load_level
            # 1000:0E70 opens GUARD1.DAT (dungeon) or GUARD2.DAT (palace)
            # first, whose only resource is the set's header 750, so the
            # count and the palette come from there; the palace palette
            # is emitted beside it as pop_pal_guard2.
            hdr = ImageSet(Dat(self.files, 'GUARD1.DAT').resource(base))
            count, palette = hdr.count, hdr.vga
        records = []
        flips = []
        for i in range(1, count + 1):
            body = dat.resource(base + i)
            img = Image(body)
            # thin lines are kept joined (the swords, the bones, a few
            # tiles and props), but in the full-width paintings, left as
            # they are; the pictures of text drop their columns line by line
            text = (name, i) in TEXT_PICTURES
            bridged = not text and img.w < 320
            records.append(self.add_image(img, bridged=bridged, text=text,
                                          touchups=TEXT_TOUCHUPS.get((name, i), {})))
            if name in FLIPPED:
                flips.append(self.add_image(img, True, bridged))
        # The level patches (1CC8:12E8) are extra resources 1200+i; carried
        # as a second table so the level loader can swap them in.
        patches = []
        if patch_base is not None:
            for rid in dat.ids():
                if patch_base < rid <= patch_base + count:
                    pimg = Image(dat.resource(rid))
                    patches.append((rid - patch_base, self.add_image(pimg, bridged=pimg.w < 320)))
        self.sets.append((name, count, records, [rgb555(c) for c in palette], patches, flips))

    def add_image(self, img, flipped=False, bridged=False, text=False, touchups=None):
        if img.empty:
            return (0, img.w, 0, [0] * 5, [0] * 5)
        ws, offs = [], []
        # A full-width image is only ever drawn at x = 0: phase 0 serves
        # all five (the title screens, 320 wide, are 600 KB otherwise).
        phases = 1 if img.w >= 320 else 5
        for p in range(phases):
            w, data = variant(img, p, flipped, bridged, text, (touchups or {}).get(p, ()))
            ws.append(w)
            offs.append(len(self.blob))
            self.blob += data
        while len(ws) < 5:
            ws.append(ws[0])
            offs.append(offs[0])
        return (img.h, img.w, img.bpp, ws, offs)


# The executable's built-in text font (1CC8:388D: the font pointer
# [3152] starts as 1AEC:0000 of the load image, converted for the video
# mode by 1CC8:7D5E): `u8 first, u8 last, u16 height, u16 lead, u16 gap,
# u16 spacing, u16 offset[last - first + 1]`, each offset an image in the
# archives' format (1CC8:36BE draws one at pen_y - height and advances
# spacing + width; 1CC8:3E99 lays lines out height + lead + gap apart).
SYSFONT_IMAGE_OFFSET = 0x1AEC0


class SysFont:
    def __init__(self, exe_bytes):
        hdr = struct.unpack_from('<H', exe_bytes, 8)[0] * 16
        f = hdr + SYSFONT_IMAGE_OFFSET
        self.first, self.last = exe_bytes[f], exe_bytes[f + 1]
        self.height, self.lead, self.gap, self.spacing = struct.unpack_from('<4H', exe_bytes, f + 2)
        n = self.last - self.first + 1
        offs = struct.unpack_from('<%dH' % n, exe_bytes, f + 10)
        self.glyphs = []
        for o in offs:
            body = exe_bytes[f + o:f + o + 6 + 64 * 8]
            img = Image(body)
            if img.empty:
                # an empty glyph still has a width the pen advances by
                img.w = struct.unpack_from('<H', body, 2)[0]
            self.glyphs.append(img)


def build(files, names=None):
    e = Emitted()
    e.files = files
    for name, arch, base, patch in SETS:
        if names and name not in names:
            continue
        e.add_set(name, Dat(files, arch), base, patch)
    exe_bytes, _ = unpack(files.exe())
    e.sysfont = SysFont(exe_bytes)
    e.sets.append(('sysfont', len(e.sysfont.glyphs), [e.add_image(g) for g in e.sysfont.glyphs], [0] * 16, [], []))
    prince = Dat(files, 'PRINCE.DAT')
    e.extra = {rid: prince.resource(rid) for rid in (10, 20)}
    e.guard2 = ImageSet(Dat(files, 'GUARD2.DAT').resource(750)).vga
    return e


def emit(e, gen_dir, stamp):
    os.makedirs(gen_dir, exist_ok=True)
    with open(os.path.join(gen_dir, 'pop_gfx.bin'), 'wb') as fh:
        fh.write(e.blob)
    h = [stamp, '#ifndef POP_GFX_H', '#define POP_GFX_H', '#include <stdint.h>',
         'typedef struct { uint16_t h, w; uint16_t ws[5]; uint8_t bpp; uint32_t off[5]; } pop_image_t;',
         'typedef struct { uint16_t index; pop_image_t img; } pop_patch_t;',
         'typedef struct { uint16_t count, npatch; const pop_image_t *img; const pop_patch_t *patch; const uint16_t *pal; const pop_image_t *flip; } pop_set_t;',
         'extern const uint8_t *pop_gfx_blob;   /* the cart: the .incbin data; the host: the file, loaded at start */',
         f'#define POP_GFX_BLOB_SIZE {len(e.blob)}u']
    c = [stamp, '#include "pop_gfx.h"', '#ifndef POP_HOST', 'extern const uint8_t pop_gfx_blob_data[];', 'const uint8_t *pop_gfx_blob = pop_gfx_blob_data;', '#else', 'const uint8_t *pop_gfx_blob;', '#endif', '']

    def rec(r):
        hh, ww, bpp, ws, offs = r
        return f'{{ {hh}, {ww}, {{ {", ".join(str(v) for v in ws)} }}, {bpp}, {{ {", ".join(str(v) for v in offs)} }} }}'
    for name, count, records, pal, patches, flips in e.sets:
        h.append(f'extern const pop_set_t pop_set_{name};')
        c.append(f'static const pop_image_t pop_set_{name}_img[{count}] = {{')
        c.append(',\n'.join('  ' + rec(r) for r in records))
        c.append('};')
        if flips:
            c.append(f'static const pop_image_t pop_set_{name}_flip[{count}] = {{')
            c.append(',\n'.join('  ' + rec(r) for r in flips))
            c.append('};')
        c.append(f'static const uint16_t pop_set_{name}_pal[16] = {{ ' + ', '.join(f'0x{v:04x}' for v in pal) + ' };')
        if patches:
            c.append(f'static const pop_patch_t pop_set_{name}_patch[{len(patches)}] = {{')
            c.append(',\n'.join(f'  {{ {i}, {rec(r)} }}' for i, r in patches))
            c.append('};')
        c.append(f'const pop_set_t pop_set_{name} = {{ {count}, {len(patches)}, pop_set_{name}_img, '
                 f'{"pop_set_" + name + "_patch" if patches else "0"}, pop_set_{name}_pal, '
                 f'{"pop_set_" + name + "_flip" if flips else "0"} }};')
        c.append('')
    # PRINCE.DAT resources 10 and 20: 7 and 5 palettes of 16 VGA colours
    # (load_level 1000:0E70 sends resource 20's to banks 5 and 6 on the
    # levels DS:03B2 names; resource 10 is the guard colours, R9).
    for rid, pname, count in ((10, 'pal10', 7), (20, 'pal20', 5)):
        body = e.extra[rid]
        h.append(f'extern const uint16_t pop_{pname}[{count}][16];')
        c.append(f'const uint16_t pop_{pname}[{count}][16] = {{')
        for k in range(count):
            vals = [rgb555(tuple(body[k * 48 + 3 * i:k * 48 + 3 * i + 3])) for i in range(16)]
            c.append('  { ' + ', '.join(f'0x{v:04x}' for v in vals) + ' },')
        c.append('};')
    sf = e.sysfont
    h.append(f'#define POP_SYSFONT_FIRST {sf.first}')
    h.append(f'#define POP_SYSFONT_LAST {sf.last}')
    h.append(f'#define POP_SYSFONT_HEIGHT {sf.height}')
    h.append(f'#define POP_SYSFONT_LEAD {sf.lead}')
    h.append(f'#define POP_SYSFONT_GAP {sf.gap}')
    h.append(f'#define POP_SYSFONT_SPACING {sf.spacing}')
    # GUARD2.DAT's header 750: the guard set's palette on the palace levels.
    h.append('extern const uint16_t pop_pal_guard2[16];')
    c.append('const uint16_t pop_pal_guard2[16] = { ' + ', '.join(f'0x{rgb555(v):04x}' for v in e.guard2) + ' };')
    h.append('#endif')
    with open(os.path.join(gen_dir, 'pop_gfx.h'), 'w', encoding='utf-8', newline='\n') as fh:
        fh.write('\n'.join(h) + '\n')
    with open(os.path.join(gen_dir, 'pop_gfx.c'), 'w', encoding='utf-8', newline='\n') as fh:
        fh.write('\n'.join(c) + '\n')
    s = [stamp.replace('//', '#'),
         '\t.section .rodata.pop_gfx,"a"', '\t.balign 4', '\t.global _pop_gfx_blob_data', '_pop_gfx_blob_data:',
         '\t.incbin "src/pop_gen/pop_gfx.bin"', '\t.balign 4', '']
    with open(os.path.join(gen_dir, 'pop_gfx_blob.s'), 'w', encoding='utf-8', newline='\n') as fh:
        fh.write('\n'.join(s))


def main(argv):
    import argparse
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--stats', action='store_true')
    ap.add_argument('--emit', metavar='DIR')
    a = ap.parse_args(argv)
    try:
        files = Files.open()
    except FilesError as ex:
        print(f'pop_emit_gfx: {ex}', file=sys.stderr)
        return 2
    e = build(files)
    if a.stats:
        total = 0
        for name, count, records, pal, patches in e.sets:
            def cost(r):
                return sum(((r[3][p] + 1) // 2) * r[0] for p in range(5) if p == 0 or r[4][p] != r[4][0])
            size = sum(cost(r) for r in records) + sum(cost(r) for _, r in patches)
            total += size
            print(f'{name:10} {count:4d} images, {len(patches):3d} patches: {size:8d} bytes')
        print(f'{"total":10} {total} bytes ({total / 1048576:.2f} MB)')
    if a.emit:
        stamp = '// DO NOT' + ' COMMIT: generated by tools/pop_emit_gfx.py from the game\'s archives.'
        emit(e, a.emit, stamp)
        print(f'wrote {a.emit}/pop_gfx.h, pop_gfx_blob.s, pop_gfx.bin ({len(e.blob)} bytes)')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
