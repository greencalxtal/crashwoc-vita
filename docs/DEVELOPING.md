# Developing the port (with or without a PS Vita)

Most work on the port now is performance: the goal is 60 fps on a stock Vita
(444 MHz, no overclock) in every level ([ROADMAP.md](../ROADMAP.md)). This
page explains how to try an idea on a PC, how to prove that it does not
change the game, and how to measure it on a Vita.

## The rule

A change is accepted only if the game behaves **exactly** the same and every
frame looks the same: the same draws, Crash in the same place, the same random
numbers. Faster but slightly different is not accepted, because small
differences in game state grow (a crate that breaks a frame later, a
checkpoint that does not save).

This matters most for the decompiled C. Functions that are not "matching" in
the decompilation can compute something slightly different from the original
code (for example `UpdateCrates`: broken checkpoint crates). Do not switch
the port to such C without checking it as described below.

Some decompiled code compares pointers with **absolute GameCube addresses**
(for example the terrain scan stack's limit in `NewScanHandelFull`, written
in the decomp as an offset from `debkeydata`). Those addresses only make
sense with the GameCube's linker layout: on the port the comparison can
silently reject every call and make whole features stop working (before the
scan stack got its own port buffer, every handle-based terrain scan returned
nothing and the Atlas-ball levels fell through the floor). When porting such
code, give it its own buffer and bound it by that buffer's size.

## Every idea behind a switch

Each idea is a `CWOC_*` environment variable whose default keeps the current
behaviour. On the PC the variables come from the environment; on the Vita
from `ux0:data/crashwoc/env.txt` (one `KEY=VALUE` per line). So one build
compares all ideas, on the PC and on the Vita.

When an idea is a shortcut for something the game already computes (a cache,
a list kept up to date instead of a search), give it a mode `=2` that does
both and logs how often the results differ. That count must be 0.

## The PC build

The PC build (32-bit x86 Linux, desktop OpenGL) runs the same game code, the
same GX emulation and the same translated PowerPC code as the Vita. It does
not tell you how fast the Vita will be; it tells you whether a change keeps
the game and the picture the same, in seconds instead of minutes.

```sh
scripts/build_pc.sh        # -> build-pc/crashwoc
```

Like `build_vita.sh` it needs `decomp/`, your own `main.dol`, Python 3 with
`pyelftools`, CMake and Ninja ([BUILDING.md](BUILDING.md)). For the compiler
and SDL2 it picks one of two ways:

- **gcc**: a 32-bit GCC and the i386 SDL2 and OpenGL development packages
  (Debian/Ubuntu: `gcc-multilib`, `libsdl2-dev:i386`, `mesa-common-dev`).
