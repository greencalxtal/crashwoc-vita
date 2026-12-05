# Crash Bandicoot: The Wrath of Cortex for PS Vita

Play the GameCube game natively on your PS Vita. This is an unofficial fan port,
built on the community decompilation, and a fork of
[the original Vita port](https://github.com/sebaz07/crashwoc-vita) that makes it
faster and easier to install.

**[Download](../../releases)** · [Release notes](docs/RELEASE_NOTES.md) ·
[Install](#install) · [Controls](#controls) · [Help](#help)

| | |
|---|---|
| ![The hub](docs/images/hub.png) | ![Snow level](docs/images/snow.png) |
| ![Castle level](docs/images/castle.png) | ![Garden level](docs/images/garden.png) |

The game can be played from start to finish, with saves, music and sound. It is
still a **beta** (v0.3.0-beta).

> **No game files are included.** You need your own copy of the **USA GameCube
> disc**.

## What this fork improves

### Smoother

Average frames per second on a PS Vita without overclock:

| Area | Original port | This fork |
|---|---|---|
| Hub | 32 | 60 |
| Castle | 29 | 59 |
| Jungle | 34 | 60 |
| Earth | 36 | 60 |
| Snow | 48 | 60 |

These are the opening areas of those levels; other places can run slower. In the
busiest scenes, the 3D picture is drawn at a slightly lower resolution to keep
the speed up.

![The hub at 58.5 fps, with the FPS counter on](docs/images/hub-fps.jpg)

*The hub with the FPS counter on (58.5 fps in this shot).*

- **Shorter loading:** a level loads in about 3 seconds instead of 10 or more.
- **Fewer freezes:** the original paused for a second or so when new effects
  appeared, every time you played. Now a new effect is prepared only once, so
  pauses are rare.

### Easier to install

No PC program to extract the game any more. Copy your disc image to the Vita and
the game does the rest.

### Made for the Vita

- Screen mode, 30 or 60 FPS and an FPS counter in the pause menu, instead of
  button combinations.
- On-screen button prompts show PS Vita buttons.
- Language selector for text and voices. It starts in your console's language.
- Better button layout for tiptoeing and showing the counters.
- Vibration on PS TV with a DualShock 3 or 4 (not tested yet).
- A LiveArea bubble with its own icon, background and startup image.
- *Crash Blast*, which needs a Game Boy Advance, is no longer shown in the menu.

| | |
|---|---|
| ![Main menu: language selector and FPS counter](docs/images/menu.jpg) | ![Pause > Options: screen mode, frame rate, FPS counter, language](docs/images/options.jpg) |

*The main menu with the language selector, and the new options in pause.*

## Install

### What you need

- A PS Vita or PS TV with **HENkaku / Ensō** and **VitaShell**.
- An image of **your own** USA disc (game ID `GCBE7D`) in `.iso`, `.gcm` or
  `.ciso` format.
- **2.5 GB** free on the memory card (1 GB once installed, if you then delete
  the disc image).

### Step 1: Prepare your Vita (only once)

1. In *Settings > HENkaku Settings*, turn on **Enable Unsafe Homebrew**.
2. Install [ShaRKBR33D](https://github.com/Rinnegatamante/ShaRKBR33D) and run it
   once. It adds a system file the game needs (`libshacccg.suprx`).

### Step 2: Get your disc image

Make an image of your own disc, for example with
[CleanRip](https://github.com/emukidid/cleanrip) on a Wii.

If your image is `.rvz`, `.wia` or `.gcz`, convert it first: in the Dolphin
emulator, right-click the game, choose *Convert File...* and pick **ISO**.

### Step 3: Copy two files to the Vita

Download `crashwoc.vpk` from [Releases](../../releases). Then open VitaShell,
press **SELECT** to connect to your PC (USB or FTP) and copy:

| File | Where to put it |
|---|---|
| Your disc image | `ux0:data/crashwoc/` (create the folder) |
| `crashwoc.vpk` | Anywhere, for example `ux0:` |

Put the image directly in that folder, not in a folder inside it.

### Step 4: Install the game

In VitaShell, select `crashwoc.vpk`, press **✕** and confirm. If it asks about
extended permissions, accept.

### Step 5: Start it

Open the game from the home screen.

- The first time, it copies and checks the game files. This takes about
  6 minutes. You can stop with **○** and it will continue next time.
- When it finishes, press **✕** to keep your disc image or **□** to delete it
  and free space.

That's it. Next time the game starts straight away.

### Updating

Install the new `crashwoc.vpk` over the old one. Your game files and saves are
kept, also if you come from the original port.

## Controls

| PS Vita | Action |
|---|---|
| Left stick / D-pad | Move |
| ✕ | Jump |
| □ | Spin |
| ○ | Crouch, slide, belly flop |
| △ | Tiptoe (with the sneak shoes) |
| L / R | Special moves (aim, sprint) |
| SELECT (hold) | Show the counters |
| START | Pause |

In menus, **✕** confirms and **□** goes back.

### Options

Press **START** and choose *Options*:

| Option | Choices |
|---|---|
| Screen | 4:3, stretched or widescreen |
| Frame rate | 60 FPS, or 30 FPS for a steadier picture |
| Show FPS | On or off |
| Language | English, French, German, Italian, Spanish, Dutch |
| Vibration | PS TV only |

## Help

| Problem | Solution |
|---|---|
| Black screen or crash at start | Run ShaRKBR33D (step 1) |
| "The game files are not on this console yet" | Put the disc image directly in `ux0:data/crashwoc/` and press ✕ |
| "This is another disc" | Only the USA disc works |
| "The disc image is compressed" | Convert it to ISO with Dolphin (step 2) |
| "The disc image is damaged or incomplete" | Copy it again, or make a new image |
| "This file is not a GameCube disc image" | Use the USA disc image (`.iso`, `.gcm` or `.ciso`) |
| "There is not enough free space on ux0:" | Free the amount shown and try again |
| "The files could not be written" | Check the free space on `ux0:` and try again |
| "This installation is incomplete" | Install `crashwoc.vpk` again |

### Known issues

- Not every level holds 60 FPS. If the speed changes too much, choose
  **Frame rate: 30 FPS** in pause > Options.
- Some crushing platforms in *Earth Crisis* may not appear.
- *Crash Blast* is not available.

### Report a problem

Open an [issue](../../issues) saying what happened and in which level, and
attach `ux0:data/crashwoc/crashwoc.log`. Please do not upload game files.

Your saves are in `ux0:data/crashwoc/save/`.

## Credits

- [sebaz07](https://github.com/sebaz07/crashwoc-vita), author of the original
  PS Vita port.
- The [Crash Bandicoot: The Wrath of Cortex
  decompilation](https://github.com/denzi-gh/crashwoc-decomp-gc) and its
  contributors.
- LiveArea art: the game's original artwork and fan art by VigorZzerotm.
- [vitaGL](https://github.com/Rinnegatamante/vitaGL) and
  [ShaRKBR33D](https://github.com/Rinnegatamante/ShaRKBR33D) by Rinnegatamante.
- [VitaSDK](https://vitasdk.org),
  [decomp-toolkit](https://github.com/encounter/decomp-toolkit) and the PS Vita
  homebrew community.

## For developers

[Building from source](docs/BUILDING.md) ·
[Developing](docs/DEVELOPING.md) · [Roadmap](ROADMAP.md)

## Legal

Unofficial fan project, not affiliated with or endorsed by Activision,
Traveller's Tales, Nintendo or Sony. *Crash Bandicoot* is a trademark of its
owners. No game files are included: you must own the game and use your own disc.
The port's own code (`port/`, `scripts/`, `docs/`) is under the MIT license (see
[LICENSE](LICENSE)); the decompilation is not part of this repository. The
LiveArea art and the screenshots are not covered by the MIT license: they
belong to their authors and to the game's owners.
