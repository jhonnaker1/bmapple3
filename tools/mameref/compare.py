#!/usr/bin/env python3
"""Compares a MAME apple3 snapshot (560x192 PNG) with a BMApple3 simulator
screenshot (560x384 PPM, each line twice), as the Pi shows colours (RGB565).

    python3 tools/mameref/compare.py snap/apple3/0000.png out/test/shot.ppm

Prints how many of the 107520 pixels differ; 0 is the same picture."""
import struct
import sys
import zlib


def read_png(path):
    data = open(path, 'rb').read()
    if data[:8] != b'\x89PNG\r\n\x1a\n':
        sys.exit(f'{path}: not a PNG')
    pos, idat, w = 8, b'', 0
    while pos < len(data):
        length, kind = struct.unpack('>I4s', data[pos:pos + 8])
        chunk = data[pos + 8:pos + 8 + length]
        if kind == b'IHDR':
            w, h, depth, ctype, _, _, interlace = struct.unpack('>IIBBBBB', chunk)
            if depth != 8 or ctype not in (2, 6) or interlace:
                sys.exit(f'{path}: only 8-bit RGB(A) PNGs')
            bpp = 3 if ctype == 2 else 4
        elif kind == b'IDAT':
            idat += chunk
        pos += 12 + length
    raw, stride = zlib.decompress(idat), w * bpp
    rows, prev = [], bytearray(stride)
    for y in range(h):
        f = raw[y * (stride + 1)]
        line = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            a = line[i - bpp] if i >= bpp else 0
            b = prev[i]
            c = prev[i - bpp] if i >= bpp else 0
            if f == 1: line[i] = (line[i] + a) & 255
            elif f == 2: line[i] = (line[i] + b) & 255
            elif f == 3: line[i] = (line[i] + (a + b) // 2) & 255
            elif f == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append([tuple(line[x * bpp:x * bpp + 3]) for x in range(w)])
        prev = line
    return rows


def read_ppm(path):
    parts = open(path, 'rb').read().split(b'\n', 3)
    w, h = map(int, parts[1].split())
    d = parts[3]
    return [[tuple(d[(y * w + x) * 3:(y * w + x) * 3 + 3]) for x in range(w)] for y in range(0, h, 2)]


def rgb565(c):
    return (c[0] >> 3, c[1] >> 2, c[2] >> 3)


mame, sim = read_png(sys.argv[1]), read_ppm(sys.argv[2])
diff = sum(1 for y in range(len(mame)) for x in range(len(mame[0]))
           if rgb565(mame[y][x]) != rgb565(sim[y][x]))
print(f'{diff} pixels differ')
