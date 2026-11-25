# FFX / FFX-2 HD Save Manager — Releases

A homebrew save manager for **Final Fantasy X HD Remaster** and **Final Fantasy X-2 HD Remaster**
on a modded Nintendo Switch (custom firmware). It runs straight on the console, with no PC or web tool needed.

This repository only hosts the downloads. Grab the latest `ffxsm.nro` from the
[Releases](../../releases) page, or let [sphaira](https://github.com/ITotalJustice/sphaira)
keep it up to date for you (see below).

> **Unofficial fan project.** Not affiliated with or endorsed by Square Enix or Nintendo.
> Always keep your own backups. Use at your own risk.

## What it is for

The long-term goal is a single app that understands the saves of both games and lets you
inspect and tweak them directly on the Switch, safely:

- It never overwrites an existing save. Edits are written as a **new slot**.
- It always makes a verified backup first.
- One app covers both FFX and FFX-2.

## Features

Currently **read-only**:

- [x] Pick a Switch user and open that user's FFX / FFX-2 save data
- [x] Detect each save file and tell the two games apart
- [x] Check each save's integrity (checksum)
- [x] Choose which save to work on (the game is recognised from the file name)
- [x] Save info: game, slot, Gil and play time
- [x] Export a full backup to the SD card, verified byte for byte

## Roadmap

1. **More save info** — more details beyond Gil and play time.
2. **Gil and item editing** — for both games. The edited save is written as a new slot
   for you to import with JKSV; direct import comes later, once it has been proven safe.
3. **Better interface** — a proper Switch-style UI with controller navigation and a backup manager.
4. **Full editing** — characters, abilities, equipment, story progress and more, matching
   what the best community save editors offer today.

## Install

**With sphaira (recommended)** — get automatic updates:

1. Download [`ffxsm.json`](ffxsm.json) and copy it to `sdmc:/config/sphaira/github/ffxsm.json`
   on your SD card.
2. Open sphaira, go to the GitHub menu and select **FFX Save Manager**.
3. Pick the latest release. The app installs to `/switch/ffxsm/ffxsm.nro`.

**Manually:** download `ffxsm.nro` from the latest release and copy it to
`sdmc:/switch/ffxsm/`. Launch it from the homebrew menu.

## Using it

1. Close the game completely, then launch **FFX Save Manager** from the homebrew menu.
2. Select your user.
3. The app lists your save files and whether each one checks out. Move with **Up/Down**
   and press **A** to select the save to work on. Its Gil, play time and details appear below.
4. Press **-** to back up all saves. The backup is saved on the SD card under
   `switch/ffxsm/backups/`.
5. Press **B** to go back to the user list.

## License

GPL-3.0. See [LICENSE](LICENSE).
