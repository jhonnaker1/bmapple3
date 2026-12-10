#!/usr/bin/env python3
#
# Draws the desktop app's icon (an original drawing: a computer with a
# green screen; no Apple artwork) and writes, in src/desktop/icon/:
#
#   bmapple3.png    1024x1024, for the Mac's .icns and Linux
#   bmapple3.ico    Windows (PNGs inside, 16 to 256)
#   bmapple3.icns   macOS (with iconutil, on a Mac)
#   icon64.h        64x64 RGBA for SDL_SetWindowIcon (Linux's window)
#
#   python3 tools/make_icon.py
#
# Needs only Python's standard library (and sips/iconutil on a Mac).
#
# This file is part of BMApple3. See LICENSE for licensing details.

import os
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "src", "desktop", "icon")


def rounded_box(px, py, x0, y0, x1, y1, r):
    """Signed distance from (px, py) to a rounded rectangle."""
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    hx, hy = (x1 - x0) / 2 - r, (y1 - y0) / 2 - r
    dx, dy = abs(px - cx) - hx, abs(py - cy) - hy
    ox, oy = max(dx, 0.0), max(dy, 0.0)
    return (ox * ox + oy * oy) ** 0.5 + min(max(dx, dy), 0.0) - r


def coverage(d, scale):
    return min(max(0.5 - d * scale, 0.0), 1.0)


def blend(dst, src, a):
    return tuple(dst[i] * (1 - a) + src[i] * a for i in range(3))


def draw(size):
    s = size / 1024.0
    shapes = [
        # (colour, x0, y0, x1, y1, radius) in 1024 units, back to front
        ((38, 42, 54), 64, 64, 960, 960, 180),        # tile
        ((214, 204, 182), 170, 170, 854, 640, 60),    # monitor case
        ((20, 22, 20), 222, 218, 802, 590, 34),       # screen
        ((196, 186, 164), 230, 690, 794, 760, 24),    # stand
        ((214, 204, 182), 150, 770, 874, 880, 40),    # keyboard
    ]
    green = (90, 230, 110)
    lines = [  # text on the screen: a prompt and a cursor
        (270, 270, 560, 312), (270, 350, 700, 392), (270, 430, 480, 472),
        (270, 510, 310, 552),
    ]
    keys = []
    for row in range(2):
        for col in range(12):
            x = 190 + col * 54
            y = 795 + row * 40
            keys.append((x, y, x + 42, y + 28))
    pix = bytearray(size * size * 4)
    for j in range(size):
        py = (j + 0.5) / s
        for i in range(size):
            px = (i + 0.5) / s
            rgb = (0.0, 0.0, 0.0)
            alpha = 0.0
            for col, x0, y0, x1, y1, r in shapes:
                a = coverage(rounded_box(px, py, x0, y0, x1, y1, r), s)
                if a > 0:
                    rgb = blend(rgb, col, a) if alpha > 0 else col
                    alpha = alpha + a * (1 - alpha)
            for x0, y0, x1, y1 in lines:
                a = coverage(rounded_box(px, py, x0, y0, x1, y1, 8), s)
                if a > 0:
                    rgb = blend(rgb, green, a)
            for x0, y0, x1, y1 in keys:
                a = coverage(rounded_box(px, py, x0, y0, x1, y1, 6), s)
                if a > 0:
                    rgb = blend(rgb, (150, 142, 124), a)
            o = (j * size + i) * 4
            pix[o:o + 4] = bytes((int(rgb[0] + 0.5), int(rgb[1] + 0.5), int(rgb[2] + 0.5),
                                  int(alpha * 255 + 0.5)))
    return pix


def png(size, pix):
    raw = b"".join(b"\0" + bytes(pix[y * size * 4:(y + 1) * size * 4]) for y in range(size))

    def chunk(kind, data):
        c = struct.pack(">I", len(data)) + kind + data
        return c + struct.pack(">I", zlib.crc32(kind + data) & 0xffffffff)
    return (b"\x89PNG\r\n\x1a\n"
            + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def ico(images):
    head = struct.pack("<HHH", 0, 1, len(images))
    offset = 6 + 16 * len(images)
    entries, blobs = b"", b""
    for size, data in images:
        entries += struct.pack("<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32,
                               len(data), offset)
        offset += len(data)
        blobs += data
    return head + entries + blobs


def main():
    os.makedirs(OUT, exist_ok=True)
    sizes = [16, 32, 48, 64, 128, 256, 1024]
    pngs = {}
    for size in sizes:
        print("drawing", size, file=sys.stderr)
        pix = draw(size)
        pngs[size] = png(size, pix)
        if size == 64:
            with open(os.path.join(OUT, "icon64.h"), "w") as f:
                f.write("/* 64x64 RGBA, made by tools/make_icon.py */\n")
                f.write("static const unsigned char icon64[64 * 64 * 4] = {\n")
                for k in range(0, len(pix), 16):
                    f.write("\t" + ", ".join(str(b) for b in pix[k:k + 16]) + ",\n")
                f.write("};\n")
    with open(os.path.join(OUT, "bmapple3.png"), "wb") as f:
        f.write(pngs[1024])
    with open(os.path.join(OUT, "bmapple3.ico"), "wb") as f:
        f.write(ico([(n, pngs[n]) for n in (16, 32, 48, 256)]))
    if shutil.which("iconutil"):
        tmp = tempfile.mkdtemp()
        iconset = os.path.join(tmp, "bmapple3.iconset")
        os.makedirs(iconset)
        names = {16: ["16x16"], 32: ["16x16@2x", "32x32"], 64: ["32x32@2x"],
                 128: ["128x128"], 256: ["128x128@2x", "256x256"]}
        for size, ns in names.items():
            for n in ns:
                with open(os.path.join(iconset, "icon_%s.png" % n), "wb") as f:
                    f.write(pngs[size])
        big = draw(512)
        with open(os.path.join(iconset, "icon_256x256@2x.png"), "wb") as f:
            f.write(png(512, big))
        with open(os.path.join(iconset, "icon_512x512.png"), "wb") as f:
            f.write(png(512, big))
        with open(os.path.join(iconset, "icon_512x512@2x.png"), "wb") as f:
            f.write(pngs[1024])
        subprocess.check_call(["iconutil", "-c", "icns", iconset, "-o",
                               os.path.join(OUT, "bmapple3.icns")])
        shutil.rmtree(tmp)


if __name__ == "__main__":
    main()
