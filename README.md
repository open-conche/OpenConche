# OpenConche — a new engine for the Chocolatier games

[![Latest release](https://img.shields.io/github/v/release/open-conche/OpenConche)](https://github.com/open-conche/OpenConche/releases/latest)
[![Downloads](https://img.shields.io/github/downloads/open-conche/OpenConche/total)](https://github.com/open-conche/OpenConche/releases)
[![Platforms](https://img.shields.io/badge/platforms-Windows%20%7C%20macOS%20%7C%20Linux-blue)](https://github.com/open-conche/OpenConche/releases/latest)
[![License: MIT](https://img.shields.io/badge/license-MIT-green)](LICENSE)

A modern, open source, cross-platform engine for running Chocolatier,
Chocolatier 2: Secret Ingredients, Chocolatier: Decadence by Design, and the
spin-off The Great Chocolate Chase.

## Why?

Between 2007 and 2009, Big Splash Games released Chocolatier and Chocolatier 2:
Secret Ingredients (published by PlayFirst), and Chocolatier: Decadence by
Design. You can still buy Chocolatier: Decadence by Design on <a
href="https://store.steampowered.com/app/37210/Chocolatier_Decadence_by_Design/">Steam</a>.

However, the games are showing their age; on modern macOS you can't run them
anymore, and on Windows I had some issues with unsupported display drivers
and monitors, e.g. when using Steam streaming. When the game does run it
doesn't look the best, the game is rendered at 800x600 resolution and then
optionally scaled to fullscreen.

The Great Chocolate Chase: A Chocolatier Twist (PlayFirst, 2008) is a
shop-management spin-off built on the same engine SDK. I had never heard of it
until I came across it, and figured I might as well add support for it.

This project allows you to run all four games on modern platforms, and renders
natively at any resolution. The game art is only available for the 800x600
resolution so is still scaled up, but the text renders at your native size,
much improving the overall look.

OpenConche is just the new engine, you still need the original game assets in
order to play.

<p align="center">
  <img src="docs/screenshots/game-finder.png" width="49%" alt="The OpenConche game finder">
  <img src="docs/screenshots/choc3-reforged-title.png" width="49%" alt="Chocolatier 3: Decadence by Design Reforged running on OpenConche">
</p>

## What?

Two things live in this repository:

1. The engine: a new, from-scratch cross-platform engine in C++20 and SDL3,
   built to run the original games.
2. `docs/` — the reverse-engineering record: every engine decision is cited to
   the fact files in `docs/re/`, and the design docs in `docs/design/` record
   how and why each subsystem was read, reasoned and built. Honestly, don't
   bother reading them, it's just for the AI agents.

### What to expect

This is a hobby project, published as-is. It was built in a few weeks of
AI-driven development against the games' own binaries and scripts, with the
reverse-engineering record kept alongside the code so that the reasoning behind
every decision is checkable. It is released so that it exists somewhere public:

- **Do with it what you want.** Fork it, build on it, port it, strip it for parts. The engine code is MIT.
- **Do not expect updates.** There is no roadmap, no issue triage and no promise of replies.
- **Releases**: prebuilt Windows, Linux and macOS binaries can be found on the Releases page. That is all that is planned.

## Screenshots

<p align="center">
  <img src="docs/screenshots/choc1-title.png" width="49%" alt="Chocolatier">
  <img src="docs/screenshots/choc2-title.png" width="49%" alt="Chocolatier 2: Secret Ingredients">
</p>
<p align="center">
  <img src="docs/screenshots/choc1-company-name.png" width="49%" alt="Naming your company in Chocolatier">
  <img src="docs/screenshots/choc2-logo-editor.png" width="49%" alt="The Chocolatier 2 logo editor">
</p>
<p align="center">
  <img src="docs/screenshots/choc2-san-francisco.png" width="49%" alt="San Francisco in Chocolatier 2">
  <img src="docs/screenshots/choc2-factory.png" width="49%" alt="The Chocolatier 2 factory mini-game">
</p>
<p align="center">
  <img src="docs/screenshots/greatcc-title.png" width="49%" alt="The Great Chocolate Chase: A Chocolatier Twist, main menu">
  <img src="docs/screenshots/greatcc-shop.png" width="49%" alt="Serving customers in The Great Chocolate Chase">
</p>

The fonts render at the real window resolution, here at 2x, while the art stays 800x600:

<p align="center">
  <img src="docs/screenshots/choc2-new-york-2x.png" width="80%" alt="Chocolatier 2 at 1600x1200, with sharp text over the 800x600 art">
</p>

## Requirements

- Your own copies of the games. The engine finds the assets in your installs (Windows `assets/`, the Mac
  `Contents/Resources/assets/`, or one level down) or takes an explicit `--assets` path.

## Play

Download a build from the Releases page (or build it yourself: see
[BUILDING.md](BUILDING.md)) and launch the executable. Building from source is
also supported on FreeBSD, OpenBSD, NetBSD and DragonFly BSD.

Running `openconche` without `--assets` first shows the **game finder**: a
launcher screen rendered by the engine itself, where you can start any of the
games you've added. Click **Add game** and pick the game's install folder in the
OS folder dialog, and the engine does the rest. Added games are remembered in
the engine's own config, `OpenConche/games.cfg` under your user folder
(%APPDATA%, `~/.local/share`, `~/Library/Application Support`), and the last one
you played starts automatically next time. **In game, Ctrl+Shift+G** (or
clicking the OpenConche badge that shows up on launch for a short while) opens
the finder again to switch games.

On macOS the app is not signed with an Apple developer certificate, so after
downloading, macOS will say it is "damaged" or "cannot be opened". Clear the
quarantine flag once, in Terminal, from the folder you unzipped it to:

    xattr -dr com.apple.quarantine OpenConche.app

Then double-click `OpenConche.app`.

On Linux, the folder dialog needs the desktop portal or `zenity` (Ubuntu:
`sudo apt install zenity`).

**Enhancements.** Each game card in the launcher has an **Enhancements**
checkbox (on by default, remembered per game). With it ticked, the mouse wheel
(or trackpad) works where the original games only had arrow buttons: it scrolls
the ledger messages and inventory in Chocolatier 1 and 2, and the quest log in
Chocolatier 3 and Reforged, and over a quantity field or the buy/sell number pad
it adjusts the amount. In Chocolatier 1 the trade screen's OK button also
commits pending quantities, and in Chocolatier 2 the money counts up in small
quick steps instead of a few large ones. In all three Chocolatier games and Reforged,
item icons that also come in a larger version are drawn from it when the window is
scaled up or on a high-resolution display, so they look sharper. It also adds
the keyboard shortcuts below. Untick the box to get the original behaviour. The
game scripts themselves are untouched; the enhancements are small overlays the
engine loads on top. See [docs/design/enhancements.md](docs/design/enhancements.md).

**Keyboard shortcuts** (the three Chocolatier games and Reforged):

| Key | Does |
| --- | --- |
| **I** | Inventory |
| **R** | Recipe book |
| **Q** | Quest log (Messages in Chocolatier 1 and 2) |
| **M** | Switch between map and port |
| **F** | Factory Status (Chocolatier 1 and 2) |
| **Y** or **Enter** | Accept in a yes/no popup |
| **N** | Decline in a yes/no popup |
| **Escape** | Close the recipe book |

Pressing a key again closes the window it opened. To change a key, add a line
such as `key.inventory = B` to the launcher's `games.cfg`; the action names are
listed in [docs/design/keybinds.md](docs/design/keybinds.md).

Each game keeps its own players and saves, separate from the original game's.
Chocolatier 3 and Chocolatier 3 Reforged have different content, so a player
created in one won't appear in the other.

**Accented names.** Player names in all four games, company names in Chocolatier
1 and 2, and recipe names and descriptions in Chocolatier 3 accept Latin-1
accented letters, so you can play as "Zoë". Dead keys and input method
composition work, natively and in the web build. Where a game font has no glyph
for a letter, the plain letter is drawn instead.

<p align="center">
  <img src="docs/screenshots/accented-names.png" width="49%" alt="Accented player names in the player list of Chocolatier 3">
</p>

---

## Questions

- **Will it run other PlayFirst games?** It could, but I’m not going to add
  support myself. The Chocolatier games and The Great Chocolate Chase are the only targets, and nothing
  else is planned.

  The engine implements the parts of the Playground SDK used by those
  games, so it could provide a good starting point for porting another game built
  on the same SDK (e.g. Diner Dash 2 or Dream Chronicles). However, this doesn’t
  mean those games will work out of the box. You’d still need to implement the
  game-specific code, and potentially extend the engine with SDK functionality
  that those games don’t use. The per-game modules in `src/games/` are where that
  work would go (see `docs/design/engine-and-games.md`). You’ll have to fork the
  project and bring your own AI agent :)
- **What is a conche?**
  <i>a machine in which chocolate is worked in the preparation of fine grades</i>

---

## Credits, license and permissions

- *Chocolatier*, *Chocolatier 2: Secret Ingredients* and *Chocolatier 3:
  Decadence by Design* were created by **Big Splash Games** and published by
  **PlayFirst**. All original material belongs to its rights holders; this
  project doesn't distribute any of it.
- *The Great Chocolate Chase: A Chocolatier Twist* was developed by
  **Zemnott, Inc.** and published by **PlayFirst**, with special thanks to Big
  Splash Games in its credits.
- The engine's own code is released under the **MIT license** (`LICENSE`). The
  two third-party files, `stb_image.h` and `stb_vorbis.c`, are public domain.
- [Chocolatier: Decadence by Design
  Reforged](https://github.com/GameBoy2936/Chocolatier-Decadence-Reforged) is
  Michael Lane's work and a great effort adding new life to the game!

---

*This is a fan project. It is not affiliated with, or endorsed by, PlayFirst or Big Splash Games.*
