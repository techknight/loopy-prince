#!/usr/bin/env python3
"""A frame dump of `pophost trace ... FRAME.bin` (256 RGB555 words then
the 256x200 canvas) as a PNG, stretched back to 320 wide for comparing
with the original's screenshots (the dropped columns are duplicated).

    python3 tools/pop_frame_png.py FRAME.bin OUT.png [--wide]
"""
import struct
import sys

from PIL import Image

data = open(sys.argv[1], 'rb').read()
pal = struct.unpack('<256H', data[:512])
canvas = data[512:512 + 256 * 200]
rgb = [((v >> 10 & 31) << 3, (v >> 5 & 31) << 3, (v & 31) << 3) for v in pal]
img = Image.new('RGB', (256, 200))
img.putdata([rgb[c] for c in canvas])
if '--wide' in sys.argv:
    wide = Image.new('RGB', (320, 200))
    px = img.load()
    for y in range(200):
        for x in range(320):
            sx = x - x // 5 if x % 5 != 4 else x - x // 5 - 1
            wide.putpixel((x, y), px[min(sx, 255), y])
    img = wide
img.save(sys.argv[2])
print('wrote', sys.argv[2])
