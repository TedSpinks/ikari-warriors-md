# Making a release (maintainers)

A release is one ZIP, `ikari-warriors-md-VERSION.zip`, on the GitHub Releases page. It holds this repository plus the prebuilt engine (`engine/ikari_engine.bin`). The ZIP never holds a disk image, a game ROM or a finished ROM.

The Build workflow (`.github/workflows/build.yml`) does the building. It never publishes anything: it makes a **draft** release, and you publish it yourself.

## What is checked before a release is made

The workflow's "Is the release ready?" step needs two things, and the release job stops (red) without them:

1. `README.md` has a real 32-character MD5 in the `| Normal |` row of the results table (not the `MD5_NORMAL` placeholder).
2. `engine/engine.sha256` holds the SHA-256 of the engine the workflow just built. This proves the README's MD5 was checked with that exact engine.

A red release job on a push to `main` that has not been through these steps is expected. The engine job still succeeds and attaches the engine to the run.

## What changes the engine, and what does not

The engine, and so its SHA-256 and the finished ROM's MD5, changes when you change:

- the game code and its build inputs in `gen/` (C, 68000 assembly, the generated tables in `engine/iface/`),
- `byo/build_engine.py`, `byo/mot2gas.py` and the other scripts the engine job runs,
- `Dockerfile.engine` (the build container), and, rarely, a bug-fix update to clang or GNU as in Ubuntu 24.04.

It does not change for edits to `README.md`, the build scripts for players (`build_mac.sh`, `build_linux.sh`, `build_windows.ps1`), `byo/build_ikari.py`, the other docs or the workflow. Those need no new engine hash. They still need a push, and a new draft release if players are to get them.

The same source normally gives the same engine. The engine container takes clang and GNU as from Ubuntu 24.04's normal archive, so a rare bug-fix update to one of them can change the engine without any change here: the release check then fails with "The engine changed". That is not an error in the code; build the ROM with the new engine, check it, and record the new MD5 and SHA-256 as in steps 3-5. If two runs of the same commit, made minutes apart, give different hashes, stop: something in the build is not reproducible.

## Steps

1. **Pick the version.** Put the new number in `VERSION` (for example `1.0.1`). A version that is already published, or whose tag exists, is refused: raise the number.
2. **Push the change.** Prefer a pull request, or run the workflow by hand (Actions, Build, Run workflow), so `main` is not red. Pushing straight to `main` also works; its release job will fail at the check above until step 5.
3. **Get the engine.** Open the run, scroll to Artifacts, download `engine-<commit>` and unzip it. Put `ikari_engine.bin` in the repository's `engine/` folder. Its SHA-256 is also printed in the run summary under "Engine". Use that value, not the digest GitHub shows next to the artifact (that is the digest of the artifact ZIP).
4. **Build the finished ROM with it.** Use all the optional inputs, so the README's result is the one players get:
   ```
   ./build_mac.sh YOUR_DISK.adf --arcade ikari.zip --sega "Altered Beast (USA, Europe).zip" --mdplus
   ```
   The ROM must be 786,432 bytes. `--mdplus` only adds the `.wav` and `.cue` files; the ROM is the same with or without it.
5. **Record the result** and push it:
   - Put the ROM's MD5 in the `| Normal |` row of `README.md`.
   - Record the engine: `shasum -a 256 engine/ikari_engine.bin > engine/engine.sha256` (macOS) or `sha256sum engine/ikari_engine.bin > engine/engine.sha256` (Linux). Do not commit `ikari_engine.bin` itself (it is in `.gitignore`).
   - Commit `README.md` and `engine/engine.sha256` and push to `main`.
6. **The workflow makes the draft.** It rebuilds the engine, checks it is the recorded one, and creates a draft release `vVERSION` ("Ikari Warriors for Mega Drive VERSION") with one asset, `ikari-warriors-md-VERSION.zip`. A draft from an earlier push is deleted and replaced.
7. **Test the draft.** On the Releases page, download the ZIP asset (not the "Source code" links: those have no engine). Unzip it and, on every route you can, run a build with your disk:
   - macOS, Linux, Windows, and Docker if you can.
   - The ROM's size and MD5 match the README.
   - The build prints the file list, and the "keep the ROM, the `.cue` file and the five `.wav` files together" note appears once with `--mdplus` and not without it.
   - The ZIP holds no `.github` folder, disk image or ROM.
8. **Publish** the draft. This creates the tag. It cannot be redone: to change anything afterwards, raise `VERSION` and start again.

## Things that have gone wrong before

- **Hidden files are skipped when copying.** `.github/`, `.gitattributes`, `.gitignore` and `.dockerignore` do not move with `cp *` or `mv *`, and Finder hides them. After copying files into the clone, run `git status` and check they are there. `git add -f .github` adds the workflow folder if needed.
- **Nothing from a game may be committed.** The workflow refuses disk images, ZIPs, `.wav`, `.cue`, finished ROMs and unexpectedly large files. The `.gitignore` also ignores every root-level `.md` file except `README.md`, because the build writes the ROM there as `ikari.md`. New docs go in a folder (like this one) and start with `README`.
- **Two different SHA-256 values.** The one in `engine/engine.sha256` and in the draft's notes is the engine's. GitHub's artifact digest is the artifact ZIP's. They never match.
- **Source code links.** GitHub adds "Source code (zip / tar.gz)" to every release. They are the repository without the engine and do not build.
