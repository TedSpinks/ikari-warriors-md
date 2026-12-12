# Ikari Warriors for the Mega Drive: build it from your own disk

**Simple option: the Flashtro disk image alone is enough.** Everything else below is optional and only adds the arcade text font and the Sega boot logo.

This project does not contain any data from the Amiga game, the arcade game, or a Sega ROM. You supply your own copy of the Amiga game disk; the tools in `byo/` read the graphics, map, sound and text from it and build the ROM on your machine.

## What you need

| input | required? | what it gives | check |
|---|---|---|---|
| Amiga disk image **Ikari Warriors (1988)(Elite)[cr Flashtro][f 680x0 Flashtro][t +12 Flashtro]**, `.adf`, 901,120 bytes | **yes** | everything: graphics, level map, spawn list, sound samples and music, pictures, ending text | SHA-1 `13bc8fe4c35ed69cb55c651da21989ee593d4209` |
| Arcade ROM set `ikari.zip`, member `p7.3b` | optional | the arcade text font for menus and screens | member SHA-1 `6c07323cc243df4c5c30bc0daedbff3887309f65` (CRC `a7eb4917`). Without it the text font comes from the Amiga font (thinner letters). |
| A Genesis ROM with the Sega logo artwork | optional | the Sega boot-logo animation | `byo/extract_sega_logo.py ROM OUTDIR` (a ROM or a zip). Supported: Altered Beast (USA, Europe), MD5 `2ed5293e46abe1e74edeb96da0e7a618`; Forgotten Worlds (World) v1.1, MD5 `c4b93e3420db39c312c2b4ba2b2a493f`; Rambo III (World) v1.1, MD5 `d0140fde92f051cde0b986b854f28e99` (use `md5sum` to check your file). All three give a byte-for-byte identical logo (tile-data SHA-1 `b00e0fb5f8411c7eadffcf2d111f0baa8ecaa272`). Only exact matches are accepted: the tool checks the tile data against that SHA-1, so any other ROM is reported and nothing is written. Without any ROM the logo screen is half a second of black. |
| MD+ audio tracks (arcade music) | optional, separate | arcade music through an MD+ cartridge / compatible emulator | `--mdplus` (needs `--arcade ikari.zip` and MAME: `--mame PATH` or `mame` on the PATH; the Docker image has it): MAME plays the five songs from your ROM set and the builder writes `ikari_mdplus_01..05.wav` and a `.cue` named after the ROM |


## Tools and prerequisites
**To build the ROM:** Python 3 with numpy, scipy and Pillow; Java (a JDK, to compile the three Amiga tunes with the SGDK/MIT `xgm2tool.jar` and `LoopFix.java`; the jar ships in `THIRD_PARTY/`, nothing is downloaded). All are free. **No compiler or assembler is needed:** the game code is already built and ships in `engine/` of the release download (our own code, MIT, no game data; a clone of the repository does not have it, see "Building the engine yourself"); the build turns your files into the data block and injects it.
**Only for `--mdplus`:** MAME (renders the arcade music from your own `ikari.zip`).
**Only for building the engine yourself** (developers): clang with the m68k target, `llvm-objdump` and GNU as for the 68000 (`binutils-m68k-linux-gnu`). `Dockerfile.engine` has them (pinned).

## Build it: one command
```
python3 byo/build_ikari.py FLASHTRO.adf [--arcade ikari.zip] [--sega ROM_OR_ZIP] [--out ikari.md]
```
It checks the disk's SHA-1, copies the sources it needs into a scratch folder (`ikari_work`, deleted and recreated each run), extracts the data from your disk, adds the optional arcade font and Sega logo, compiles the tunes, writes the data block (`byo/mkblock.py`) and injects it into the prebuilt engine (`engine/ikari_engine.bin`; `byo/inject.py` also fixes the header checksum). The shipped `THIRD_PARTY/xgm2tool.jar` is checked against a SHA-256; `--xgm2tool` or `XGM2TOOL` use another copy. Missing tools are listed before anything is built. The scratch folder holds data from your disk: do not publish it.

**The result is the same on every system.** Because the game code is not compiled on your machine, the compiler version no longer matters. The MD5 to expect (Flashtro disk, the arcade `ikari.zip` and the Altered Beast (USA, Europe) logo) is in the table in `README.md`. Without the arcade ROM or a Sega ROM the bytes differ (other text font, black logo screen; the black screen lasts about two seconds).

