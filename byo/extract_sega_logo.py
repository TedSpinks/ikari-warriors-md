#!/usr/bin/env python3
"""Sega boot logo for the port, from a Genesis ROM you own (optional).

Usage: extract_sega_logo.py ROM.md|ROM.bin|ROM.zip OUTDIR     (writes OUTDIR/demo/data/sega/sega_logo.json)
Several licensed games carry the same logo artwork (48 tiles of 4 bits per pixel, 12 x 4 tiles): some store the tiles unpacked,
others in a small Huffman-style packing (segalogo_unpack.py). The tool looks for either form anywhere in the ROM and checks the
result against a SHA-1 of the 1536 tile bytes, so a ROM without this logo is reported and nothing is written. The palette
animation (a rotating colour ramp), the tile layout and the frame timing are our own numbers, not read from the ROM.
Tested with Altered Beast (unpacked), Forgotten Worlds and Rambo III (packed).
"""
import sys, os, json, hashlib, zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from segalogo_unpack import unpack

TILES_SHA1 = 'b00e0fb5f8411c7eadffcf2d111f0baa8ecaa272'
N = 1536


def load(path):
    if path.lower().endswith('.zip'):
        z = zipfile.ZipFile(path)
        names = [n for n in z.namelist() if n.lower().endswith(('.md', '.bin', '.gen', '.smd'))]
        return z.read(names[0])
    return open(path, 'rb').read()


def find_tiles(rom):
    # packed: header word 0x8031 (XOR mode, 49 tiles: a blank tile first, then the 48 logo tiles)
    i = -1
    while True:
        i = rom.find(b'\x80\x31', i + 1)
        if i < 0:
            break
        if i % 2:
            continue
        try:
            o = unpack(rom, i)
        except (IndexError, ValueError, TypeError):
            continue
        if len(o) == N + 32 and hashlib.sha1(o[32:]).hexdigest() == TILES_SHA1:
            return o[32:], 'packed at $%x' % i
    # unpacked: any 1536-byte window at an even offset with the right SHA-1
    for start in range(0, len(rom) - N + 1, 2):
        if hashlib.sha1(rom[start:start + N]).hexdigest() == TILES_SHA1:
            return rom[start:start + N], 'unpacked at $%x' % start
    return None, None


def states():
    ramp = [0xec0, 0xea0, 0xe80, 0xe60, 0xe40, 0xe20, 0xe00, 0xc00, 0xa00, 0x800, 0x600, 0x800, 0xa00, 0xc00, 0xe00, 0xe20, 0xe40, 0xe60, 0xe80, 0xea0]
    out = [[0, 0xeee] + [0] * 14]
    for s in range(1, 21):
        out.append([0, 0xeee] + [ramp[(s + k) % 20] for k in range(11)] + [0, 0, 0])
    return out


def main():
    rom = load(sys.argv[1])
    tiles, how = find_tiles(rom)
    if tiles is None:
        sys.exit('this ROM does not hold the Sega logo artwork the port uses (nothing written)')
    nt = [[12 + r, 14 + c] for r in range(4) for c in range(12)]
    seq = [0] * 10 + [s for s in range(1, 21) for _ in range(3)] + [20] * 26
    out = dict(tiles=list(tiles), states=states(), seq=seq, nt=nt, first=85, last=180)
    p = os.path.join(sys.argv[2], 'demo/data/sega/sega_logo.json')
    os.makedirs(os.path.dirname(p), exist_ok=True)
    json.dump(out, open(p, 'w'))
    print('Sega logo found (%s), wrote %s' % (how, p))


if __name__ == '__main__':
    main()
