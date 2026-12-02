# Building from source

The repository holds only the port. The decompilation it runs on comes from
its own repository at a pinned commit (`patches/DECOMP_COMMIT`): the
`vita-port` branch of [greencalxtal/crashwoc-decomp-gc](https://github.com/greencalxtal/crashwoc-decomp-gc),
a fork of the community decompilation whose commits carry the port's changes
(all under `#ifdef PORT`, so the GameCube matching build is unchanged). The build also needs **your own**
`main.dol` from the USA disc (`GCBE7D`, SHA-1
`c9cbd49a9eb0006f55533eb7d0fb5ebe2a73b72f`): part of the game code that is not
decompiled yet is translated from it, and its data tables are converted from it.

Linux or WSL is recommended.

## Requirements

- Git, CMake ≥ 3.16, Ninja, Python 3 with `pyelftools` (`pip install pyelftools`).
- PS Vita: [VitaSDK](https://vitasdk.org) with the packages `vitaGL`,
  `vitashark`, `SceShaccCgExt`, `libmathneon`, `taihen` and `sdl2`
  (`vdpm` installs them). `scripts/build_vita.sh` also builds its own vitaGL
  (`scripts/build_vitagl.sh`: the VitaSDK package's commit with
  `HAVE_SHADER_CACHE=1`, so shaders are compiled once per install, not once
  per session) into `build-vitagl/`; `CWOC_SDK_VITAGL=1` links the VitaSDK
  vitaGL instead. If `shader-seed/` exists (made on a console with
  `scripts/shader_seed.py`: the game's GPU programs, compiled ahead of time)
  it is packed into the VPK, and a first start compiles nothing it has.
- PC (optional, for development): 32-bit `gcc-multilib`, SDL2 and OpenGL
  development packages (i386), or [zig](https://ziglang.org) and the SDL2
  sources ([DEVELOPING.md](DEVELOPING.md)).

## Steps

```sh
# 1. decompilation (with the port's changes) -> ./decomp
./scripts/setup_decomp.sh

# 2. your main.dol (from your disc image)
mkdir -p decomp/orig/GCBE7D/sys
./dist/crashwoc-extract --dol decomp/orig/GCBE7D/sys/main.dol "Crash (USA).iso"
#    (or copy sys/main.dol extracted with Dolphin)

# 3. VPK
export VITASDK=/usr/local/vitasdk
./scripts/build_vita.sh            # -> build-vita/crashwoc.vpk
```

`build_vita.sh` runs the decompilation's `configure.py` and
`ninja build/GCBE7D/config.json` (decomp-toolkit splits the DOL into assembly),
then configures `port/` with CMake. LiveArea art: set
`CWOC_LIVEAREA_DIR=<folder>` (see `port/README.md`).

PC build (development: checking that a change keeps the game the same,
without a Vita; see [DEVELOPING.md](DEVELOPING.md)):

```sh
./scripts/build_pc.sh              # -> build-pc/crashwoc
CWOC_DATA=/path/to/crashwoc/files ./build-pc/crashwoc
```

## The extractor

```sh
cd extractor
GOOS=windows GOARCH=amd64 go build -trimpath -ldflags "-s -w -H windowsgui" -o ../dist/crashwoc-extract.exe .
GOOS=linux   GOARCH=amd64 go build -trimpath -ldflags "-s -w" -o ../dist/crashwoc-extract-linux .
GOOS=darwin  GOARCH=arm64 go build -trimpath -ldflags "-s -w" -o ../dist/crashwoc-extract-macos .
```

On Windows the extractor is a small window (plain Win32, no cgo:
`gui_windows.go`, `dialogs_windows.go`); with two or more arguments it runs
in the console instead. `rsrc_windows_amd64.syso` holds the icon, the
Common Controls 6 / DPI manifest and the version info, built from
`extractor/winres/` with
`llvm-windres --target=pe-x86-64 -O coff -i app.rc -o ../rsrc_windows_amd64.syso`.

`extractor/manifest.csv` lists the file names, sizes and SHA-256 of a good USA
dump (no game data) to verify what is extracted. The VPK carries it too: the
game extracts the files itself on its first start (`port/src/port_extract.c`,
screen in `port_extract_ui.c`). `scripts/test_extract.py` tests that code on
the PC with your own game files.

## Changing the decompiled code

Work inside `decomp/` on the `vita-port` branch, commit there, push it to the
fork, and write the new commit id into `patches/DECOMP_COMMIT`:

```sh
cd decomp && git commit -a && git push fork vita-port
git rev-parse HEAD > ../patches/DECOMP_COMMIT
```

Technical notes: [port/README.md](../port/README.md).