`--rebuild-engine` compiles the game code as part of the build instead of using the engine in `engine/` (the developer tools below and a Linux-like system with `bash`; use Docker on Windows). To build just the engine, see "Building the engine yourself".

### The easiest way: one script
Put your files (the disk image, and optionally `ikari.zip` and the Sega ROM zip) in the release folder, then run the script from that folder. Each script installs what it needs, builds, and lists the results. Python packages come from `requirements.txt` (version ranges). They accept the same options as `build_ikari.py` (`--arcade`, `--sega`, `--out`, `--mdplus`).

**macOS** (needs [Homebrew](https://brew.sh); the script installs python and openjdk, and mame with `--mdplus`):
```
./build_mac.sh "YOUR_DISK.adf" --arcade ikari.zip --sega "Altered Beast (USA, Europe).zip" --mdplus
```

**Ubuntu / Debian:** `bash build_linux.sh "YOUR_DISK.adf" --arcade ikari.zip --mdplus` (installs the packages with `sudo apt`).

**Windows 10 / 11** (native: no WSL, no Docker, no compiler; works with the Windows PowerShell 5.1 that comes with Windows 10, and with PowerShell 7). Put your files in the unzipped release folder, open PowerShell there (in File Explorer: click the address bar, type `powershell`, press Enter) and run:
```
powershell -ExecutionPolicy Bypass -File .\build_windows.ps1 -Disk "YOUR_DISK.adf" -Arcade "ikari.zip" -Sega "Altered Beast (USA, Europe).zip"
```
Options: `-Out NAME.md`, `-MdPlus`, `-Mame "C:\path\to\mame.exe"`. The script looks for Python 3 and a Java JDK; if one is missing and `winget` is available it offers to install it (Python 3.12, Eclipse Temurin 21), otherwise it tells you where to download it. It then makes a Python environment in `.venv`, installs numpy, scipy and pillow there, builds, and prints the file sizes and the ROM's MD5. `-ExecutionPolicy Bypass` only lets this one script run on a default Windows. `-MdPlus` needs MAME from mamedev.org (unzip it anywhere, pass `-Mame`).

### By hand, on Ubuntu
```
sudo apt install python3 python3-numpy python3-scipy python3-pil default-jdk-headless
sudo apt install mame    # only for --mdplus
python3 byo/build_ikari.py YOUR_DISK.adf --arcade ikari.zip
```

### With Docker (if you would rather not run a script that installs things)
```
docker build --platform linux/amd64 -t ikari-md .
docker run --rm --platform linux/amd64 -v "$PWD":/data ikari-md /data/YOUR_FLASHTRO_DISK.adf --out /data/ikari.md [--arcade /data/ikari.zip] [--sega /data/ROM.zip] [--mdplus]
```
Run both from the release folder, with your disk (and optional ROMs) in the folder you mount at `/data`. Nothing is installed on your computer: the image holds Python, Java and (unless you build with `--build-arg WITH_MAME=no`) MAME; your files are read from the mounted folder and the ROM is written next to them. Your own files are kept out of the image (`.dockerignore` leaves out disks, zips and ROMs), but do not share an image you built from a folder that holds them anyway.
What is pinned: the base image by digest (the exact Ubuntu 24.04 image, for Intel/AMD and Apple Silicon), the tune tool (it ships in the release and is checked against a SHA-256), and the game code (prebuilt). The Ubuntu packages (Python, numpy, scipy, Pillow, Java, MAME) come from the Ubuntu 24.04 archive as it is on the day you build; within one Ubuntu release the archive only gets bug and security fixes. Each build writes the exact versions it got to `/etc/ikari-versions` (`docker run --rm --platform linux/amd64 --entrypoint cat ikari-md /etc/ikari-versions`), and the MD5 above tells you whether the result is right.
For developers, `Dockerfile.engine` builds the game code with every tool version pinned: see "Building the engine yourself" below.

### Check the result by file size
Every build prints the ROM's MD5. A quick extra check is the file sizes. The ROM is **786,432 bytes**. With `--mdplus` the five music files are:

| File | Bytes |
|---|---|
| `ikari_mdplus_01.wav` | 12,719,660 |
| `ikari_mdplus_02.wav` | 736,220 |
| `ikari_mdplus_03.wav` | 2,838,908 |
| `ikari_mdplus_04.wav` | 5,571,932 |
| `ikari_mdplus_05.wav` | 6,973,724 |

macOS / Linux (Terminal): `ls -l ikari.md ikari_mdplus_0*.wav`

Windows (PowerShell, any version): `Get-ChildItem ikari.md, ikari_mdplus_0*.wav | Select-Object Name, Length`

(The sizes are the same on Intel/AMD and Apple Silicon, and with MAME 0.261 and 0.289. The music files' checksums can differ in the last bit between machines; the ROM's cannot.)

**Same result on Intel/AMD (amd64) and Apple Silicon (arm64)?** The ROM: yes, byte for byte, because the game code is prebuilt and the data conversion gives the same bytes. The MD+ music WAVs differ in rounding only: about 0.01 % of the samples differ, by at most 2 out of 32768, so the checksums of the WAV files depend on the machine type.


### Building the engine yourself
The release download already contains the engine (`engine/ikari_engine.bin`). It is made by this repository's Build workflow (`.github/workflows/build.yml`) in the container that `Dockerfile.engine` describes. If you cloned the repository instead of downloading a release, build the engine first. It needs no disk image and no game files:
```
docker build --platform linux/amd64 -f Dockerfile.engine -t ikari-md-engine .
docker run --rm --platform linux/amd64 -v "$PWD/engine":/out ikari-md-engine --out /out
```
`Dockerfile.engine` fixes the two tools that shape the engine (Ubuntu 24.04, Intel/AMD image, which runs under emulation on Apple Silicon; clang/LLVM 18.1.3, GNU as 2.42; the build stops if clang or as are not those versions). If a bug fix within Ubuntu 24.04 ever changes the compiled engine, its SHA-256 changes and the release workflow stops until it is checked again (see `byo/README_RELEASING.md`). Without Docker: `python3 byo/build_engine.py`, which needs clang with the m68k target, `llvm-objdump` and GNU as for the 68000. Other tool versions give a different compiled engine and so a different ROM MD5.

The engine is compiled against `engine/iface/` (constants, counts and pointer tables that say where the data goes, with no data in them) and linked with `engine/data_layout.json`. `byo/build_ikari.py` then adds the data block made from your own files.

### Making a release (maintainers)
The full procedure, with the checks and the things that have gone wrong before, is in `byo/README_RELEASING.md`. In short:

1. Change the code on a branch and open a pull request. The Build workflow builds the engine and attaches it to the run (Artifacts).
2. Download it into `engine/`, build the finished ROM with all the optional inputs, and put the ROM's MD5 in the table in `README.md`. Record the engine it was made with: `sha256sum engine/ikari_engine.bin > engine/engine.sha256`. Push both to the branch. The workflow's "Is the release ready?" step then stops warning.
3. Set `VERSION` to the new number, and merge. The workflow builds the engine again, checks that it is the recorded one, and makes a draft release with the download ZIP (`ikari-warriors-amiga-md-VERSION.zip`, engine included).
4. Look at the draft on the Releases page and publish it.

### The build steps, if you want to run them by hand
1. `python3 byo/extract.py FLASHTRO.adf byo/recipe_flashtro_only.json OUT`
2. Optional: `python3 byo/extract_sega_logo.py ROM OUT`, `python3 byo/extract_arcade.py p7.3b OUT`, or `python3 byo/arcade_font_fallback.py OUT/demo/data/hud/font_16x8_4bpp.bin OUT`.
3. `sh build.sh main28.c ikari.md`.

## Licence
Our code, scripts, recipes and recorded demo inputs are under the MIT licence (`LICENSE`). Third-party parts keep their own licences (`THIRD_PARTY/`). This project is not affiliated with or endorsed by SNK, Elite Systems or Sega; it contains no game data, and you supply your own copies.

## What the repository contains
- Our code: the game engine (C, 68000 and Z80 assembly; built by the workflow and shipped prebuilt in the release download's `engine/`, with no game data in it), the build scripts, the linker `m68klink.py`, the extraction and checking tools (`byo/`), the recipes (disk offsets, lengths, SHA-1 checksums: no game bytes), menus and texts in our own wording, the recorded demo inputs (`demo_rec/*.srm`: controller presses), measured timing tables.
- `noise_params_a5.json`, `noise_params_b0.json`: the settings `synth_noise.py` uses to synthesise the plane-dive and tank-boarding sounds when the ROM is built (noise level in 40 bands and main tones every 19 ms).
- Third party, MIT: the SGDK XGM2 driver (Z80) and `xgm2tool.jar` (both ship in the release; licence text in `THIRD_PARTY/`).

## Your files
The scratch folder left by the build (`ikari_work`) holds data extracted from your own disk and is meant to stay on your computer, like your disk image, your ROM files and the ROM you build.
