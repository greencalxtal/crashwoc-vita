# LiveArea art

Final art for the Vita bubble. `scripts/build_vita.sh` packs this folder into
the VPK by default (or pass `-DCWOC_LIVEAREA_DIR=livearea` to CMake):

| File | Size | Use |
|---|---|---|
| `icon0.png` | 128×128 | Bubble icon |
| `pic0.png` | 960×544 | Picture shown while the game starts |
| `bg.png` | 840×500 | LiveArea background |
| `startup.png` | 280×158 | LiveArea startup image |
| `template.xml` | — | LiveArea layout |

All the PNGs are 8-bit palette images. An optional `splash.rgba` (raw 960×544
RGBA) is shown by `port_splash.c` before vitaGL starts.

The working files (`art_options/`, `icon_variants/`, the source images) are
not committed; `.gitignore` keeps them out.

The art uses the game's original artwork and fan art by VigorZzerotm. It is
not covered by the MIT license that covers the port's code.
