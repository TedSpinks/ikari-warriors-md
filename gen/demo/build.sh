#!/bin/sh
# Build the gameplay demo ROM: data, sprite-builder asm, C, link.  Usage: sh build.sh main17.c out.md
set -e
SRC=${1:-main_gameplay.c}; OUT=${2:-ikari_gameplay_demo.md}; EXTRA=${3:-}   # EXTRA e.g. -DUNLIM (debug build: unlimited lives + P1 START section warp)
# ENGINE_ONLY=1 builds only the game code (byo/build_engine.py): no disk and no data files, just the constants and pointer tables in engine/iface/
if [ -z "$ENGINE_ONLY" ]; then python3 gen_data.py > /dev/null; fi            # gdata.c / gdata.h from the memory image extract.py builds from your disk
python3 mkinc.py                           # gdata.h S_ constants -> gdata.inc
if [ -z "$ENGINE_ONLY" ]; then
python3 synth_noise.py synth a5 > /dev/null; python3 synth_noise.py synth b0 > /dev/null
# the Amiga sound effects and tank engine units are rendered from the disk's sound area; output = data/sound/sfxNN_s8_14700hz.raw, syn_b6/b7
python3 @WORK@/byo/render_sfx.py @WORK@/ikari/ram_r1000.bin @WORK@/byo/sfx_frames.json data/sound > /dev/null
python3 gen_snd.py > /dev/null
python3 gen_screens.py > /dev/null           # scrdata.c / scrdata.h: screen font + title picture
python3 gen_cutscene.py > /dev/null          # cutdata.c / cutdata.h / gptr_cut.c: pre-game cutscene
fi
python3 gen_demorec.py
python3 gen_offsets.py                     # game.h struct offsets -> offsets.inc + offsets.json (tests)
# the hand-written assembly: converted from Motorola to GNU syntax, then assembled with GNU as (binutils m68k; path in IKARI_GAS)
IKARI_GAS=${IKARI_GAS:-m68k-linux-gnu-as}
for f in sprites hot; do
  python3 @WORK@/byo/mot2gas.py $f.s $f.gas.s -I . || exit 1
  "$IKARI_GAS" -m68000 --register-prefix-optional -o $f.o $f.gas.s || exit 1
done
F="--target=m68k-unknown-elf -mcpu=68000 -O0 -ffreestanding -fno-builtin -fno-pic -fno-stack-protector"
if [ -z "$ENGINE_ONLY" ]; then clang $F -c gdata.c -o gdata.o; clang $F -c scrdata.c -o scrdata.o; clang $F -c cutdata.c -o cutdata.o; fi
clang $F -c gptr.c -o gptr.o
clang $F -c gptr_scr.c -o gptr_scr.o
clang $F -c gptr_cut.c -o gptr_cut.o
clang $F -c demorec.c -o demorec.o
clang $F -c gptr_demorec.c -o gptr_demorec.o
clang $F $EXTRA -c demoai.c -o demoai.o        # attract demo AI (own translation unit, -O0 like the rest: -Os hangs, -O1/-O2 change its logic)
if [ -z "$ENGINE_ONLY" ]; then clang $F -fdata-sections -c snddata.c -o snddata.o; fi
clang $F -c gptr_snd.c -o gptr_snd.o
clang $F -c snddrv.c -o snddrv.o
clang $F $EXTRA -ffunction-sections -c "$SRC" -o main.o
# Engine / data split: the data objects (everything converted from the player's files) are linked into one block at a fixed ROM address.
# Full link = the ROM we play; the engine link has no data objects (its pointer tables hold the block's addresses from the layout file), so engine ROM + data block + inject.py = the same ROM.
ENG="main.o sprites.o hot.o gptr.o gptr_scr.o gptr_cut.o demorec.o gptr_demorec.o demoai.o gptr_snd.o snddrv.o ../rt/rta.o"
DAT="gdata.o scrdata.o cutdata.o snddata.o"
if [ -n "$ENGINE_ONLY" ]; then
python3 ../m68klink.py -o "${OUT%.md}_engine.md" --pad 131072 --data-base 0x2C000 --data-objs none --layout-in data_layout.json $ENG
exit 0
fi
python3 ../m68klink.py -o "$OUT" -m "${OUT%.md}.map" --pad 131072 --data-base 0x2C000 --data-objs gdata.o,scrdata.o,cutdata.o,snddata.o --layout-out data_layout.json --data-out data_block.bin $ENG $DAT
python3 ../m68klink.py -o "${OUT%.md}_engine.md" --pad 131072 --data-base 0x2C000 --data-objs none --layout-in data_layout.json $ENG > /dev/null
python3 @WORK@/byo/inject.py "${OUT%.md}_engine.md" data_block.bin data_layout.json "${OUT%.md}_injected.md" > /dev/null
cmp "$OUT" "${OUT%.md}_injected.md" || { echo "engine + data block differs from the full link"; exit 1; }
