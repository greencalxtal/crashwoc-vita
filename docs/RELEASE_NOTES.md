# Release notes

## v0.4.0

The first-run and update screens are redesigned. The game itself is the same
as v0.3.2-beta.

### Files

| File | What it is |
|---|---|
| `crashwoc.vpk` | The game for the Vita (install with VitaShell) |
| `SHA256SUMS.txt` | Checksums |

No game files are included: you need your own GameCube disc (USA, `GCBE7D`).

### Changes

- The copy screen (first start) and the update screens share one new design:
  a sober look with the game's orange as the only accent, larger headings,
  wrapped text, and the Vita's own X, O, square and triangle shapes on the
  buttons.
- Every message says what happened and what the button does. The texts are
  in English, like the rest of the Vita screens.
- Progress shows the percentage and, once it is known, the time left.

### Known issues

- Not every level holds 60 FPS. If the speed changes too much, choose
  **Frame rate: 30 FPS** in pause > Options.
- Some crushing platforms in *Earth Crisis* may not show up.
- *Crash Blast* is not available on the Vita.

Please report problems with `ux0:data/crashwoc/crashwoc.log` and
`ux0:data/crashwoc/updater.log`.

## v0.3.2-beta

Fifth beta of the PS Vita port: the game can now update itself from GitHub
Releases. The rest of the game is the same as v0.3.1-beta. The updater was
tested on a real console with the previous release.

### Files

| File | What it is |
|---|---|
| `crashwoc.vpk` | The game for the Vita (install with VitaShell) |
| `SHA256SUMS.txt` | Checksums |

No game files are included: you need your own GameCube disc (USA, `GCBE7D`).

### Updating from the game

- At start, if the console is online and there is a newer release, the game
  offers it on one screen: `X: update now`, `O: not now`,
  `SELECT: skip this version`. The update is never forced.
- "Update now" downloads the VPK over HTTPS, checks its SHA-256 against the
  release's `SHA256SUMS.txt`, unpacks it and installs a small helper bubble
  that installs the new version and opens the game again.
- Saves (`ux0:data/crashwoc/save`) and the extracted game files
  (`ux0:data/crashwoc/files`) are kept.
- "Not now" asks again next start. "Skip this version" remembers that release
  in `ux0:data/crashwoc/update-skip.txt`.
- Offline, in airplane mode, or with `CWOC_UPDATE=0` in
  `ux0:data/crashwoc/env.txt`, the check is skipped silently.
- If anything fails, the downloaded VPK is kept at
  `ux0:data/crashwoc/update/crashwoc.vpk` for a manual install with VitaShell.

### Known issues

- The update screen is in English, like the first-run installer.
- Not every level holds 60 FPS. If the speed changes too much, choose
  **Frame rate: 30 FPS** in pause > Options.
- Some crushing platforms in *Earth Crisis* may not show up.
- *Crash Blast* is not available on the Vita.

Please report problems with `ux0:data/crashwoc/crashwoc.log` and
`ux0:data/crashwoc/updater.log`.

## v0.3.1-beta

Fourth beta of the PS Vita port: a fix for the levels where Crash fell through
the floor. The rest of the game is the same as v0.3.0-beta.

### Files

| File | What it is |
|---|---|
| `crashwoc.vpk` | The game for the Vita (install with VitaShell) |
| `SHA256SUMS.txt` | Checksums |

No game files are included: you need your own GameCube disc (USA, `GCBE7D`).

### Fixes

- Fixed the first world's level 3 (*Bamboozled*), the first world's boss
  (*Rumble in the Roks*) and the other Atlas-ball levels (*Eskimo Roll*,
  *Medieval Madness*, *Solar Bowler*): Crash no longer spawns or falls below
  the map and dies.
- No more death loop in the first boss encounter or when the opening story
  scene leads into one of those levels.
- Terrain scans use their own scratch buffer in the port instead of a limit
  based on GameCube addresses.
- Added `scripts/pc_levels.py`, a smoke test for every level (no crash, no
  bottomless fall).

### Known issues

- Not every level holds 60 FPS. If the speed changes too much, choose
  **Frame rate: 30 FPS** in pause > Options.
- Some crushing platforms in *Earth Crisis* may not show up.
- *Crash Blast* is not available on the Vita.

Please report problems with `ux0:data/crashwoc/crashwoc.log`.

## v0.3.0-beta

Third beta of the PS Vita port: the same game as v0.2.0-beta, with the final
documentation and the LiveArea art.

### Files

| File | What it is |
|---|---|
| `crashwoc.vpk` | The game for the Vita (install with VitaShell) |
| `SHA256SUMS.txt` | Checksums |

No game files are included: you need your own GameCube disc (USA, `GCBE7D`).

### Highlights

- LiveArea art in the VPK: bubble icon, background and startup image.
- New README with screenshots of the menu, the options and the FPS counter.
- The in-game installer, performance and controls of v0.2.0-beta are unchanged.

### Known issues

- Not every level holds 60 FPS. If the speed changes too much, choose
  **Frame rate: 30 FPS** in pause > Options.
- Some crushing platforms in *Earth Crisis* may not show up.
- *Crash Blast* is not available on the Vita.

Please report problems with `ux0:data/crashwoc/crashwoc.log`.

## v0.2.0-beta

Second beta of the PS Vita port.

### Files

| File | What it is |
|---|---|
| `crashwoc.vpk` | The game for the Vita (install with VitaShell) |
| `SHA256SUMS.txt` | Checksums |

No game files are included: you need your own GameCube disc (USA, `GCBE7D`).

There is no PC extractor any more: the game copies the files from your
disc image itself (see the README).

### Highlights

- Install the game from the Vita: copy your disc image to `ux0:data/crashwoc/`
  and start the game.
- Faster: half-precision fragment shaders and a fog shortcut for static
  geometry (Castle 50.3 → 57.5 fps in our test).
- Frame rate (30 / 60 FPS), screen mode and Show FPS in pause > Options.
- Tiptoe on Triangle, HUD counters on Select, a language selector, and
  vibration on a PS TV.

### Known issues

- Busy scenes can drop below 30 fps; use Frame rate: 30 FPS.
- Some crushing platforms in *Earth Crisis* may not show up.
- *Crash Blast* is not available on the Vita.

Please report problems with `ux0:data/crashwoc/crashwoc.log`.

## v0.1.0-beta

First public beta of the PS Vita port.

### Files

| File | What it is |
|---|---|
| `crashwoc.vpk` | The game for the Vita (install with VitaShell) |
| `crashwoc-extract.exe` | Windows: copies the game files from **your own** USA disc image |
| `crashwoc-extract-linux`, `crashwoc-extract-macos` | Same for Linux and macOS (Apple Silicon) |
| `SHA256SUMS.txt` | Checksums |

No game files are included: you need your own GameCube disc (USA, `GCBE7D`).

Installation: see the [README](../README.md).

### Highlights

- Whole game playable with saves, music, sound and the LiveArea bubble.
- Screen modes 4:3 / stretched / widescreen (Select + up) and frame lock
  (Select + down).
- Windows extractor with a small window: pick the disc image and the Vita
  (VitaShell USB mode, found automatically) or a folder, then Extract.
- Render thread on a second CPU core and GPU-side vertex streaming.

### Known issues

- *Crash Blast* (GBA link-cable minigame) is not available on the Vita.
- Some crushing platforms in *Earth Crisis* may not show up.
- Busy scenes can drop below 30 fps; level loads take about 8–13 s.

Please report problems with `ux0:data/crashwoc/crashwoc.log`.
