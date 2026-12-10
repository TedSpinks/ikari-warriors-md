#!/usr/bin/env python3
"""One-command builder: Ikari Warriors for the Sega Mega Drive / Genesis, from your own copy of the Amiga disk.

    python3 byo/build_ikari.py FLASHTRO.adf [--arcade ikari.zip|p7.3b] [--sega ROM|ZIP] [--out ikari.md] [--work DIR]

Required : the Amiga disk image "Ikari Warriors (1988)(Elite)[cr Flashtro][f 680x0 Flashtro][t +12 Flashtro]" (SHA-1 is checked).
Optional : --arcade   the arcade ROM set (ikari.zip) or its member p7.3b: arcade text font (otherwise a font made from the Amiga one)
           --sega     a Genesis ROM (or zip) with the Sega logo: Altered Beast (USA, Europe), Forgotten Worlds (World) v1.1 or
                      Rambo III (World) v1.1; the logo is checked byte for byte (otherwise the logo screen is black)
Tools    : python3 with numpy, scipy and Pillow; a JDK (java, javac) and the SGDK xgm2tool.jar (MIT) for the tune compiler
           (shipped in THIRD_PARTY/; --xgm2tool or XGM2TOOL use another copy). The game code itself is not compiled: engine/ holds the prebuilt engine ROMs (our code, no game data);
           the build makes the data block from your files and injects it. --rebuild-engine compiles the game code instead (developers):
           that needs clang with the m68k target, llvm-objdump and GNU as for m68k (--gas, package binutils-m68k-linux-gnu).
Nothing is uploaded or fetched; the work folder holds the extracted data and is not meant to be published.
"""
import argparse, hashlib, io, json, os, re, shutil, subprocess, sys, zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)          # repository root (byo/, gen/, scripts/ live here)
DISK_SHA1 = '13bc8fe4c35ed69cb55c651da21989ee593d4209'
RECIPE = 'byo/recipe_flashtro_only.json'

# Files of the repository the build reads (relative to the repository root).
# the generated tables the engine is compiled against (they hold no game data); the release ships them in engine/iface/
IFACE = ['gdata.h', 'scrdata.h', 'cutdata.h', 'gptr.c', 'gptr_scr.c', 'gptr_cut.c', 'gptr_snd.c']
DEMO = ['build.sh', 'main28.c', 'b3.c', 'screens.c', 'snd.c', 'snddrv.c', 'demoai.c', 'demoai.h', 'demorec.h', 'font.h', 'game.h',
        'hot.s', 'sprites.s', 'gen_cutscene.py', 'gen_data.py', 'gen_demorec.py', 'gen_offsets.py', 'gen_screens.py',
        'gen_snd.py', 'mkinc.py', 'synth_noise.py', 'music/amus.py', 'music/mkxgm.py',
        'data/sound/noise_params_a5.json', 'data/sound/noise_params_b0.json', 'demo_rec/rec1.srm', 'demo_rec/rec2.srm',
        'cutscene_src/cs_ent.json']
FILES = (['gen/demo/' + f for f in DEMO] +
         ['gen/m68klink.py', 'gen/snd/drv_xgm2.bin', 'gen/snd/jt/sgdk/xgm2tool/format/LoopFix.java', 'gen/rt/rt_mot.s',
          'scripts/render_map.py'] +
         ['byo/' + f for f in ('extract.py', 'inject.py', 'render_sfx.py', 'sfx_frames.json', 'extract_arcade.py',
                               'arcade_font_fallback.py', 'mot2gas.py', 'extract_sega_logo.py', 'segalogo_unpack.py', 'recipe_flashtro_only.json',
                               'render_tracks.py', 'mame_inject.lua', 'mdtracks.py', 'mkblock.py')])


def sha1(b):
    return hashlib.sha1(b).hexdigest()


def die(msg):
    print('build_ikari: ' + msg, file=sys.stderr)
    sys.exit(1)


