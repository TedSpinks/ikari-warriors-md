#!/usr/bin/env python3
"""Write the data block (everything converted from the player's files) straight from the generated C data files, without a compiler.
Usage: mkblock.py LAYOUT.json OUT.bin FILE.c [FILE.c ...]
Each .c file holds only lines like  const u16 name[N] = {1,2,3};  (optionally with an __attribute__ before the =).
Every array is written big-endian at the address the layout file gives for its name; the rest of the block is zero."""
import json, re, struct, sys
SZ = {'u8': (1, '>B'), 'u16': (2, '>H'), 'u32': (4, '>I')}
DECL = re.compile(r'const\s+(u8|u16|u32)\s+(\w+)\s*\[(\d+)\]\s*(?:__attribute__\(\(\w+\(\d+\)\)\)\s*)?=\s*\{([^}]*)\}\s*;', re.S)

def parse(text):
    for m in DECL.finditer(text):
        t, name, n, body = m.group(1), m.group(2), int(m.group(3)), m.group(4)
        vals = [int(v, 0) for v in body.replace('\n', ' ').split(',') if v.strip()]
        if len(vals) > n:
            sys.exit('%s: %d values for [%d]' % (name, len(vals), n))
        vals += [0] * (n - len(vals))           # C zero-fills a short initialiser
        yield name, t, vals

def main():
    if len(sys.argv) < 4:
        sys.exit(__doc__)
    lay = json.load(open(sys.argv[1]))
    base, end, syms = lay['base'], lay['end'], lay['syms']
    blk = bytearray(end - base)
    done = set()
    for path in sys.argv[3:]:
        txt = open(path).read()
        for name, t, vals in parse(txt):
            if name not in syms:
                sys.exit('%s is not in the layout' % name)
            size, fmt = SZ[t]
            mask = (1 << (8 * size)) - 1
            raw = b''.join(struct.pack(fmt, v & mask) for v in vals)
            a = syms[name] - base
            if a < 0 or a + len(raw) > len(blk):
                sys.exit('%s does not fit in the block' % name)
            blk[a:a + len(raw)] = raw
            done.add(name)
    miss = sorted(set(syms) - done)
    if miss:
        sys.exit('layout names with no data: %s' % ', '.join(miss))
    open(sys.argv[2], 'wb').write(blk)
    print('data block: %d bytes, %d arrays' % (len(blk), len(done)))
main()
