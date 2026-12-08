# Ikari Warriors for the Sega Genesis / Mega Drive

**Unofficial fan project.** This project is not affiliated with, endorsed by, or sponsored by SNK, Elite Systems or SEGA. This repository contains no game data: no disk image, graphics, music or sound. You must supply your own copy of the Amiga game disk and build the ROM on your own computer. Please do not share the ROM you build.

## About the project

*Ikari Warriors* is a fantastic arcade game, but it was designed to eat quarters. Its punishing difficulty is part of what makes it work in the arcade, but at home it can get in the way of the fun. A good home conversion needs to strike a different balance.

The **Amiga version** is widely regarded as the best home conversion: it looks remarkably close to the arcade original, but its difficulty is better balanced for home play, making it a much more enjoyable experience.

But being a computer game from 1987 came with compromises. The game was designed around the one-button joysticks of the era, and disk loading between screens meant that the title screen, high-score table and attract mode were reduced to the bare essentials. Two of the arcade's music tracks were also missing.

This project takes the Amiga version as its foundation, preserving what made it great while restoring many of the features that were missing from the original conversion:

-   **Modernized controls:** Full support for 3-button and 6-button Genesis controllers, including a Xeno Crisis-style twin-stick control scheme.
-   **Enhanced resolution:** The playfield now uses the Genesis' full 224-line vertical resolution, up from 192 lines in the original Amiga version. This 17% increase brings it much closer to the arcade original's 256-line playfield, without changing game logic or gameplay.
-   **Arcade presentation:** The original arcade intro, its high-score table and a fully featured attract mode.
-   **Two soundtracks:** Features the complete Amiga and arcade soundtracks, including two arcade tracks that were omitted from the original Amiga version.
-   **Bug fixes:** Fixes for bugs in the original Amiga game.

The goal is simple: keep everything that makes the Amiga version such a great home conversion, while giving it the presentation, soundtrack and controls it deserves.

## How to build

Choose the build method that suits your system. They all produce the same ROM, and **none requires you to compile the game engine**: the prebuilt engine code is included in `engine/` (it is our own code and contains no game data). The build tools extract the game data from your files and add it to the engine.

### What you need

