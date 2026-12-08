"""Decompressor for the tile data of the Sega boot logo as stored in several Genesis ROMs (a port of the 68000 routine at $1397c in
Forgotten Worlds / $4d8 in Rambo III; the routine is documented only by its code, so this is written from reading it).

Stream: one header word (bit 15 = XOR mode: each 32-bit row is the XOR of the running value and the decoded row; bits 0-14 = number of
8x8 tiles), then a code table, then a bit stream.
Table: a list of entries; each entry is a byte A (A = 0xff ends the table), then bytes B while B < 0x80 (a byte >= 0x80 is the next A):
  symbol = (A & 15) | (B & 0x70)   [bits 4-6 = repeat count - 1, bits 0-3 = pixel nibble]
  length n = B & 15 (1..8); the code is n bits; one more byte C follows when n == 8, otherwise C = the n code bits left-aligned in 8 bits.
  (for n == 8 the code is the byte itself; for n < 8 the code is C >> (8 - n) and every 8-bit prefix starting with it maps to this symbol)
Bits (read from a 16-bit window, most significant first): peek 8 bits; if < 0xfc the table gives (length, symbol): consume length bits;
otherwise consume 6 bits (111111) and read 7 literal bits = symbol. A symbol repeats its pixel nibble (count + 1) times; 8 nibbles make one
32-bit row (first nibble = leftmost pixel); the stream ends after (tiles x 8) rows.
"""


def unpack(rom, pos):
    hdr = (rom[pos] << 8) | rom[pos + 1]
    pos += 2
    xor = hdr >> 15
    nrows = (hdr & 0x7fff) * 8
    table = [None] * 256                       # 8-bit prefix -> (length, symbol)
    while True:
        a = rom[pos]; pos += 1
        if a == 0xff:
            break
        while True:
            b = rom[pos]; pos += 1
            if b >= 0x80:
                if b == 0xff:
                    a = None
                    break
                a = b
                continue
            sym = (a & 15) | (b & 0x70)
            n = b & 15
            c = rom[pos]; pos += 1
            if n == 8:
                table[c] = (8, sym)
            else:
                lo = (c << (8 - n)) & 0xff
                for k in range(1 << (8 - n)):
                    table[lo + k] = (n, sym)
        if a is None:
            break
    bits = 0; nb = 0
    def need(k):
        nonlocal bits, nb, pos
        while nb < k:
            bits = (bits << 8) | rom[pos]; pos += 1; nb += 8
    out = bytearray(); cur = 0; nn = 0; acc = 0; rows = 0
    while rows < nrows:
        need(8)
        peek = (bits >> (nb - 8)) & 0xff
        if peek < 0xfc:
            n, sym = table[peek]
            nb -= n
        else:
            nb -= 6
            need(7)
            sym = (bits >> (nb - 7)) & 0x7f
            nb -= 7
        bits &= (1 << nb) - 1
        for _ in range((sym >> 4) + 1):
            cur = (cur << 4) | (sym & 15); nn += 1
            if nn == 8:
                if xor:
                    acc ^= cur; row = acc
                else:
                    row = cur
                out += row.to_bytes(4, 'big'); rows += 1
                cur = 0; nn = 0
                if rows == nrows:
                    break
    return bytes(out)