def run(cmd, cwd=None, quiet=True, what=None, env=None):
    r = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True, encoding='utf-8', errors='replace', env=env)
    if r.returncode != 0:
        print(r.stdout[-2000:], r.stderr[-3000:], sep='\n', file=sys.stderr)
        die('step failed: ' + (what or ' '.join(cmd[:3])))
    return r.stdout + r.stderr


BUNDLED_JAR = os.path.join(ROOT, 'THIRD_PARTY', 'xgm2tool.jar')       # SGDK (MIT), shipped with the release
BUNDLED_JAR_SHA256 = 'b676b66b3af27cb546d51f4d3437476b9ceba1fbe5f47b904789ffcb4211bfb3'


def find_tool(name, given, env, fallback=None):
    for c in (given, os.environ.get(env), fallback, shutil.which(name)):
        if c and os.path.isfile(c):
            return os.path.abspath(c)
    return None


def check_tools(args, rebuild):
    miss = []
    for mod in ('numpy', 'scipy', 'PIL'):
        try:
            __import__(mod)
        except ImportError:
            miss.append('python module ' + mod)
    if rebuild and not shutil.which('clang'):
        miss.append('clang')
    elif rebuild:
        r = subprocess.run(['clang', '--target=m68k-unknown-elf', '-mcpu=68000', '-x', 'c', '-c', '-o', os.devnull, '-'],
                           input='int f(void){return 1;}', capture_output=True, text=True)
        if r.returncode:
            miss.append('clang with the m68k target (clang --target=m68k-unknown-elf failed)')
    if rebuild and not shutil.which('llvm-objdump'):
        miss.append('llvm-objdump (LLVM tools)')
    gas = (find_tool('m68k-linux-gnu-as', args.gas, 'GAS') or find_tool('m68k-elf-as', None, 'GAS')) if rebuild else None
    if rebuild and not gas:
        miss.append('GNU as for m68k (m68k-linux-gnu-as, package binutils-m68k-linux-gnu): give --gas or set GAS')
    jar = find_tool('xgm2tool.jar', args.xgm2tool, 'XGM2TOOL', BUNDLED_JAR)
    if not jar:
        miss.append('xgm2tool.jar (SGDK, MIT): it should be in THIRD_PARTY/ (release folder incomplete); or give --xgm2tool / set XGM2TOOL')
    elif os.path.abspath(jar) == os.path.abspath(BUNDLED_JAR) and hashlib.sha256(open(jar, 'rb').read()).hexdigest() != BUNDLED_JAR_SHA256:
        die('THIRD_PARTY/xgm2tool.jar is not the expected file (SHA-256 mismatch): get a fresh copy of the release')
    for j in ('java', 'javac'):
        if not shutil.which(j):
            miss.append(j + ' (a JDK)')
    if miss:
        die('missing tools:\n  - ' + '\n  - '.join(miss))
    return gas, jar


P7_SHA1 = '6c07323cc243df4c5c30bc0daedbff3887309f65'   # arcade text-font ROM (p7.3b; some sets name it 7.rom)


def read_arcade_font_rom(path):
    """The 16 KB text-font ROM from the zip (any member name; found by its SHA-1), or the file itself."""
    if zipfile.is_zipfile(path):
        z = zipfile.ZipFile(path)
        for i in z.infolist():
            if i.file_size == 16384:
                b = z.read(i)
                if sha1(b) == P7_SHA1:
                    return b
        return None
    b = open(path, 'rb').read()
    return b if sha1(b) == P7_SHA1 else None