| File or tool | Required? | What it provides |
|---|---|---|
| Amiga disk image `Ikari Warriors (1988)(Elite)[cr Flashtro][f 680x0 Flashtro][t +12 Flashtro].adf`, 901,120 bytes, SHA-1 `13bc8fe4c35ed69cb55c651da21989ee593d4209` | Yes | The game graphics, level, sounds, music, pictures and text |
| Arcade ROM set `ikari.zip` (containing `p7.3b`) | Optional | The arcade text font. Without it, the Amiga font is used (with thinner letters) |
| A Genesis ROM containing the Sega logo: Altered Beast (USA, Europe), Forgotten Worlds (World) v1.1 or Rambo III (World) v1.1 | Optional | The Sega logo animation at power-on. Without it, the logo screen is about two seconds of black |
| [MAME](https://www.mamedev.org/) and `ikari.zip` | Optional; required for MD+ | The five arcade tracks, recorded from your own ROM set with MAME and saved as audio files for MD+ |

The build checks the Amiga disk image's SHA-1 and reports if it does not match the expected version.

### Choose a build method

-   [**Docker**](#docker): The easiest option if you already have Docker, because there is nothing else to install. Python, Java and the build tools are all in the image.
-   [**macOS**](#macos): Requires [Homebrew](https://brew.sh). The script installs Python and Java with Homebrew, and can install MAME if you enable MD+.
-   [**Windows**](#windows): Needs Python 3 and a Java JDK; the script can offer to install them with `winget`. MD+ also needs MAME, which you download yourself.
-   [**Ubuntu**](#ubuntu): The script installs the required Python packages and Java JDK with `apt`. MAME is also installed when you enable MD+.
-   [**Verify the output**](#check-the-result): Check the resulting ROM's size and MD5.

Download the latest release ZIP from this repository's Releases page and unzip it. Put your Amiga disk image and any optional files (`ikari.zip` and the Sega ROM zip) in the unzipped folder, then run the commands below from that folder. In the examples, replace `YOUR_DISK.adf` with the name of your disk image (put it in quotes if the name contains spaces or brackets).

The build writes the ROM as `ikari.md`. The `ikari_work` folder left by the build contains data extracted from your disk image; do not share it.

### Arcade music (MD+)

MD+ lets a Genesis game play CD-quality tracks through a compatible flash cart or emulator. Add `--mdplus` (`-MdPlus` on Windows) along with your `ikari.zip`. MAME records the five arcade tracks from your ROM set, and the build saves them as `ikari_mdplus_01.wav` through `ikari_mdplus_05.wav`, plus a `.cue` file named after the ROM. Keep these files in the same folder as the ROM.

MD+ works in RetroArch's Genesis Plus GX core and on flash carts that support it, such as the MegaSD and Mega EverDrive Pro. On Windows you need to download MAME yourself; see [Windows](#windows).

The Options screen then shows a MUSIC setting (Amiga or arcade).

### Docker

If you would rather not run a script that installs tools on your computer, use the Docker image. It contains everything needed to build. Your files are read from the folder you mount, and the ROM is written there too.

Build the image once:

``` sh
docker build -t ikari-md .
```

Then build the ROM (the same command works on macOS, Linux and Windows PowerShell):

``` sh
docker run --rm --platform linux/amd64 -v "${PWD}:/data" ikari-md /data/YOUR_DISK.adf --arcade /data/ikari.zip --sega "/data/Altered Beast (USA, Europe).zip" --out /data/ikari.md
```

The image is the Intel / AMD (amd64) one on every computer; on Apple Silicon and other ARM computers Docker runs it through emulation, with the same result. Everything in it is pinned: the base image by digest, and every Ubuntu package from a dated snapshot of the Ubuntu archive, so you get the same tools whenever you build. Each build records the exact versions, which you can read with:

``` sh
docker run --rm --platform linux/amd64 --entrypoint cat ikari-md /etc/ikari-versions
```

The `.dockerignore` keeps your disk images, ROMs and zip files out of the image. Even so, do not share an image built from a folder containing those files.

### macOS

You need [Homebrew](https://brew.sh). The script installs Python and Java with Homebrew, and MAME too if you request MD+.

``` sh
./build_mac.sh YOUR_DISK.adf --arcade ikari.zip --sega "Altered Beast (USA, Europe).zip"
```

### Windows

Open PowerShell in the project folder (in File Explorer, click the address bar, type `powershell` and press Enter), then run:

``` powershell
powershell -ExecutionPolicy Bypass -File .\build_windows.ps1 -Disk YOUR_DISK.adf -Arcade ikari.zip -Sega "Altered Beast (USA, Europe).zip"
```

The script looks for Python 3 and a Java JDK. If either is missing and `winget` is available, it offers to install it (Python 3.12 and Eclipse Temurin 21); otherwise, it tells you where to download it. It then creates a private Python environment in `.venv`, builds the ROM, and prints its size and MD5.

`-ExecutionPolicy Bypass` allows this script to run under the default Windows execution policy.

**MD+ on Windows:** the script does not install MAME. Download it from [mamedev.org](https://www.mamedev.org/) (the Windows package unpacks itself into a folder), then add `-MdPlus -Mame "C:\path\to\mame.exe"` to the command above. If you unpack MAME into `C:\MAME`, or into a folder named `mame` inside the release folder, you can leave out `-Mame`.

### Ubuntu

``` sh
bash build_linux.sh YOUR_DISK.adf --arcade ikari.zip --sega "Altered Beast (USA, Europe).zip"
```

The script installs the required tools with `sudo apt`: Python 3 with NumPy, SciPy and Pillow, plus a Java JDK. MAME is installed when you use `--mdplus`.

### Check the result

Every build prints the ROM's size (**786,432 bytes**) and its MD5. With the Flashtro disk, `ikari.zip` and the Altered Beast logo, you should get:

| Build | MD5 |
|---|---|
| Normal | `6d5023302219932e7437d8948ad5f78e` |

The results should be the same on macOS, Windows and Linux, and in Docker. Without `ikari.zip` or a Sega ROM, the ROM bytes differ (different font or black logo screen), but the game is otherwise the same.

With `--mdplus`, the five music files are 12,719,660, 736,220, 2,838,908, 5,571,932 and 6,973,724 bytes. The music files' checksums can differ slightly between machines, so check their sizes:

``` sh
ls -l ikari_mdplus_0*.wav
```

In PowerShell:

``` powershell
Get-ChildItem ikari_mdplus_0*.wav | Select-Object Name, Length
```

## Detailed feature list

### Controls

-   **3-button pads:** Fire up (like NES Jackal or SMS The Ninja), fire forward and grenade each have their own button.
-   **6-button pads, twin-stick style:** Move with the D-pad and aim independently with X / Y / A / B (two together aim diagonally); fire with C. Optionally fire whenever an aim button is pushed (without also pushing C). Optional auto-fire.
-   **Remappable controls:** Configure each player's buttons in Options. Mappings are saved in SRAM.
-   **Pause:** Press START.

### Gameplay

-   **Smooth, responsive play:** The game is drawn at a smooth 60 fps with no screen tearing, and it plays at the original Amiga PAL speed, so you get modern smoothness without changing how the game feels. In our latency tests, the game responds to input about one frame sooner than the Amiga did.
-   **Enhanced resolution:** The playfield uses the Genesis' full 224-line vertical resolution, up from 192 lines in the original Amiga version. This 17% increase brings it much closer to the arcade original's 256-line playfield, without changing game logic or gameplay.
-   **Arcade-style lives and credits:** Each player starts with 3 lives and 3 credits, as in the arcade. The first credit starts the game and the other two let you continue after a game over. The Amiga version instead gave each player a flat 7 lives (the first life plus 6 extra).
-   **Drop-in co-op:** Player 2 can join at any time by pressing START on pad 2.
-   **More room in two-player games:** As in the arcade, the lead player can keep walking up the screen while their partner holds the scroll. In the Amiga version, the lead player could not move past the scroll line.

### Arcade presentation

-   The arcade **title sequence**, including the soldiers and their muzzle flashes, the IKARI reveal and the WARRIORS slide-in.
-   The arcade **level-start sequence**, with the soldiers walking in from below.
-   A **BEST 10 high-score table** with name entry, saved to SRAM. Reset it in the Options menu.
-   A full **attract loop**: title, high scores, then demo gameplay, in time with the music.
-   **Choice of look:** If you supply `ikari.zip`, the text uses the arcade's font. In Options, you can also choose Amiga or arcade colors for the text and for the background of the high-score table and level-start screen.
-   An **overscan** setting to choose between the full picture and a cropped view for CRT displays.

### Sound

-   **Amiga music:** all three tracks (Main Theme, Game Over and Name Entry).
-   **Arcade music:** all five tracks (Main Theme, Game Over, Title Theme, Name Entry and Gate Battle) through [MD+](#arcade-music-md), on hardware and emulators that support it. Without MD+, the game only uses the Amiga music.
-   Recreated **arcade sound effects** missing from the Amiga version, including the tank engine, the plane dive in the cutscene and the tank boarding sound.
-   A **music test** and a **sound test** in Options.

### Amiga bug fixes

-   **Bazooka soldiers almost never fired.** The Amiga game's random number generator depends on where the video beam is when it is called. In this particular spot, the second chance roll failed every time. In our tests, three rocket soldiers on screen fired nothing in 2,100 game ticks. They now fire at the rate the game's own code asks for.
-   **The helicopter only shot in 2 of its 8 directions.** The same random-number issue caused this. It now picks from all eight directions.
-   **Shots could collide with nearby scenery.** Bullets fired vertically while standing next to scenery could hit it unexpectedly, even when the scenery wasn't directly in their path.
-   **Wall gunners.** Two gunners on the gray roof wall near the end stood too high, and gunners standing on top of walls could not shoot out through the wall beneath them. They are now placed correctly and can fire in all directions.
-   **Corrupted tank graphics.** The Amiga game's data has damaged frames. Driving the red tank up, down or diagonally displayed corrupt frames. We rebuilt them from the blue tank's complete set, so the tank looks right in all eight directions.
-   **Corrupted pixels.** More damaged bytes in the game's graphics data left black specks in the dirt and next to enemy soldiers' legs. These have been corrected.

## How the build works

The game is split into two parts. The **engine** is the game's code, already compiled and included in the release download's `engine/` folder. The **data block** (graphics, level, sounds, music, pictures and text) is created on your computer from your own disk by the scripts in `byo/` and placed into the engine's ROM at a fixed address, with the header checksum recomputed.

The tools read the data directly from your disk image, so the repository holds only code and instructions, never game content. The engine is built by this repository's Build workflow. If you cloned the repository instead of downloading a release, see "Building the engine yourself" in `byo/README_BYO.md`, which also has more detail on the build.

## License

The code in this repository is under the [MIT License](LICENSE). The SGDK XGM2 sound driver and `xgm2tool.jar` in `THIRD_PARTY/` are by Stephane Dallongeville and are also MIT licensed; their license text is included there.

The games themselves, including their graphics, music and sounds, are not included and remain the property of their respective owners. You must supply your own copy of the Amiga disk. The arcade ROM set (`ikari.zip`) and the Genesis ROM with the Sega logo are optional, and you must supply your own copies of those too; nothing from them is included here.

------------------------------------------------------------------------

*A fan project for personal use, not affiliated with or endorsed by SNK, Elite Systems or SEGA. Ikari Warriors and the names of the other companies and products mentioned are trademarks of their respective owners.*