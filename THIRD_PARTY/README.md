Our own code is under the MIT licence (`../LICENSE`). The components below keep their own licences.

# Third-party components

- **SGDK** (Stephane Dallongeville), MIT licence, text in `SGDK_license.txt`: `gen/snd/drv_xgm2.bin` (XGM2 Z80 sound driver, shipped in this folder) and `xgm2tool.jar` (the tune packer, unmodified, shipped as `xgm2tool.jar` in this folder; SHA-256 `b676b66b3af27cb546d51f4d3437476b9ceba1fbe5f47b904789ffcb4211bfb3`; source: the SGDK repository, `tools/xgm2tool`). `gen/snd/jt/.../LoopFix.java` is our own small program that calls the tool's classes.
- Python, numpy, SciPy, Pillow, OpenJDK: installed by the build scripts or the Docker image, not shipped. clang/LLVM and GNU as are needed only to rebuild the game code (`--rebuild-engine`), not shipped.

- **MAME** (optional, not shipped): only for the MD+ music (`--mdplus`). The Docker image installs the Ubuntu `mame` package (GPL/BSD mix); your own copy is used outside Docker.
