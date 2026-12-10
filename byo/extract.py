#!/usr/bin/env python3
"""Rebuild the port's Amiga input files from the player's own disk image.

Needs only Python 3 (numpy is used for the cutscene arrays). The recipe lists, for one known disk, where each piece of
data sits on it (offsets and lengths only) plus a SHA-1 per item, so a wrong or damaged disk is caught.

Usage: extract.py DISK.adf RECIPE.json OUTDIR
Writes OUTDIR/ikari/... and OUTDIR/demo/... in the layout the build scripts read.
"""
import sys, os, json, hashlib, pickle

import numpy as np


def sha1(b):
    return hashlib.sha1(b).hexdigest()


def rebuild(adf, pieces):
    out = bytearray()
    for p in pieces:
        off, n = p[0], p[1]
        out += bytes(n) if off < 0 else adf[off:off + n]
    return bytes(out)


def packbits_decode(b):
    """a picture on the disk: 200 rows x 4 planes x 40 bytes, each plane row PackBits (byte < 128: that many + 1
    literal bytes; otherwise one byte repeated 257 - n times), then 16 palette words (12-bit, word aligned). Returns (palette,
    1 byte per pixel)"""
    pos = 0
    px = np.zeros((200, 320), np.uint8)
    for y in range(200):
        for p in range(4):
            row = bytearray()
            while len(row) < 40:
                c = b[pos]
                pos += 1
                if c < 128:
                    row += b[pos:pos + c + 1]
                    pos += c + 1
                else:
                    row += bytes([b[pos]]) * (257 - c)
                    pos += 1
            assert len(row) == 40
            bits = np.unpackbits(np.frombuffer(bytes(row), np.uint8))
            px[y] |= (bits << p).astype(np.uint8)
    pos += pos & 1
    pal = [(b[pos + 2 * i] << 8 | b[pos + 2 * i + 1]) & 0xfff for i in range(16)]
    return pal, px.tobytes()


def fit_picture(px, title):
    """Rolling the picture right by 1 pixel gives the layout the build is made for. On the title, the copyright text is wiped (the build
    redraws the copyright lines) and the bullet (14 x 64), the SNK logo (49 x 11) and the two (c) signs (11 x 9) are put where the build
    expects them."""
    a = np.frombuffer(px, np.uint8).reshape(200, 320)
    a = np.roll(a, 1, axis=1).copy()
    if title:
        bullet = a[87:151, 24:38].copy()
        logo = a[176:187, 44:93].copy()
        c1 = a[156:165, 6:17].copy()            # the two (c) signs (the build keeps them and redraws the text)
        c2 = a[177:186, 6:17].copy()
        a[87:151, 24:38] = 4                    # the old bullet place: the picture's grey
        a[152:189, 0:240] = 4                   # text lines and the old logo place (the old text ends at x 198; the Elite logo starts at x 247)
        a[94:158, 18:32] = bullet
        a[178:189, 40:89] = logo
        a[167:176, 2:13] = c1
        a[179:188, 2:13] = c2
    return a.tobytes()


def shown(c):
    """the colours the game shows: each 4-bit channel of (stored word x 2) minus 1, not below 0
    (checked: gives the gameplay palette and the cutscene palette exactly)"""
    return ''.join('%x' % max(0, ((c >> s) & 15) - 1) for s in (8, 4, 0))


