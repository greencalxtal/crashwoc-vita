# Updating the game from GitHub Releases

**Status:** implemented (2026-12-07); tested on the PC, waiting for the test on
a real console. At start, if the console is online, the game offers a newer
release, downloads it, verifies it and installs it through a tiny helper
bubble. The update is never forced and never installed without the player
choosing it.

## What the player sees

- Offline, in airplane mode, or with `CWOC_UPDATE=0`: nothing happens.
- A newer release: one screen with the installed and the new version.

  ```
  X: update now     O: not now     SELECT: skip this version
  ```

  "Not now" asks again next start. "Skip" remembers that release in
  `ux0:data/crashwoc/update-skip.txt`, so it is not offered again (a newer
  release is). The download can be cancelled with O.
- After "update now": download, checksum, unpack, install the updater bubble,
  close the game; the bubble installs the new VPK and opens the game again.
  Saves (`ux0:data/crashwoc/save`) and game files (`ux0:data/crashwoc/files`)
  are not touched.

Everything is shown on the same native screen the first-run extractor uses
(`port_ui.c`), before vitaGL, so the game's rendering is never involved.

## How it works

```
port_main.c
  port_extract_vita()          first start: game files
  port_splash_show()           boot image, while the check runs
  port_update_start()          port_update.c
    finish_previous_update()   remove the old updater bubble, clean the staging
    no CWOC_UPDATE / offline?  return, the game starts
    GET /releases.atom         newest tag (prereleases included)
    version > CWOC_VERSION?    otherwise return
    prompt → download crashwoc.vpk + SHA256SUMS.txt → SHA-256 → unpack ZIP
    check sce_sys/param.sfo TITLE_ID == CRWC00001
    build a fake sce_sys/package/head.bin, install the updater bubble
    launch psgm:play?titleid=CRWCUPD01 and exit
  port_splash_resume()         if the player said no, the splash comes back
  port_platform_init()         the game

updater (port/updater/main.c, title CRWCUPD01)
  inject the package at ux0:data/cwoc_pkg with scePromoterUtilityPromotePkg
  launch psgm:play?titleid=CRWC00001 and exit
```

The helper exists because a running title cannot reliably promote a package
over itself. It is the same design PSVitaAlive uses, and the promoter
sequence is the one VitaShell and Azahar use. The helper's bubble is deleted
by the game on its next start (`scePromoterUtilityDeletePkg`).

## Files

| File | What it does |
|---|---|
| `port/src/port_update.c` | the check, download, checksum, ZIP extraction, staging and handoff |
| `port/src/port_update_logic.c` | pure helpers: version numbers, release feed, SHA256SUMS (tested on the PC) |
| `port/src/port_promote.c` | `ScePromoterUtil`: promote a directory, delete a bubble |
| `port/src/port_head.c` | fake `head.bin` for the bubble (HMAC layout from PSVitaAlive, MIT) |
| `port/src/port_ui.c` | the native screen, moved out of `port_extract_ui.c` and shared with the updater |
| `port/updater/main.c` | the little updater app (promote + relaunch) |
| `port/data/cacert.pem` | Root certificates for HTTPS (see `port/data/README.md`) |
| `scripts/test_update.py` | PC test of the version/feed/checksum helpers |

`CWOC_VERSION` is compared with the release tag, so it has to match the tag:
`v0.3.1-beta` ↔ `-DCWOC_VERSION=0.3.1-beta`. Bump it together with
`VITA_VERSION` (`00.31`) when releasing. `CWOC_REPO` selects the repository
(`greencalxtal/crashwoc-vita`).

## Size

Measured on the release build (`CWOC_LTO=ON`):

| | before | after |
|---|---|---|
| VPK | 2,731,796 B | 4,462,068 B |
| `eboot.bin` | 2,246,583 B | 3,978,011 B |
| updater `eboot.bin` | — | 56,660 B |
| `cacert.pem` | — | 7,882 B |

Most of the growth is libcurl + OpenSSL (self-contained TLS 1.2/1.3); the
console's own `SceSsl` stops below TLS 1.2 and GitHub requires it. The ZIP
reader is ~200 lines over zlib instead of the SDK's minizip, which would drag
bzip2, lzma and ppmd into the eboot.

