# Roadmap

Ideas and planned work that are not in the game yet. Nothing here has a date.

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

Effort: medium to high, mostly integrating the core and its licence.

Meanwhile, emulators such as mGBA can load multiboot images (`.mb`), so
`crashoot.bin` renamed to `crashoot.mb` could be tried in a GBA emulator
already on the Vita (not tested yet).

## In-game installer

Copy the disc image to `ux0:data/crashwoc/` and let the game extract and
verify the files the first time it starts, so no PC tool is needed. Needs
about 2.4 GB free while it installs (0.9 GB once the image is deleted).

## Performance

The goal is 60 fps on a stock Vita (444 MHz, no overclock) in every level.
Today most scenes run at 55–60 fps and the busiest (*Castle*) around 50.
