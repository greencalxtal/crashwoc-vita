# Roadmap

Ideas and planned work that are not in the game yet. Nothing here has a date;
effort is a rough guess (low / medium / high).

## Performance

The goal is **60 fps on a stock Vita (444 MHz, no overclock) in every level**.
Measured on 2026-12-02 (the benchmark scenes, 2 runs each): *Castle* 59.0 fps,
*Jungle*, *Earth* and the hub 59.6–59.7. One run of six more levels at full 3D
resolution (no dynamic resolution) gave 50–60 fps; the slowest wait on the
CPU, others on the GPU. A fixed 60 fps in the heaviest levels is not certain.

Steps, in order:

1. **Measure every level.** One table with the frame rate of each level and
   what holds it back (game thread, render thread or GPU). So far only the
   benchmark scenes have been measured with care.
2. **Profile the slowest ones** with the tools in the repository
   (`CWOC_PCPROF`, `CWOC_PPCPROF`, `CWOC_GPUPROF`).
3. **Work on what several levels share**, starting with the table below.
4. **New shader starter set.** Done (2026-12-02): the seed was rebuilt for
   the half-precision shaders. Effects that are not in the seed still compile
   the first time they show up.

| Idea | What it gives | Effort |
|---|---|---|
| Cheaper material pass on the game thread | Preparing the draws takes 9–12 ms a frame in the heaviest level measured: the main thing between it and 60 fps | high |
| Game logic on a spare core | Part of the game thread's work on core 2, or core 3 with the optional CapUnlocker plugin | high |
| More geometry drawn without fog | Static meshes before the fog already skip it (*Castle* +2 fps); smaller boxes or other kinds of draws could follow | medium |
| Cheaper particles in *Castle* | The candle glows are still the dearest draw of the frame on the GPU | medium |
| Fewer GPU passes per frame | Count the passes and draws of each frame and merge or drop the ones not needed | medium |
| The rest of the translated code in native C | ~1 ms a frame still runs through the PowerPC translator; each function is only switched when the game behaves exactly the same | medium |
| Native compressed textures | Less memory and shorter loads; only where the picture stays the same | medium |
| Fresher shader starter set | Fewer one-time hitches the first time an effect shows up (the seed covers the benchmark scenes; other effects still compile once) | low |
| No hitch when saving | Saving takes two frames of ~110 ms | low |

Done: half-precision fragment shaders (*Castle* 50.3 → 57.5 fps; about 5 % of
the pixels change by one colour level out of 255, fewer than 0.1 % by two),
and the shader starter set rebuilt for them (2026-12-02).

## Fixes

| Issue | Notes | Effort |
|---|---|---|
| Crushing platforms in *Earth Crisis* | Some may not show up (`a\earth_r`) | unknown |

## Features

| Idea | Notes | Effort |
|---|---|---|
| Web extractor (WebAssembly) | A page that copies the files out of your own disc image, all in your browser (nothing is uploaded). Reuses the Go code kept in the `archive/extractor` branch. Open questions: RVZ images (decoding, or convert to ISO first), and where the files go (a ZIP download, since browsers cannot write folders freely) | medium |
| Update from GitHub Releases | At start, if there is a connection, offer the newest VPK, download it, verify it and install it with a helper bubble; never forced. Implemented in the current branch, waiting for the on-console test: `docs/AUTO_UPDATE.md` | medium |
| *Crash Blast* (GBA minigame) | See below | medium–high |

Done: the in-game installer (v0.2.0-beta: copy the disc image to
`ux0:data/crashwoc/`, and the game extracts and checks the files the first
time it starts) and the LiveArea art (v0.3.0-beta: bubble, background and
startup image in the VPK).

## Crash Blast (GBA minigame)

**Status:** not available. The main menu entry is hidden on the Vita.

On the GameCube, *Crash Blast* is a separate Game Boy Advance game: the
GameCube sends it to a GBA over the link cable (multiboot) and it runs on the
GBA from then on, without talking back to the GameCube. It is on the disc as
`files/crashoot.bin` (94 KB, a GBA multiboot image titled `CRASH4-BLAST`).

What it would take to play it on the Vita:

1. **A GBA emulator inside the port.** When the entry is chosen, the game
   pauses, a GBA core runs `crashoot.bin` (multiboot images load straight
   into the GBA's work RAM) and the game resumes when the player quits.
   Candidates: the mGBA core (MPL-2.0) or gpSP (GPL-2.0, fast on ARM, but
   it would make the whole VPK GPL).
2. **No BIOS file.** Nintendo's GBA BIOS cannot be shipped, so the core
   has to use its built-in replacement (mGBA has one).
3. **Screen and controls.** 240×160 scaled to 960×544, the GBA buttons
   mapped to the Vita's, and a way back to the game.
4. **Memory.** The emulator needs a few MB while the game is paused in the
   menu, which has to fit next to the game's own budget.

Meanwhile, emulators such as mGBA can load multiboot images (`.mb`), so
`crashoot.bin` renamed to `crashoot.mb` could be tried in a GBA emulator
already on the Vita (not tested yet).

## Decided against

- **Other versions of the game (PAL, Japan).** The port is built on the USA
  executable and checks every file against a good USA dump. The USA disc
  already has all six text languages and their voices, so other discs would
  add risk for almost nothing.
