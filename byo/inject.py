#!/usr/bin/env python3
"""Write the game data block into the engine ROM and fix the header checksum.

Usage: inject.py ENGINE.md DATA_BLOCK.bin LAYOUT.json OUT.md

ENGINE.md   the precompiled engine ROM (our code only; the data block region is empty)
DATA_BLOCK  the converted game data (made by the build scripts from the player's own files)
LAYOUT.json the fixed block layout shipped with the engine: {"base": ROM address of the block, "end": ..., "syms": {symbol: address}}
            (the engine's pointer tables already hold the addresses, so nothing but the block is written)
"""
import sys, json, struct

def main():
    eng = bytearray(open(sys.argv[1], 'rb').read())
    data = open(sys.argv[2], 'rb').read()
    lay = json.load(open(sys.argv[3]))
    base, end = lay['base'], lay['end']
    if len(data) != end - base:
        sys.exit('data block is %d bytes, the engine expects %d: the converted data does not match this engine' % (len(data), end - base))
    if any(eng[base:end]):
        sys.exit('the engine ROM already has data in the block region')
    eng[base:end] = data
    eng[0x18E:0x190] = struct.pack('>H', sum(struct.unpack('>%dH' % ((len(eng) - 0x200) // 2), bytes(eng[0x200:len(eng) & ~1]))) & 0xFFFF)
    open(sys.argv[4], 'wb').write(eng)
    print('wrote', sys.argv[4], len(eng), 'bytes')

if __name__ == '__main__':
    main()
