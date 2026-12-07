#!/usr/bin/env python3
"""Generate the NDS banner (banner.bin) from the source icon PNG.

ndstool 2.3.1 mis-converts BMP banners (requires a palette but renders
8bpp input as a grayscale ramp), so we build the v1 banner binary
ourselves: 16-color dithered palette + 4bpp tiled bitmap + UTF-16 titles.
"""
import struct
import sys

from PIL import Image

SRC = sys.argv[1] if len(sys.argv) > 1 else \
    '/mnt/vibefs/uploads/03929b06-4957-43ee-91bf-7009548b0f03/SKpAKyhH-free-meteo-ios-icon-svg-download-png-461610.png'
DST = sys.argv[2] if len(sys.argv) > 2 else 'banner.bin'

TITLE1 = 'Meteo DS'
TITLE2 = 'weather for Nintendo DS'
TITLE3 = 'open-meteo / wttr.in'

im = Image.open(SRC).convert('RGBA')
if im.size != (32, 32):
    im = im.resize((32, 32), Image.LANCZOS)
px = im.load()

opaque = []
grid = [[None] * 32 for _ in range(32)]
for y in range(32):
    for x in range(32):
        r, g, b, a = px[x, y]
        if a < 128:
            grid[y][x] = None
        else:
            grid[y][x] = (r, g, b)
            opaque.append((r, g, b))

# k-means to 15 colors
import random
random.seed(7)
cents = random.sample(sorted(set(opaque)), min(15, len(set(opaque)))) if opaque else []
cent = [tuple(c) for c in cents]

def dist2(a, b):
    return (a[0]-b[0])**2 + (a[1]-b[1])**2 + (a[2]-b[2])**2

for _ in range(12):
    sums = [[0, 0, 0, 0] for _ in cent]
    for p in opaque:
        i = min(range(len(cent)), key=lambda k: dist2(p, cent[k]))
        s = sums[i]
        s[0] += p[0]; s[1] += p[1]; s[2] += p[2]; s[3] += 1
    for i, s in enumerate(sums):
        if s[3]:
            cent[i] = (s[0] // s[3], s[1] // s[3], s[2] // s[3])
# dedupe
seen = set(); uniq = []
for c in cent:
    if c not in seen:
        seen.add(c); uniq.append(c)
cent = uniq[:15]

# Floyd-Steinberg dithering over opaque pixels only
err = [[(0.0, 0.0, 0.0)] * 32 for _ in range(32)]
dith = [[0] * 32 for _ in range(32)]
for y in range(32):
    for x in range(32):
        c = grid[y][x]
        if c is None:
            continue
        er, eg, eb = err[y][x]
        r = min(255, max(0, c[0] + er))
        g = min(255, max(0, c[1] + eg))
        b = min(255, max(0, c[2] + eb))
        k = min(range(len(cent)), key=lambda kk: dist2((r, g, b), cent[kk]))
        dith[y][x] = k + 1  # palette index 0 = transparent
        dr, dg, db = r - cent[k][0], g - cent[k][1], b - cent[k][2]
        for dx, dy, w in ((1, 0, 7.0/16), (-1, 1, 3.0/16), (0, 1, 5.0/16), (1, 1, 1.0/16)):
            nx, ny = x + dx, y + dy
            if 0 <= nx < 32 and 0 <= ny < 32 and grid[ny][nx] is not None:
                pr, pg, pb = err[ny][nx]
                err[ny][nx] = (pr + dr * w, pg + dg * w, pb + db * w)

# palette: index 0 transparent, 1..15 icon colors, BGR555
pal = [0]
for c in cent:
    r = min(31, c[0] * 31 // 255)
    g = min(31, c[1] * 31 // 255)
    b = min(31, c[2] * 31 // 255)
    pal.append(r | (g << 5) | (b << 10))
while len(pal) < 16:
    pal.append(0)

# 4bpp tiled bitmap: 4x4 tiles of 8x8, low nibble = first pixel
tiles = bytearray()
for t in range(16):
    ty, tx = divmod(t, 4)
    for row in range(8):
        for col in range(0, 8, 2):
            lo = dith[ty * 8 + row][tx * 8 + col]
            hi = dith[ty * 8 + row][tx * 8 + col + 1]
            tiles.append(lo | (hi << 4))

# titles: 3 lines x 32 u16 chars (ndstool layout)
titles = []
for s in (TITLE1, TITLE2, TITLE3):
    t = [ord(c) for c in s[:32]] + [0] * (32 - min(32, len(s)))
    titles.append(t)
while len(titles) < 3:
    titles.append([0] * 32)

body = struct.pack('<16H', *pal) + bytes(tiles)
for t in titles:
    body += struct.pack('<32H', *t)

banner = bytearray(0x840)
banner[0x20:0x20 + len(body)] = body
struct.pack_into('<H', banner, 0, 1)  # version 1

# CRC-16/ARC (poly 0xA001, init 0xFFFF) over 0x20..0x840, as ndstool does
def crc16(data):
    crc = 0xFFFF
    for byte in data:
        crc ^= byte
        for _ in range(8):
            crc = (crc >> 1) ^ 0xA001 if crc & 1 else crc >> 1
    return crc

struct.pack_into('<H', banner, 2, crc16(banner[0x20:0x840]))
open(DST, 'wb').write(bytes(banner))
print('wrote %s (%d colors + transparent)' % (DST, len(cent)))
