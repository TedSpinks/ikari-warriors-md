#!/usr/bin/env python3
"""Build the game code ("the engine") from this repository alone: no disk image and no game data are involved.

    python3 byo/build_engine.py [--out DIR] [--work DIR] [--gas PATH]

The engine is our own code. The build compiles it against engine/iface/ (the constants, counts and pointer tables that
describe where the data goes, with no data in them), links it using the saved layout engine/data_layout.json, and writes
DIR/ikari_engine.bin (default: engine/). build_ikari.py later adds the data block made from your own disk.

Needs clang with the m68k target, llvm-objdump, GNU as for the 68000 (binutils-m68k-linux-gnu) and Python 3.
The compiler's version changes the compiled code, so the exact versions are pinned in Dockerfile.engine; use that for a result
that is identical to the released engine:
    docker build -f Dockerfile.engine -t ikari-md-engine .
    docker run --rm -v "$PWD/engine":/out ikari-md-engine --out /out
"""
import argparse, hashlib, os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_ikari as B

ENGINE_SIZE = 786432


def main():
    ap = argparse.ArgumentParser(description='Build the Ikari Warriors engine (game code, no game data).')
    ap.add_argument('--out', default=os.path.join(B.ROOT, 'engine'), help='folder for ikari_engine.bin (default engine/)')
    ap.add_argument('--work', default='ikari_engine_work', help='scratch folder (deleted and recreated)')
    ap.add_argument('--gas', help='GNU as for the 68000 (default: m68k-linux-gnu-as on the PATH, or the GAS variable)')
    args = ap.parse_args()

    miss = []
    if not shutil.which('clang'):
        miss.append('clang')
    else:
        r = subprocess.run(['clang', '--target=m68k-unknown-elf', '-mcpu=68000', '-x', 'c', '-c', '-o', os.devnull, '-'],
                           input='int f(void){return 1;}', capture_output=True, text=True)
        if r.returncode:
            miss.append('clang with the m68k target')
    if not shutil.which('llvm-objdump'):
        miss.append('llvm-objdump (LLVM tools)')
    gas = B.find_tool('m68k-linux-gnu-as', args.gas, 'GAS') or B.find_tool('m68k-elf-as', None, 'GAS')
    if not gas:
        miss.append('GNU as for m68k (m68k-linux-gnu-as, package binutils-m68k-linux-gnu): give --gas or set GAS')
    if miss:
        B.die('missing tools:\n  - ' + '\n  - '.join(miss))

    iface = os.path.join(B.ROOT, 'engine', 'iface')
    layout = os.path.join(B.ROOT, 'engine', 'data_layout.json')
    if not (os.path.isdir(iface) and os.path.isfile(layout)):
        B.die('engine/iface/ or engine/data_layout.json is missing')

    W = os.path.abspath(args.work)
    if os.path.exists(W):
        shutil.rmtree(W)
    os.makedirs(W)
    print('1/3 copying sources')
    B.stage_sources(W, os.path.join(W, 'ex'), os.path.join(W, 'xgm2tool.jar'))
    D = os.path.join(W, 'gen', 'demo')
    for n in sorted(os.listdir(iface)):
        shutil.copy(os.path.join(iface, n), os.path.join(D, n))
    shutil.copy(layout, os.path.join(D, 'data_layout.json'))

    print('2/3 runtime helpers')
    rt_src, rt_o = os.path.join(W, 'gen/rt/rt_mot.s'), os.path.join(W, 'gen/rt/rta.o')
    B.run([sys.executable, os.path.join(W, 'byo/mot2gas.py'), rt_src, rt_src + '.gas.s'], what='syntax conversion (runtime helpers)')
    B.run([gas, '-m68000', '--register-prefix-optional', '-o', rt_o, rt_src + '.gas.s'], what='GNU as (runtime helpers)')

    print('3/3 compiling and linking the game code')
    out = B.run(['bash', 'build.sh', 'main28.c', os.path.join(W, 'ikari.md')], cwd=D, what='build.sh',
                env=dict(os.environ, IKARI_GAS=gas, ENGINE_ONLY='1'))
    eng = os.path.join(W, 'ikari_engine.md')
    if 'linked' not in out or not os.path.isfile(eng):
        print(out[-1500:])
        B.die('the build did not report a linked engine')
    rom = open(eng, 'rb').read()
    if len(rom) != ENGINE_SIZE or not rom[0x100:0x110].startswith(b'SEGA'):
        B.die('the engine has the wrong size or no header')
    if open(os.path.join(D, 'data_layout.json'), 'rb').read() != open(layout, 'rb').read():
        B.die('the layout file changed during the build')
    os.makedirs(args.out, exist_ok=True)
    dst = os.path.join(args.out, 'ikari_engine.bin')
    open(dst, 'wb').write(rom)
    print('engine: %s (%d bytes)' % (dst, len(rom)))
    print('SHA-256 %s' % hashlib.sha256(rom).hexdigest())


if __name__ == '__main__':
    main()