## Release process

The updater reads GitHub directly; no file server is involved:

1. Tag `v<CWOC_VERSION>` (e.g. `v0.3.2-beta`) and upload `crashwoc.vpk` and
   `SHA256SUMS.txt`. Pre-releases work: the game reads the Atom feed, not
   `releases/latest` (which answers 404 while every release is a pre-release).
2. Keep the asset name `crashwoc.vpk`: the URL is
   `…/releases/download/<tag>/crashwoc.vpk`.
3. Bump `CWOC_VERSION` and `VITA_VERSION` in `port/CMakeLists.txt`.
4. `SHA256SUMS.txt` must list `crashwoc.vpk`; the game refuses a download
   without a matching checksum.

The release history contains no machine-readable version other than the tag,
which is why the tag is the only source of truth. If a tag does not contain a
dotted number, that release is ignored.

## Security

- HTTPS with certificate and hostname verification against the embedded CA
  bundle (no `SceSsl`, no iTLS-Enso/tls_fixer needed).
- SHA-256 of the VPK checked against the release's `SHA256SUMS.txt`.
- ZIP CRC checked while unpacking; `TITLE_ID` must be `CRWC00001`.
- No downgrade: only a strictly newer tag is offered.
- Nothing is installed automatically: the player chooses, and the VPK is kept
  at `ux0:data/crashwoc/update/crashwoc.vpk` if anything fails, so it can be
  installed with VitaShell.

The trust anchor is the CA bundle shipped in the VPK; refresh it when roots
change (`port/data/README.md`). A wrong console clock makes certificate
validation fail; the check then fails silently and the game starts.

## On-console test plan

Build a test VPK whose version is older than the published release, so the
real release is offered:

```sh
cmake -S port -B build-vita-test -G Ninja -DPORT_VITA=ON \
  -DCWOC_DOL=…/decomp/orig/GCBE7D/sys/main.dol \
  -DCWOC_ASM_DIR=…/decomp/build/GCBE7D/asm \
  -DCWOC_LIVEAREA_DIR=livearea -DCWOC_VERSION=0.2.0-beta
ninja -C build-vita-test
# install build-vita-test/crashwoc.vpk with VitaShell (over the current one)
```

Then, in `ux0:data/crashwoc/crashwoc.log`, the `update:` lines should show the
local and the newest tag; `updater.log` and `update/result.txt` are written by
the helper. Cases to cover:

- [ ] offline: starts normally, no screen, `update: no internet connection`
- [ ] airplane mode: same
- [ ] `CWOC_UPDATE=0` in `env.txt`: same
- [ ] update offered, "O: not now": game starts, same prompt next start
- [ ] update offered, SELECT: no prompt for that release next start
- [ ] update offered, X: download bar, checksum, unpack, bubble installed,
      game closes, updater shows, game reopens on the new VPK
- [ ] the updater bubble is gone on the next start
- [ ] after updating: saves and the extracted game files still there
- [ ] cancel the download (O): no partial file, game starts
- [ ] no space on `ux0:`: message, nothing installed
- [ ] put a wrong SHA-256 in `SHA256SUMS.txt` (test release): refused
- [ ] airplane mode during the download: message, game starts

## Developer switches

- `CWOC_UPDATE=0` (in `ux0:data/crashwoc/env.txt` or the PC environment):
  no check at all.
- `ux0:data/crashwoc/update-skip.txt`: the release tag the player skipped;
  delete it to be offered again.
- `ux0:data/crashwoc/update/`: downloaded VPK, unpacked package, helper log
  and result; safe to delete when no update is in progress.

## Open questions

- How long does the TLS handshake take on a stock 444 MHz Vita? The splash
  covers it; the HTTP timeout is 10 s.
- Does every VitaShell version leave `sce_sys/package/head.bin` in the
  installed app? The updater needs it to build the bubble's header, as Azahar
  does. If it is missing, the update is refused after the download and the
  VPK is kept for a manual install.
- The promoter's behaviour across firmware/plugins is empirical; see the log
  lines in `ux0:data/crashwoc/updater.log`.
- A pause-menu "check for updates" entry (the port already hooks that menu)
  may follow later.
