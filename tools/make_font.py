#!/usr/bin/env python3
#
# make_font.py - makes BMApple3's menu font, src/port/font_trs.h, from
# SDLTRS's TRS-80 character sets (third_party/sdltrs/src/trs_chars.c): the
# characters 0x20-0x7e of one of its sets, by default 8 (the Model 4's).
# SDLTRS keeps a line's leftmost pixel in bit 0; font_trs.h has it in bit 7.
#
#   python3 tools/make_font.py [set]
#
# This file is part of BMApple3, a bare metal TRS-80 emulator for the
# Raspberry Pi. See LICENSE for licensing details.
#
import os, re, sys

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
src = os.path.join(root, 'third_party', 'sdltrs', 'src', 'trs_chars.c')
want = int(sys.argv[1]) if len(sys.argv) > 1 else 8

text = open(src).read()
body = text[text.index('trs_char_data'):]
sets, current = [], None
for line in body.splitlines():
    if re.match(r'\s*/\*\s*CG \d+', line):
        current = []
        sets.append(current)
    m = re.match(r'\s*\{([0-9a-fA-Fx, ]+)\}', line)
    if m and current is not None:
        current.append([int(v, 16) for v in m.group(1).split(',') if v.strip()])
glyphs = sets[want]
assert len(glyphs) >= 0x7f, len(glyphs)

out = os.path.join(root, 'src', 'port', 'font_trs.h')
with open(out, 'w') as f:
    f.write('/*\n * font_trs.h - BMApple3\'s menu font: characters 0x20-0x7e of SDLTRS\'s\n'
            ' * TRS-80 character set %d (trs_chars.c, from xtrs: Tim Mann and others),\n'
            ' * 12 lines of 8 pixels each, the leftmost in bit 7. Made by tools/make_font.py.\n */\n\n' % want)
    f.write('static const uint8_t font_trs[95][12] = {\n')
    for c in range(0x20, 0x7f):
        rows = [int(format(r, '08b')[::-1], 2) for r in glyphs[c]]
        f.write('\t{%s}, /* %r */\n' % (','.join('0x%02x' % r for r in rows), chr(c)))
    f.write('};\n')
print('wrote', out)
