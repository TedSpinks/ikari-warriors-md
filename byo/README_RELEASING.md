# Making a release

1. Set the new version number in `VERSION` (for example `1.0.1`).
2. Commit and push your changes to `main`.
3. Wait for the Build workflow to finish. The **engine** job passes; the **release** job fails. That is expected.
4. In the run, under **Artifacts**, download `engine-...`, unzip it, and put `ikari_engine.bin` in the `engine/` folder.
5. Build the ROM:
   ```
   ./build_mac.sh YOUR_DISK.adf --arcade ikari.zip --sega "Altered Beast (USA, Europe).zip" --mdplus
   ```
6. Play-test the ROM.
7. Put the MD5 the build printed in `README.md`: the line by itself under "Check the result".
8. Record the engine:
   ```
   shasum -a 256 engine/ikari_engine.bin > engine/engine.sha256
   ```
9. Commit `README.md` and `engine/engine.sha256`, and push to `main`.
10. Wait for the Build workflow. Both jobs pass and a **draft** release appears on the Releases page.
11. Download `ikari-warriors-amiga-md-VERSION.zip` from the draft (not the "Source code" links), unzip it, and build the ROM from it. Check the MD5 matches the README.
12. Click **Publish release**.

If step 10's release job fails with "The engine changed", repeat from step 4 with the engine from that run.
