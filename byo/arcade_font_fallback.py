#!/usr/bin/env python3
"""Fallback when no arcade ROM set is given: write demo/data/hud/arcade_font.json (the build's text font) from the Amiga HUD font.

Usage: arcade_font_fallback.py font_16x8_4bpp.bin OUTDIR
The Amiga font (44 glyphs of 16x8 pixels, stored as two 8x8 cells, nibble = colour) has 0-9 : A-Z; its letters sit in the left cell. Each glyph's
lit pixels become colour 2 (light grey), the rest 0, on the same 8x8 grid the arcade font uses. ! - . are not in the Amiga font; they are drawn here.
"""
import sys, os, json

CHARS = '!-.0123456789:ABCDEFGHIJKLMNOPQRSTUVWXYZ'
AMI = ' 0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ'      # glyph k = chr(0x2f + k), space = 0
EXTRA = {
    '!': ['00010000', '00010000', '00010000', '00010000', '00010000', '00000000', '00010000', '00000000'],
    '-': ['00000000', '00000000', '00000000', '01111100', '00000000', '00000000', '00000000', '00000000'],
    '.': ['00000000', '00000000', '00000000', '00000000', '00000000', '00011000', '00011000', '00000000'],
}


def main():
    f = open(sys.argv[1], 'rb').read()
    out = {}
    for ch in CHARS:
        if ch in EXTRA:
            out[ch] = [[2 if c == '1' else 0 for c in r] for r in EXTRA[ch]]
            continue
        k = AMI.index(ch)
        cell = f[64 * k:64 * k + 32]              # left 8x8 cell: 8 rows x 4 bytes, 2 pixels per byte, high nibble first
        rows = []
        for y in range(8):
            r = []
            for b in cell[4 * y:4 * y + 4]:
                r += [2 if b >> 4 else 0, 2 if b & 15 else 0]
            rows.append(r)
        out[ch] = rows
    p = os.path.join(sys.argv[2], 'demo/data/hud/arcade_font.json')
    os.makedirs(os.path.dirname(p), exist_ok=True)
    json.dump(out, open(p, 'w'))
    print('wrote', p, '(fallback from the Amiga font)')


if __name__ == '__main__':
    main()
