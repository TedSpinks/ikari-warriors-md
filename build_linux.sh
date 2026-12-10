#!/bin/bash
# Build Ikari Warriors for the Mega Drive on Ubuntu/Debian (also used inside Windows WSL by build_windows.ps1).
#   bash build_linux.sh YOUR_DISK.adf [--arcade ikari.zip] [--sega ROM_OR_ZIP] [--out ikari.md] [--mdplus]
# Installs missing packages with sudo apt (you may be asked for your password), 
# builds, and prints the result. Inside WSL, when this folder is on a Windows drive (/mnt/c/...), the build runs in a copy in
# ~/ikari-build (much faster) and the results are copied back into this folder.
set -euo pipefail
SRC="$(cd "$(dirname "$0")" && pwd)"
if [ $# -lt 1 ]; then sed -n '2,3p' "$0"; exit 1; fi

mdplus=0; out=ikari.md; prev=""
for a in "$@"; do
  if [ "$a" = "--mdplus" ]; then mdplus=1; fi
  if [ "$prev" = "--out" ]; then out="$a"; fi
  prev="$a"
done

pkgs="python3 python3-numpy python3-scipy python3-pil default-jdk-headless ca-certificates"
if [ "$mdplus" = 1 ]; then pkgs="$pkgs mame"; fi
missing=""
for p in $pkgs; do
  if ! dpkg -s "$p" >/dev/null 2>&1; then missing="$missing $p"; fi
done
if [ -n "$missing" ]; then
  echo "installing:$missing"
  sudo apt-get update
  sudo apt-get install -y --no-install-recommends $missing
fi
export PATH="/usr/games:$PATH"

case "$SRC" in
  /mnt/*)
    WORK="$HOME/ikari-build"
    echo "copying the folder to $WORK (faster than building on a Windows drive) ..."
    mkdir -p "$WORK"
    cp -a "$SRC"/. "$WORK"/
    ;;
  *) WORK="$SRC" ;;
esac
cd "$WORK"

extra=""
if [ "$mdplus" = 1 ]; then extra="--mame $(command -v mame)"; fi
# shellcheck disable=SC2086
IKARI_WRAPPED=1 python3 byo/build_ikari.py "$@" $extra

if [ "$WORK" != "$SRC" ]; then
  d="$(dirname "$out")"
  cp -f "$WORK/$out" "$SRC/$out"
  if [ "$mdplus" = 1 ]; then cp -f "$WORK/$d"/ikari_mdplus_0*.wav "$WORK/${out%.md}.cue" "$SRC/$d/"; fi
  echo "results copied to $SRC"
fi
echo "---"
cd "$SRC"
d="$(dirname "$out")"
if [ "$mdplus" = 1 ]; then
  ls -l "$d/$(basename "$out")" "$d/$(basename "${out%.md}").cue" "$d"/ikari_mdplus_0*.wav
else
  ls -l "$d/$(basename "$out")"
fi
if [ "$mdplus" = 1 ]; then echo "Keep the ROM, the .cue file and the five .wav files together in the same folder."; fi