- **zig**, when those are missing: set `ZIG` to a [zig](https://ziglang.org)
  binary and `SDL2_SRC` to an SDL2 2.x source folder or archive (from
  libsdl.org). The script builds SDL2 into `build-pc-deps/` with only its
  headless video driver and no sound output, so no X11, Wayland or audio
  development packages are needed; only the i386 OpenGL/EGL runtime
  (`libgl1:i386`, `libegl1:i386`). clang then compiles the game:
  `gen_dol_data.py --probe` recovers the types of the game's data that clang
  leaves out of its debug information, so the data tables come out the same
  as with GCC.

`CWOC_PC_CC=gcc|zig` forces one way. To play it (keyboard: arrows = stick):
`CWOC_DATA=<your files/ folder> build-pc/crashwoc` (the zig build has no
window: add `SDL_VIDEODRIVER=offscreen` and use screenshots).

A crash on the PC prints the faulting address and the call stack; turn the
addresses into functions with `addr2line -f -e build-pc/crashwoc <address>`.

## Checking that a change keeps the game the same

`scripts/pc_run.py` plays the benchmark scenes (the ones `bench_vita.py` uses
on the Vita: castle, jungle_mv, hub_mv, earth_mv, ...) with recorded input
and a fixed clock (`CWOC_FIXEDTIME=1`: every frame is 1/60 s), without a
window, once per variant:

```sh
scripts/pc_run.py OUT --hash --shot 2400 --only castle,jungle_mv,hub_mv,earth_mv \
    --variant base: --variant idea:CWOC_MYIDEA=1
```

- `--hash` turns on `CWOC_DRAWHASH=2`: per frame the log gets a hash of every
  GX call the game made (arguments, matrices, vertex data; pointers by what
  they point to), and every 30 frames Crash's position and the random seeds.
  `scripts/drawhash_cmp.py OUT/base OUT/idea` compares them and names the
  first frame and the GX calls that differ.
- `--shot 2400` saves frame 2400 of every scene as a PPM;
  `scripts/ppm_diff.py A B --out diff.ppm` counts the pixels that differ.

`scripts/pc_levels.py` is the quick smoke test: it starts every level
(`0-37` by default), skips the story scene, and fails if the game crashes or
if Crash keeps falling for several samples and more than 100 units (the
bottomless-fall regression that the terrain scan stack fix addressed).

`pc_run.py` compares every variant with the first one and exits with 1 if
anything differs. Each scene takes a few seconds, so a change can be checked
in every level: `--only lvl0_mv,lvl1_mv,...` (`lvlN` warps to level N; the
four benchmark scenes alone missed a change that only shows in level 17).
Run the reference twice (`--variant base: --variant base2:`) to see which
scenes repeat exactly: on the PC, levels 9, 12, 30 and 31 draw slightly
differently between two identical runs (the game state stays the same), and
levels 38-40 and 42 and up do not run.

Both checks have been tried on known cases: the same build run twice, or
with a switch that must not change anything (`CWOC_SMWALK=0`), gives identical
hashes and pictures; `UpdateCrates` in the decompilation's C instead of the
translated original changes the draws from frame 457 and the random seed from
frame 480 on the PC, as it does on the Vita. Crash's position and the random
seeds of a PC run also matched those of a Vita run for all 2400 frames.

Other useful options: `CWOC_DRAWHASH_CALLS=<frame>` (one line per GX call of
that frame, to see what differs), `CWOC_WARP=<level>@<frame>` and
`CWOC_INPUT=...` (scripted input); all are listed in
[port/README.md](../port/README.md).

### Translated code to C

Part of the game still runs as translated PowerPC code (`port/recomp.txt`)
because the decompilation's C for it does not match the original. When the
C of a function keeps every scene identical, it can be offered behind a
switch: rename its definition to `Name__native` under `#ifdef PORT` in the
decompilation and mark it `Name !native=CWOC_X` in `recomp.txt`; with
`CWOC_X=1` the translation calls the C instead. The build option
`-DCWOC_RECOMP_LIST=<copy of the list>` tries a list without touching the
tree.

To find where a function's C goes wrong, run the PC build with `CWOC_X=2`:
every call runs both versions from a frozen copy of the game (two child
processes) and the log lists the memory words they leave differently
(`pvd <function> call <n>: <address> native <x> translated <y>`; `nm` on
`build-pc/crashwoc` names the variable). Add `CWOC_RT=1` for functions that
draw, so their GX commands are compared too. The first differing field and
the retail assembly around the code that writes it show the mistake.

### Work counts on the PC

The PC log ends with counts per frame: GX blocks, GL draws and vertices, and
the time of each part of the game frame (`tb`, `gt` lines). Fewer draws or
less time on the PC hints that an idea saves work; it is never a measurement
of the Vita, whose CPU and GPU are very different. `CWOC_PCPROF=20000` with
`CWOC_RT=1` samples where the game thread spends its time
(`scripts/pc_prof.py`).

## What only the Vita can check

- **Speed.** Anything about frames per second.
- **Shaders in half precision.** The Vita's fragment shaders run in half
  precision (`CWOC_HALF=1`, the default; `CWOC_HALF=0` turns it off); the PC
  computes at full precision, so the PC picture cannot show their rounding.
- **The GPU path of the Vita:** vitaGL and its patches (`patches/`), GXM
  scenes, the render thread and everything under `#ifdef PORT_VITA`.

For those, compare screenshots of the same frame on the Vita (with
`CWOC_FIXEDTIME=1`, `CWOC_SHOT_DIR`, `CWOC_SHOT_EVERY`, `CWOC_SHOT_FROM` in
`env.txt`) and `ppm_diff.py`.

## Measuring on the Vita

`scripts/bench_vita.py` drives a Vita over the network with
[vita-agent-use](https://github.com/shoui520/vita-agent-use) (its `serve`
running on the PC, `VAU_DIR` = its checkout): it installs a VPK, writes
`env.txt` per run, starts the game, waits for it to exit and downloads its
log.

```sh
scripts/bench_vita.py OUT --install build-vita/crashwoc.vpk --reps 1 \
    --only castle,jungle_mv,hub_mv,earth_mv --variant base: --variant idea:CWOC_MYIDEA=1
```

- `--steady 5` (default): each run stops after five 5-second windows of
  steady play after the last load; `_mv` scenes only count while Crash moves.
- Variants run interleaved, scene by scene, and `OUT/compare.md` shows the
  frames per second and the frame-time parts of each one against the first.
- One repetition separates ideas that gain more than ~1 fps; repeat the close
  ones (runs agree within ±0.3 fps).
- The same `--hash` check works on the Vita:
  `--steady 0 --frames 2400 --env CWOC_FIXEDTIME=1 --env CWOC_DRAWHASH=2`,
  then `drawhash_cmp.py` (with the hash on the game runs at 13–20 fps).

A new shader variant is compiled the first time it runs on a console: measure
with the shader cache warm (run once before measuring).

## Sending a change

- One idea per commit; the message says what it should gain and why, how it
  was verified (PC hash and pictures, and on the Vita if measured) and the
  numbers when there are some.
- A switch keeps its old default until it has been measured on a Vita.
- Changes to the decompiled code go to the `vita-port` branch of the
  decompilation fork, under `#ifdef PORT` ([BUILDING.md](BUILDING.md)).
