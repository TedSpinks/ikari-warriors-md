#!/usr/bin/env python3
"""Arcade inputs from the player's own Ikari Warriors arcade ROM set (optional).

The text font: ROM p7.3b (16 KB, 8x8 tiles, 4 bits per pixel, one tile per character code). The arcade monitor stands
vertically, so each tile is stored turned by 90 degrees. Four ink values are used: 12 black, 10 blue-grey, 2 light grey,
4 green, which become the font's colour indices 0..3.

Usage: extract_arcade.py p7.3b OUTDIR     (writes OUTDIR/demo/data/hud/arcade_font.json)
"""
import sys, os, json, hashlib

SHA1_P7 = '6c07323cc243df4c5c30bc0daedbff3887309f65'   # p7.3b of the ikari set (FBNeo/MAME CRC a7eb4917)
CHARS = '!-.0123456789:ABCDEFGHIJKLMNOPQRSTUVWXYZ'
INK = {12: 0, 10: 1, 2: 2, 4: 3}
XO = [4, 0, 12, 8, 20, 16, 28, 24]          # bit position of each pixel in a 32-bit row (nibbles swapped in each byte)


def glyph(rom, code):
    bit = lambda b: (rom[b >> 3] >> (7 - (b & 7))) & 1
    t = [[sum(bit(code * 256 + y * 32 + XO[x] + p) << p for p in range(4)) for x in range(8)] for y in range(8)]
    # turn by 90 degrees (as numpy.rot90: the last column becomes the first row)
    return [[INK[t[y][7 - r]] for y in range(8)] for r in range(8)]


def main():
    rom = open(sys.argv[1], 'rb').read()
    if hashlib.sha1(rom).hexdigest() != SHA1_P7:
        sys.exit('p7.3b: unexpected checksum (wrong file or a different board revision)')
    font = {ch: glyph(rom, ord(ch)) for ch in CHARS}
    p = os.path.join(sys.argv[2], 'demo/data/hud/arcade_font.json')
    os.makedirs(os.path.dirname(p), exist_ok=True)
    json.dump(font, open(p, 'w'))
    print('arcade font: %d characters' % len(font))


if __name__ == '__main__':
    main()
