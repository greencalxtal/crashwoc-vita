# Roadmap

Ideas and planned work that are not in the game yet. Nothing here has a date;
effort is a rough guess (low / medium / high).

## Performance

The goal is **60 fps on a stock Vita (444 MHz, no overclock) in every level**.
Today most scenes run at 55–60 fps and the busiest (*Castle*) around 50.

| Idea | What it gives | Effort |
|---|---|---|
| Cheaper particles in *Castle* | The candle glows fill ~4 million pixels a frame (~6 ms of GPU): the main thing between *Castle* and 60 fps | medium |
| Half-precision maths in the shaders | Less GPU time per pixel, only where the picture stays the same | medium |
| Fewer GPU passes per frame | Count the passes and draws of each frame and merge or drop the ones not needed | medium |
| Game logic on a spare core | The busiest levels (*Jungle*, *Earth*) wait on the game thread; part of its work could run on core 2, or core 3 with the optional CapUnlocker plugin | high |
| The rest of the translated code in native C | ~1 ms a frame still runs through the PowerPC translator; each function is only switched when the game behaves exactly the same | medium |
| Native compressed textures | GameCube textures kept compressed on the Vita too: less memory and shorter loads | medium |
| Fresher shader starter set | Fewer one-time hitches the first time an effect shows up | low |
| No hitch when saving | Saving takes two frames of ~110 ms | low |

## Fixes

| Issue | Notes | Effort |
|---|---|---|
| Crushing platforms in *Earth Crisis* | Some may not show up (`a\earth_r`) | unknown |

## Features

| Idea | Notes | Effort |
|---|---|---|
| In-game installer | Copy the disc image to `ux0:data/crashwoc/`; the game extracts and verifies the files the first time it starts, so no PC tool is needed. Needs ~2.4 GB free while installing (0.9 GB after deleting the image) | medium |
| *Crash Blast* (GBA minigame) | See below | medium–high |
| Button remapping | Choose the action of each button in pause > Options (saved) | low–medium |
| 3D resolution option | Full resolution or dynamic (85 % when the GPU is busy) from pause > Options instead of `env.txt` | low |
| Release with LiveArea art | Bubble, background and startup image in the released VPK | low |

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