def main():
    adf = open(sys.argv[1], 'rb').read()
    recipe = json.load(open(sys.argv[2]))
    out = sys.argv[3]
    if sha1(adf) != recipe['disk_sha1']:
        sys.exit('this disk image is not the one the recipe was made for')
    it = {}
    for name, item in recipe['items'].items():
        if item.get('kind') == 'packbits_picture':
            b = adf[item['offset']:item['offset'] + item['length']]
        else:
            b = rebuild(adf, item['pieces'])
        if sha1(b) != item['sha1_from_disk']:
            sys.exit('item %s: checksum mismatch' % name)
        it[name] = b

    def put(rel, data, mode='wb'):
        p = os.path.join(out, rel)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        open(p, mode).write(data)

    # memory image with the areas the graphics/map/sound converters read (everything else zero)
    ram = bytearray(0x80000)
    for name, item in recipe['items'].items():
        if name.startswith('ram_'):
            a = item['ram_addr']
            ram[a:a + len(it[name])] = it[name]
    put('ikari/ram_r1000.bin', bytes(ram))
    for f in ('terrain_map_level1.bin', 'tiles_set2.bin', 'spawn_script_full.bin', 'walkable_set2.bin'):
        put('ikari/data/' + f, it[f])

    # pictures (title, crash scene) as 1 byte per pixel + palette, and the gameplay palette (derived from the crash scene's)
    for name, key in (('title_picture', 'pic_title'), ('game_screen_frame', 'pic_crash_scene')):
        pal, px = packbits_decode(it[key])
        px = fit_picture(px, name == 'title_picture')
        put('demo/data/screens/%s_320x200_8bpp.bin' % name, px)
        put('demo/data/screens/%s.json' % name, json.dumps(
            dict(palette_rgb12=['%03x' % c for c in pal], width=320, height=200,
                 format='1 byte per pixel, value = palette index'), indent=1), 'w')
        if name == 'game_screen_frame':
            put('ikari/data/palette_gameplay.json', json.dumps([shown(c) for c in pal]), 'w')

    # HUD font: 44 glyphs, 64 bytes each (4 planes x 8 rows x one 16-bit word) -> 16x8 glyphs as two 8x8 cells, nibble = colour
    f = it['hud_font']
    c16 = bytearray()
    for g in range(44):
        gl = [[sum((((f[64 * g + 16 * p + 2 * y] << 8 | f[64 * g + 16 * p + 2 * y + 1]) >> (15 - x)) & 1) << p
                   for p in range(4)) for x in range(16)] for y in range(8)]
        for half in (0, 8):
            for y in range(8):
                for x in range(half, half + 8, 2):
                    c16.append((gl[y][x] << 4) | gl[y][x + 1])
    put('demo/data/hud/font_16x8_4bpp.bin', bytes(c16))

    # cutscene: background picture, its palette, the 9 object frames (mask 1 = keep the background)
    pal, px = packbits_decode(it['pic_cutscene'])
    bg = np.frombuffer(px, dtype=np.uint8).copy()
    # as the Amiga shows it: the game's decoder writes its last 16-pixel word one pixel early (read in $de1e..$df34;
    # matches the screen memory exactly). The title and crash-scene pictures are used without this, as in the current build.
    bg[63985:64000] = bg[63984:63999].copy()
    bg[63984] = bg[63983]
    bg = bg.reshape(200, 320)
    palrgb = {i: tuple(int(ch, 16) * 17 for ch in shown(c)) for i, c in enumerate(pal)}
    os.makedirs(os.path.join(out, 'demo/cutscene_src'), exist_ok=True)
    pickle.dump((bg, {}), open(os.path.join(out, 'demo/cutscene_src/cs_bg.pkl'), 'wb'))
    pickle.dump(palrgb, open(os.path.join(out, 'demo/cutscene_src/cs_pal.pkl'), 'wb'))
    fr = it['cutscene_frames']
    G = []
    for k in range(9):
        mk = np.zeros((24, 32), np.uint8)
        ix = np.zeros((24, 32), np.uint8)
        for y in range(24):
            for c in range(2):
                a = 480 * k + 20 * y + 10 * c
                w = [fr[a + 2 * j] << 8 | fr[a + 2 * j + 1] for j in range(5)]
                for x in range(16):
                    bit = 15 - x
                    mk[y, 16 * c + x] = 1 - ((w[0] >> bit) & 1)
                    ix[y, 16 * c + x] = sum(((w[1 + p] >> bit) & 1) << p for p in range(4))
        G.append((mk, ix))
    pickle.dump(G, open(os.path.join(out, 'demo/cutscene_src/cs_gfx.pkl'), 'wb'))
    # end-of-level graphics (gate, colonel frames) as their own file
    put('ikari/data/end_gfx_flashtro_64dc8.bin', bytes(ram[0x64dc8:0x66448]))
    print('extracted', len(it), 'items to', out)


if __name__ == '__main__':
    main()
