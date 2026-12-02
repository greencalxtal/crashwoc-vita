# Crash Bandicoot: The Wrath of Cortex — PS Vita port

An **unofficial** native port of *Crash Bandicoot: The Wrath of Cortex*
(GameCube) to the PS Vita, built on the community decompilation.

**You need your own copy of the game.** This project contains **no game
files**: you copy your own disc image to the Vita, and the game takes its files
from it.

[Español](README.es.md) · [Releases](../../releases) · [Building](docs/BUILDING.md) · [Developing](docs/DEVELOPING.md)

![Installer screen](docs/images/extractor-en-1.png)

## Status: beta (v0.2.0-beta)

The whole game can be played: hub, levels, bonus rounds, bosses, vehicles,
saves, music and sound.

## What's new since v0.1.0-beta

- **Install from the Vita.** Copy your disc image to `ux0:data/crashwoc/` and
  start the game. It copies and checks the files the first time. You can stop
  and continue later. No PC program needed.
- **Faster.** Half-precision fragment shaders, and static geometry before the
  fog is drawn without the fog pass. Castle went from 50.3 to 57.5 fps in our
  test; the fog change added about 2 fps there.
- **Frame rate and screen options** in pause > Options: *Frame rate* (30 or
  60 FPS), *Screen mode* (4:3, stretched, widescreen) and *Show FPS*.
- **Controls:** tiptoe (GameCube Z) on Triangle; GameCube Y (HUD counters) on
  Select.
- **Languages:** a language selector (the console's language by default), and
  voices follow the chosen language. Power-up texts name the Vita buttons, in
  six languages.
- **Vibration** on a PS TV with a DualShock 3 or 4. The handheld Vita has no
  motor, so the option is hidden there.
- **Crash Blast** is hidden from the main menu, because there is no GBA on the
  Vita.

## Performance

The goal is **60 fps on a stock Vita (444 MHz, no overclock) in every level.**

- In the benchmark scenes (measured 2026-12-02): Castle 59.0 fps; Jungle,
  Earth and the hub 59.6–59.7 fps.
- Six more levels at full 3D resolution ran at 50–60 fps. Not every level
  reaches 60 yet.

## Known issues

- Busy scenes (many enemies, particles, steam) can drop below 30 fps. Use
  **Frame rate: 30 FPS** (pause > Options) for an even 30.
- Some crushing platforms in *Earth Crisis* (`a\earth_r`) may not show up.
- Loading a level takes about 8–13 seconds.
- *Crash Blast* (the Game Boy Advance link-cable minigame) is not available.

Reports are welcome. See [Reporting problems](#reporting-problems).

## What you need

- A PS Vita or PS TV with **HENkaku / Enso** and **VitaShell**.
- **libshacccg.suprx** on the console (vitaGL compiles shaders at runtime).
  If you have never installed it, use
  [ShaRKBR33D](https://github.com/Rinnegatamante/ShaRKBR33D): install its VPK,
  run it once, and it extracts `ur0:data/libshacccg.suprx`.
- Your own dump of the **USA GameCube disc** (game ID `GCBE7D`): `.iso`,
  `.gcm`, `.nkit.iso` or `.ciso`. For RVZ, WIA or GCZ images, convert to ISO in
  Dolphin first (right click > *Convert File...* > *ISO*).
- About **2.5 GB** free on `ux0:` while the Vita copies the files (**1 GB**
  after you delete the image).

## Installation

1. **Download** `crashwoc.vpk` from [Releases](../../releases) and install it
   with VitaShell (copy it to the Vita, press *Cross* on it, then *Install*).
2. **Copy your disc image** to `ux0:data/crashwoc/` (in VitaShell:
   *START > USB connection*, or *Select* for FTP).
3. Make sure `ur0:data/libshacccg.suprx` exists, then **start the game**. The
   first time, it checks the disc (USA, `GCBE7D`), copies the game files and
   checks every one. If you stop, it continues next time. At the end you choose
   whether to delete the disc image.

### Extracting on a PC (optional)

Use this if the Vita has little free space. Download the PC extractor from the
[v0.1.0-beta release](../../releases/tag/v0.1.0-beta) (for Windows, Linux or
macOS). It copies the game files from your image into a `crashwoc` folder. Copy
that folder to `ux0:data/` on the Vita.

## Controls

| Vita | Game |
|---|---|
| Left stick | Move |
| Cross | GameCube A (jump) |
| Square | GameCube B (spin) |
| Circle | GameCube X (crouch, slide) |
| Triangle | GameCube Z (tiptoe, with the sneak shoes) |
| L / R | GameCube L / R |
| Select | GameCube Y (shows the HUD counters while held) |
| Start | Start / pause |
| Start > Options > Screen | Screen mode: 4:3, stretched or widescreen (saved) |
| Start > Options > Frame rate | 30 FPS (even 30) or 60 FPS (saved) |
| Start > Options > Show FPS | Frame rate in the top-left corner, on or off (saved) |

Saves: `ux0:data/crashwoc/save/`. Log: `ux0:data/crashwoc/crashwoc.log`.

## Troubleshooting

- **Black screen or crash at start:** `ur0:data/libshacccg.suprx` is missing,
  or some files are missing from `ux0:data/crashwoc/files/`.
- **"The game files are not on this console yet":** copy the disc image to
  `ux0:data/crashwoc/` (not into a folder inside it).
- **"This is another disc":** only the USA disc (`GCBE7D`) works.
- **"The disc image is damaged or incomplete":** dump the disc again.
- **"The disc image is compressed":** convert it to ISO in Dolphin.

## Reporting problems

Open an issue with what happened, the level, and
`ux0:data/crashwoc/crashwoc.log`. The log includes performance numbers every
5 seconds.

## Building from source

See [docs/BUILDING.md](docs/BUILDING.md). In short: the decompilation is
downloaded from the port's fork of it (the `vita-port` branch of
greencalxtal/crashwoc-decomp-gc, pinned in `patches/DECOMP_COMMIT`), and the
build needs your own `main.dol`.

To work on the port without a Vita, see [docs/DEVELOPING.md](docs/DEVELOPING.md).

## How it works

The decompiled C runs natively on the Vita's ARM CPU. Functions that are not
decompiled yet are translated from the game's PowerPC code at build time. The
GameCube graphics (GX) are emulated on OpenGL ES through vitaGL. See
[port/README.md](port/README.md) for the technical details.

## Credits

- The **Crash Bandicoot: The Wrath of Cortex decompilation** community:
  [denzi-gh/crashwoc-decomp-gc](https://github.com/denzi-gh/crashwoc-decomp-gc)
  and its contributors. This port would not exist without their work.
- [vitaGL](https://github.com/Rinnegatamante/vitaGL) and
  [ShaRKBR33D](https://github.com/Rinnegatamante/ShaRKBR33D) by Rinnegatamante.
- [VitaSDK](https://vitasdk.org) and the PS Vita homebrew community.
- [decomp-toolkit](https://github.com/encounter/decomp-toolkit) by encounter.

## Legal

This is an unofficial fan project, not affiliated with or endorsed by
Activision, Traveller's Tales, Nintendo or Sony. *Crash Bandicoot* is a
trademark of its owners. No game files are included: you must own the game
and use your own disc. The port's own code (`port/`, `extractor/`, `scripts/`)
is under the MIT license (see [LICENSE](LICENSE)); the decompilation is not part
of this repository.
