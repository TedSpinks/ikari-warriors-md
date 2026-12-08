#!/bin/bash
# Build Ikari Warriors for the Mega Drive on macOS (Homebrew), without Docker.
#   ./build_mac.sh YOUR_DISK.adf [--arcade ikari.zip] [--sega ROM_OR_ZIP] [--out ikari.md] [--mdplus]
# Installs what is missing with Homebrew (python, openjdk, and mame with --mdplus), makes a Python
# virtual environment in .venv, then builds. Run it again any time; finished steps are skipped.
# Needs: Homebrew (https://brew.sh). The game code is not compiled (the prebuilt engine in engine/ is used), so no compiler is needed.
set -eu
cd "$(dirname "$0")"
if [ $# -lt 1 ]; then sed -n '2,3p' "$0"; exit 1; fi
if ! command -v brew >/dev/null 2>&1; then echo "Homebrew is not installed: see https://brew.sh" >&2; exit 1; fi
BP="$(brew --prefix)"

mdplus=0; out=ikari.md; prev=""
for a in "$@"; do
  if [ "$a" = "--mdplus" ]; then mdplus=1; fi
  if [ "$prev" = "--out" ]; then out="$a"; fi
  prev="$a"
done

formulae="python openjdk"
if [ "$mdplus" = 1 ]; then formulae="$formulae mame"; fi
for f in $formulae; do
  if ! brew list --formula "$f" >/dev/null 2>&1; then echo "installing $f ..."; brew install "$f"; fi
done
export PATH="$BP/opt/openjdk/bin:$BP/bin:$PATH"

if [ ! -d .venv ]; then "$BP/bin/python3" -m venv .venv; fi
# shellcheck disable=SC1091
. .venv/bin/activate
if ! python3 -c "import numpy, scipy, PIL" >/dev/null 2>&1; then pip install -q -r requirements.txt; fi

extra=""
if [ "$mdplus" = 1 ]; then extra="--mame $(command -v mame)"; fi
# shellcheck disable=SC2086
IKARI_WRAPPED=1 python3 byo/build_ikari.py "$@" $extra

echo "---"
d="$(dirname "$out")"
if [ "$mdplus" = 1 ]; then
  ls -l "$d/$(basename "$out")" "$d/$(basename "${out%.*}").cue" "$d"/ikari_mdplus_0*.wav
else
  ls -l "$d/$(basename "$out")"
fi
if [ "$mdplus" = 1 ]; then echo "Keep the ROM, the .cue file and the five .wav files together in the same folder."; fi