def stage_sources(W, EX, jar):
    """Copy the files the build reads into the scratch folder W, putting the real folders in place of the @WORK@ / @XGM2TOOL@ placeholders."""
    for f in FILES:
        src = os.path.join(ROOT, f)
        if not os.path.isfile(src):
            die('repository file missing: ' + f)
        dst = os.path.join(W, f)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        if f.endswith(('.py', '.sh')):     # the scripts carry the placeholders @WORK@ and @XGM2TOOL@ for their folders; point them at the work folder
            t = open(src, encoding='utf-8').read()
            # one pass with placeholders, so a replacement path that itself contains a token is not rewritten twice;
            # paths are written with forward slashes (they work on Windows too, and a backslash would be an escape in a Python string)
            fw = lambda p: p.replace('\\', '/')
            subs = [('@XGM2TOOL@', fw(jar)),
                    ('@WORK@/ikari/', fw(EX) + '/ikari/'), ('@WORK@', fw(W))]
            for i, (a, _) in enumerate(subs):
                t = t.replace(a, '\0%d\0' % i)
            for i, (_, b) in enumerate(subs):
                t = t.replace('\0%d\0' % i, b)
            open(dst, 'w', encoding='utf-8', newline='\n').write(t)
        else:
            shutil.copy(src, dst)


