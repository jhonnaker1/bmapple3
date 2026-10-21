#!/usr/bin/env python3
#
# make_test_rom.py - a stand-in for the TI-99/4A's console ROM, for the PC
# tests (run_tests.sh), which can't ship Texas Instruments' own.
#
#   tools/hostsim/make_test_rom.py FOLDER
#
# writes FOLDER/994arom.bin (8K) and FOLDER/994agrom.bin (empty GROMs), the
# files BMTI994A makes its TI-994A.ctg from (src/port/roms_make.cpp), as it
# would from the real ones. The ROM is a small TMS9900 program, assembled
# here: it sets the TMS9918A up in graphics mode with a cyan backdrop and
# draws 16 vertical bars, colours 1 to 15 and the backdrop; then over and
# over it reads the keyboard (columns 0 to 5, through the TMS9901, with the
# Alpha Lock line off): while any key is down the backdrop is dark red and
# the sound chip plays 440 Hz, and when none is, cyan and silence.
#
# This file is part of BMTI994A, a bare metal TI-99/4A emulator for the
# Raspberry Pi. See LICENSE for licensing details.
#

import os
import struct
import sys

VDPWD, VDPWA, SOUND = 0x8C00, 0x8C02, 0x8400

code = []      # words
labels = {}
fixups = []    # (index of the jump word, label)


def here():
    return 0x0024 + 2 * len(code)


def w(*words):
    code.extend(v & 0xFFFF for v in words)


def label(name):
    labels[name] = here()


def jump(op, name):
    fixups.append((len(code), name))
    w(op)


def li(r, v): w(0x0200 | r, v)
def movb_r_sym(r, addr): w(0xD800 | r, addr)          # MOVB Rr,@addr
def movb_inc_sym(r, addr): w(0xD830 | r, addr)        # MOVB *Rr+,@addr
def mov(s, d): w(0xC000 | d << 6 | s)
def andi(r, v): w(0x0240 | r, v)
def ci(r, v): w(0x0280 | r, v)
def inc(r): w(0x0580 | r)
def dec(r): w(0x0600 | r)
def clr(r): w(0x04C0 | r)
def seto(r): w(0x0700 | r)
def swpb(r): w(0x06C0 | r)
def srl(r, n): w(0x0900 | n << 4 | r)
def sla(r, n): w(0x0A00 | n << 4 | r)
def ldcr(r, n): w(0x3000 | n << 6 | r)
def stcr(r, n): w(0x3400 | n << 6 | r)
def sbo(n): w(0x1D00 | n)


def vdp_byte(v):
    li(0, v << 8)
    movb_r_sym(0, VDPWD)


def vdp_address(a):
    li(0, (a & 0xFF) << 8)
    movb_r_sym(0, VDPWA)
    li(0, (0x40 | a >> 8) << 8)
    movb_r_sym(0, VDPWA)


def vdp_register(reg, v):
    li(0, v << 8)
    movb_r_sym(0, VDPWA)
    li(0, (0x80 | reg) << 8)
    movb_r_sym(0, VDPWA)


def sound(*bytes_):
    for b in bytes_:
        li(0, b << 8)
        movb_r_sym(0, SOUND)


w(0x0300, 0)                    # LIMI 0
w(0x02E0, 0x8300)               # LWPI >8300
# The registers: graphics mode, 16K, display on, no interrupt; names at
# >0000, colours >0380, patterns >0800, sprites >0300; black on cyan.
for reg, v in enumerate([0x00, 0xC0, 0x00, 0x0E, 0x01, 0x06, 0x00, 0x17]):
    vdp_register(reg, v)
sound(0x9F, 0xBF, 0xDF, 0xFF)   # all four voices silent

# The names: column c shows character (c / 2) * 8, one colour group each.
vdp_address(0x0000)
clr(3)
label("names")
mov(3, 4)
andi(4, 31)
srl(4, 1)
sla(4, 3)
swpb(4)
movb_r_sym(4, VDPWD)
inc(3)
ci(3, 768)
jump(0x1600, "names")           # JNE
vdp_byte(0xD0)                  # >0300: no sprites

# The colours: group g in colour g + 1 on the backdrop (the last, 0, is
# the backdrop itself).
vdp_address(0x0380)
clr(3)
label("colours")
mov(3, 4)
inc(4)
andi(4, 15)
sla(4, 4)
swpb(4)
movb_r_sym(4, VDPWD)
inc(3)
ci(3, 32)
jump(0x1600, "colours")

# Every pattern solid.
vdp_address(0x0800)
li(0, 0xFF00)
li(3, 2048)
label("patterns")
movb_r_sym(0, VDPWD)
dec(3)
jump(0x1600, "patterns")

clr(12)
sbo(21)                         # the Alpha Lock line off

label("main")
clr(5)
clr(6)
label("scan")
li(12, 0x0024)
mov(6, 1)
swpb(1)
ldcr(1, 3)                      # the column
li(12, 0x0006)
stcr(1, 8)                      # its rows, a key down is 0
andi(1, 0xFF00)
ci(1, 0xFF00)
jump(0x1300, "nokey")           # JEQ
seto(5)
label("nokey")
inc(6)
ci(6, 6)
jump(0x1600, "scan")
mov(5, 5)
jump(0x1300, "up")
vdp_register(7, 0x16)           # a key: dark red, 440 Hz
sound(0x8E, 0x0F, 0x90)
jump(0x1000, "main")            # JMP
label("up")
vdp_register(7, 0x17)
sound(0x9F)
jump(0x1000, "main")

for index, name in fixups:
    disp = (labels[name] - (0x0024 + 2 * index + 2)) // 2
    assert -128 <= disp < 128, name
    code[index] |= disp & 0xFF

rom = bytearray(0x2000)
# The reset vector (workspace, start) and level 1's (unused: LIMI 0).
struct.pack_into(">HHHH", rom, 0, 0x83E0, 0x0024, 0x83C0, 0x0024)
for i, word in enumerate(code):
    struct.pack_into(">H", rom, 0x0024 + 2 * i, word)

folder = sys.argv[1] if len(sys.argv) > 1 else "."
os.makedirs(folder, exist_ok=True)
with open(os.path.join(folder, "994arom.bin"), "wb") as f:
    f.write(rom)
with open(os.path.join(folder, "994agrom.bin"), "wb") as f:
    f.write(bytes(0x6000))
