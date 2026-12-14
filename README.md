# FFX / FFX-2 HD Save Manager — Releases

A homebrew save manager for **Final Fantasy X HD Remaster** and **Final Fantasy X-2 HD Remaster**
on a modded Nintendo Switch (custom firmware). It runs straight on the console, with no PC or web tool needed.

This repository hosts the downloads ([Releases](../../releases)) and the source code (see "Build from source" below). The easiest way to get and update it is **[FFSM Hub](https://github.com/yurigm1/ffsm-hub-releases)**,
one app that installs and updates every FFSM save manager. You can also get the latest `ffxsm.nro` from the
[Releases](../../releases) page, or let [sphaira](https://github.com/ITotalJustice/sphaira) download it (see below).

> **Unofficial fan project.** Not affiliated with or endorsed by Square Enix or Nintendo.
> Always keep your own backups. Use at your own risk.

## What it is for

One app that understands the saves of both games and lets you inspect and tweak them directly on
the Switch, safely:

- Every write to the game is preceded by a **verified backup zip of all saves** (JKSV-compatible).
- The new data is verified before it is committed, and again after; any failure leaves the game untouched.
- Everything is documented in **Mod history**, and most changes can be undone from there.
- One app covers both FFX and FFX-2.

## Features

- [x] Pick a Switch user and open that user's FFX / FFX-2 saves; slots grouped and sorted
- [x] Save info: game, slot, Gil, play time; checksum check
- [x] Edit **Gil** (FFX limit 9.999.999) and **item quantities** (A types a value, L/R +-1, ZL/ZR +-10)
- [x] **Save mode**: `safe` (zip for JKSV, default), `override` (replace the slot in the game) or `append`
      (add as the next free slot). Selectable in the app; stored in `config.json`
- [x] **Delete** a slot from the game (with backup and confirmation)
- [x] **Back up all saves** to `switch/ffsm/ffxsm/backups/<title id>/<user>/`
- [x] **Restore** tab: restore a whole backup zip or one file; warns before overwriting a different
      file and can restore it **as a new slot** instead
- [x] **Mod history**: a record of every change (also failed ones), each with **RESTORE THIS** to undo it
- [x] Optional **Diagnostics**: send a report to the maintainer's relay service, or save it to the SD card (see
      "Diagnostics and privacy")

## Roadmap

1. **More editing** — item type per slot, characters, equipment, abilities, key items and more.
2. **Story / progress data** — what the best community save editors offer today.

## Install

**With FFSM Hub (recommended):** install [FFSM Hub](https://github.com/yurigm1/ffsm-hub-releases) once, open it and pick
**FFX Save Manager** to install or update it (stable and test builds, with checks before anything is written).

**Alternative, with sphaira's GitHub downloads:**

1. Download [`ffxsm.json`](ffxsm.json) and copy it to `sdmc:/config/sphaira/github/ffxsm.json` on your SD card.
2. Open sphaira, go to the GitHub menu and select **FFX Save Manager**, then the latest release.
3. The app installs to `/switch/ffsm/ffxsm.nro`.

**Manually:** download `ffxsm.nro` from the latest release and copy it to `sdmc:/switch/ffsm/`. Launch it from the homebrew menu.

**Test builds** (not stable): [`ffxsm-dev.json`](ffxsm-dev.json) installs the rolling dev build to `/switch/ffsm/`,
[`ffxsm-diag.json`](ffxsm-diag.json) the diagnostic binaries to `/switch/ffsm/` (alternatives to the hub's test channels).
All channels share the data folder `sdmc:/switch/ffsm/ffxsm/` (config, backups, history, logs).

## Using it

1. Close the game completely, then launch **FFX Save Manager** from the homebrew menu
  .
2. **Saves** tab: pick the user, then a save. Edit Gil and items, then use the write row. Depending on
   the save mode it writes a zip (safe), replaces the slot (override) or adds a new one (append).
3. **Mod history**: open a record to see what changed; the top entry undoes it when possible.
4. **Restore**: choose a backup zip, then restore everything or a single file.
5. Optional: copy `config.example.json` to `sdmc:/switch/ffsm/ffxsm/config.json` for the save mode (the developer
   diagnostics flow also needs it). The file is never needed.

> Direct writes (override / append / delete / restore) change the real save data. They follow
> backup -> verify -> commit -> verify, but keep your own JKSV backup too.

## Diagnostics and privacy

The **Diagnostics** tab is always available. "Send diagnostics" uploads one zip to the maintainer's relay service. It
contains: the app version, the firmware version, Atmosphere crash and fatal reports of the **last 24 hours** (those
folders can also hold reports of other homebrew), the app log, and which supported games are installed (with their
update and save status). **Screenshots and save files are opt-in** (two toggles, off by default), and the e-mail address
is **optional**. Nothing else is read. The relay keeps a report for 60 days; only the developer can read it. If the
upload fails, the app saves the same zip to the SD card and shows the path, so you can attach it to an issue instead.
The app never shows the private issue URL.


## About the source

**FFX Save Manager** is a homebrew save manager for **Final Fantasy X HD Remaster** and **Final Fantasy X-2 HD Remaster**
on a modded Nintendo Switch (custom firmware). This is an **unofficial fan project**: not affiliated with or endorsed by
Square Enix or Nintendo, not for profit.

This repository holds the source and the downloads. The private workspace of the maintainer (research notes, the owner's
saves and the data tables below) is not part of it.

## Build from source

The app is built with the devkitPro Docker image (no host install needed):

```
scripts/ui-build.sh switch 1.2.0     # the NRO, with the devkitpro/devkita64 image
scripts/ui-build.sh pc               # a PC preview (GLFW + OpenGL), needs scripts/pc-image.sh once
```

`scripts/ui-build.sh` and the other scripts read the project identity from `project.conf`. Host tests (native g++):
`make -f Makefile.host test`.

**What is not included.** The FFX-2 item names, story flags and collections/abilities rows, and the Last Mission item
descriptions, are private inputs (`game/generated/item_names_ffx2.inc`, `ffx2_collect.inc`, `ffx2_story.inc`,
`lastmission_desc.inc`). They were researched from community save editors that the maintainer may not redistribute, or
transcribed from the game. The code includes them only when they are present: without them the app builds and runs, FFX-2
items show as `Item 0x....`, the story screen has no flags and the Last Mission descriptions are empty. The maintainer
regenerates them from the game's own data (docs in the private repo); a builder can supply their own tables with the same
file names. Because this checkout has no owner save fixtures, `make -f Makefile.host test` builds and runs only the
framework tests (`game/lite.mk` sets `LITE=1`); add your own JKSV export under `tests/fixtures/saves/` to run the game
tests too.

## License

The code in this repository is licensed under the **MIT License**, see [LICENSE](LICENSE). Third-party components keep
their own licenses, see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Acknowledgements

- [RyudoSynbios/game-tools-collection](https://github.com/RyudoSynbios/game-tools-collection) (MIT, Copyright (c)
  RyudoSynbios): the FFX item names, key items, equipment, abilities, events, Blitzball and Sphere Grid tables and
  several offsets.
- The community save editors used to cross-check the FFX-2 layout. Their data tables are not included.