def main():
    ap = argparse.ArgumentParser(description='Build Ikari Warriors for the Mega Drive from your own Amiga disk image.')
    ap.add_argument('disk', help='Flashtro f 680x0 t 12 disk image (.adf)')
    ap.add_argument('--arcade', help='arcade ikari.zip or p7.3b (optional: arcade text font)')
    ap.add_argument('--sega', help='Genesis ROM or zip with the Sega logo (optional)')
    ap.add_argument('--unlimited', action='store_true', help='debug build: unlimited lives and section warp')
    ap.add_argument('--out', default='ikari.md', help='output ROM (default ikari.md)')
    ap.add_argument('--work', default='ikari_work', help='scratch folder (default ikari_work; deleted and recreated)')
    ap.add_argument('--mdplus', action='store_true', help='also make the MD+ CD-audio tracks next to the ROM: renders the music with MAME (needs --arcade ikari.zip)')
    ap.add_argument('--mame', default=os.environ.get('MAME', 'mame'), help='MAME program for --mdplus (default: mame on the PATH)')
    ap.add_argument('--rebuild-engine', action='store_true', help='compile the game code yourself (needs clang with the m68k target and GNU as) instead of using the prebuilt engine in engine/')
    ap.add_argument('--save-engine', metavar='DIR', help='with --rebuild-engine: also copy the engine ROM and its data layout to DIR (this is how engine/ is made; the files hold no game data)')
    ap.add_argument('--gas'); ap.add_argument('--xgm2tool')
    args = ap.parse_args()

    for label, f in (('disk image', args.disk), ('arcade file', args.arcade), ('Sega ROM', args.sega)):
        if f and not os.path.isfile(f):
            die('%s not found: %s' % (label, f))
    adf = open(args.disk, 'rb').read()
    if sha1(adf) != DISK_SHA1:
        die('this is not the expected disk image (SHA-1 %s, expected %s). It must be the Flashtro f 680x0 t 12 version.'
            % (sha1(adf), DISK_SHA1))
    eng = os.path.join(ROOT, 'engine', 'ikari_engine_unlimited.bin' if args.unlimited else 'ikari_engine.bin')
    lay = os.path.join(ROOT, 'engine', 'data_layout.json')
    rebuild = args.rebuild_engine
    if not rebuild and not (os.path.isfile(eng) and os.path.isfile(lay)):
        die('the prebuilt engine (engine/ikari_engine.bin) is missing: use the release download, which includes it, or build it (see "Building the engine yourself" in byo/README_BYO.md)')
    gas, jar = check_tools(args, rebuild)
    out_rom = os.path.abspath(args.out)
    W = os.path.abspath(args.work)
    if os.path.exists(W):
        shutil.rmtree(W)
    os.makedirs(W)
    EX = os.path.join(W, 'ex')
    print('1/6 copying sources')
    stage_sources(W, EX, jar)
    D = os.path.join(W, 'gen/demo')

    print('2/6 reading your disk')
    out = run([sys.executable, os.path.join(W, 'byo/extract.py'), args.disk, os.path.join(W, RECIPE), EX], what='disk extraction')
    print('    ' + out.strip().splitlines()[-1])

    print('3/6 optional inputs')
    if args.arcade:
        data = read_arcade_font_rom(args.arcade)
        if data is None:
            die('the arcade text-font ROM (16 KB, SHA-1 %s) was not found in %s' % (P7_SHA1, args.arcade))
        p = os.path.join(W, 'p7.3b'); open(p, 'wb').write(data)
        run([sys.executable, os.path.join(W, 'byo/extract_arcade.py'), p, EX], what='arcade font')
        print('    arcade font: from your arcade ROM')
    else:
        run([sys.executable, os.path.join(W, 'byo/arcade_font_fallback.py'), os.path.join(EX, 'demo/data/hud/font_16x8_4bpp.bin'), EX],
            what='fallback font')
        print('    arcade font: none given, using the Amiga font')
    if args.sega:
        r = subprocess.run([sys.executable, os.path.join(W, 'byo/extract_sega_logo.py'), args.sega, EX], capture_output=True, text=True)
        msg = (r.stdout + r.stderr).strip().splitlines()
        print('    sega logo: ' + (msg[-1] if msg else 'done'))
    else:
        print('    sega logo: none given (the logo screen will be black)')

    for sub in ('data/screens', 'data/hud', 'cutscene_src', 'data/sega'):
        s = os.path.join(EX, 'demo', sub)
        if os.path.isdir(s):
            os.makedirs(os.path.join(D, sub), exist_ok=True)
            for f in os.listdir(s):
                shutil.copy(os.path.join(s, f), os.path.join(D, sub, f))
    # the logo screen builder reads this file; its absence is handled (black screen)

    print('4/6 tune compiler')
    jt = os.path.join(W, 'gen/snd/jt')
    run(['javac', '-cp', jar, '-d', jt, os.path.join(jt, 'sgdk/xgm2tool/format/LoopFix.java')], what='javac LoopFix')
    if rebuild:
        rt_src, rt_o = os.path.join(W, 'gen/rt/rt_mot.s'), os.path.join(W, 'gen/rt/rta.o')
        run([sys.executable, os.path.join(W, 'byo/mot2gas.py'), rt_src, rt_src + '.gas.s'], what='syntax conversion (runtime helpers)')
        run([gas, '-m68000', '--register-prefix-optional', '-o', rt_o, rt_src + '.gas.s'], what='GNU as (runtime helpers)')
    run([sys.executable, 'mkxgm.py'], cwd=os.path.join(D, 'music'), what='tune conversion')

    print('5/6 building the ROM' + (' (compiling the game code)' if rebuild else ''))
    if rebuild:
        cmd = ['bash', 'build.sh', 'main28.c', os.path.join(W, 'ikari.md')] + (['-DUNLIM'] if args.unlimited else [])
        env = dict(os.environ, IKARI_GAS=gas)
        out = run(cmd, cwd=D, what='build.sh', env=env)
        if args.save_engine:
            os.makedirs(args.save_engine, exist_ok=True)
            shutil.copy(os.path.join(W, 'ikari_engine.md'), os.path.join(args.save_engine, 'ikari_engine_unlimited.bin' if args.unlimited else 'ikari_engine.bin'))
            shutil.copy(os.path.join(D, 'data_layout.json'), os.path.join(args.save_engine, 'data_layout.json'))
            print('    engine saved to ' + args.save_engine)
    else:
        print('    using the prebuilt engine ' + os.path.basename(eng))
        py = sys.executable
        fwW = W.replace('\\', '/')
        steps = [[py, 'gen_data.py'], [py, 'synth_noise.py', 'synth', 'a5'], [py, 'synth_noise.py', 'synth', 'b0'],
                 [py, os.path.join(W, 'byo/render_sfx.py'), os.path.join(EX, 'ikari/ram_r1000.bin'), os.path.join(W, 'byo/sfx_frames.json'), 'data/sound'],
                 [py, 'gen_snd.py'], [py, 'gen_screens.py'], [py, 'gen_cutscene.py'],
                 [py, os.path.join(W, 'byo/mkblock.py'), lay, 'data_block.bin', 'gdata.c', 'scrdata.c', 'cutdata.c', 'snddata.c'],
                 [py, os.path.join(W, 'byo/inject.py'), eng, 'data_block.bin', lay, os.path.join(W, 'ikari.md')]]
        for st in steps[:7]:
            run(st, cwd=D, what=os.path.basename(st[1]))
        # the engine was compiled against these generated tables (cell numbers, counts, pointer tables): data made from other tables
        # would be read at the wrong places (seen: the title's bullet tip and muzzle flashes drawn from the wrong cells)
        txt = lambda f: open(f, 'rb').read().replace(b'\r\n', b'\n')   # Python writes CRLF on Windows
        bad = [n for n in IFACE if txt(os.path.join(D, n)) != txt(os.path.join(ROOT, 'engine', 'iface', n))]
        if bad:
            die('the data made from your files does not match the prebuilt engine (%s differ from engine/iface/). '
                'The engine must be built again from this repository (see byo/README_BYO.md).' % ', '.join(bad))
        for st in steps[7:]:
            run(st, cwd=D, what=os.path.basename(st[1]))
        out = 'linked'
    if 'linked' not in out:
        print(out[-1500:])
        die('the build did not report a linked ROM')
    shutil.copy(os.path.join(W, 'ikari.md'), out_rom)

    print('6/6 checking')
    rom = open(out_rom, 'rb').read()
    ok = rom[0x100:0x110].startswith(b'SEGA')
    print('    %s: %d bytes, header %s, MD5 %s' % (out_rom, len(rom), 'ok' if ok else 'MISSING', hashlib.md5(rom).hexdigest()))
    if not ok:
        die('ROM header missing')
    if args.mdplus:
        if not (shutil.which(args.mame) or os.path.isfile(args.mame)): die('--mdplus needs MAME: %s not found (give --mame PATH)' % args.mame)
        if not (args.arcade and args.arcade.lower().endswith('.zip')): die('--mdplus needs --arcade ikari.zip (the arcade sound comes from your ROM set)')
        print('7/7 MD+ tracks (MAME)')
        ren = os.path.join(W, 'mdplus_renders'); outd = os.path.dirname(out_rom)
        run([sys.executable, '-I', os.path.join(W, 'byo/render_tracks.py'), os.path.abspath(args.arcade), ren, '--mame', args.mame], quiet=False, what='MAME render')
        run([sys.executable, '-I', os.path.join(W, 'byo/mdtracks.py'), outd, os.path.splitext(os.path.basename(out_rom))[0]], quiet=False, what='MD+ tracks', env=dict(os.environ, IKARI_REN=ren))
        print('    ikari_mdplus_01..05.wav and a .cue named after the ROM are in %s' % outd)
    print('Done. The folder %s holds data extracted from your disk: do not publish it.' % W)
    if not os.environ.get('IKARI_WRAPPED'):   # the build scripts (macOS, Ubuntu, Windows) list the files themselves; Docker has no script, so list them here
        listed = [out_rom]
        if args.mdplus:
            outd = os.path.dirname(out_rom)
            listed += [os.path.splitext(out_rom)[0] + '.cue'] + [os.path.join(outd, f) for f in os.listdir(outd) if re.match(r'ikari_mdplus_0\d\.wav$', f)]
        print('---')
        for f in sorted(listed):
            print('%10d  %s' % (os.path.getsize(f), f))
        if args.mdplus:
            print('Keep the ROM, the .cue file and the five .wav files together in the same folder.')


if __name__ == '__main__':
    main()
