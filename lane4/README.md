# Doom and GZDoom for alvidaa's Lane 4 launcher

Packages of the ready-built [Doom](../doom/README.md) and [GZDoom](../gzdoom/README.md) for
[alvidaa](https://github.com/carteakey/alvidaa)'s Lane 4 (its own native launcher), in the `app.json`
format that launcher starts. If your TV uses the installer and Home tiles of this project, you don't need these.

**Status: run on one TV, the 100U7SAU,** in trials of alvidaa v4.0 (2026-12-19) and v4.1 (2026-12-29). On v4.0 both
were installed, started, saved a game, and closed with Home pressed twice. On v4.1 both started and closed the same
way, and GZDoom saved a game and loaded it again. Loading a saved game in Doom has not been confirmed.

**Use alvidaa v4.1 or later.** It fixes two problems in v4.0: installing from Windows left the game program without
permission to run, so the app closed at once with "Permission denied" in its log; and leaving any app ended the
launcher if the TV's current input was HDMI4.

## Building

```sh
python lane4/build.py
```

writes `lane4/dist/vidaa-doom-<version>.tar.gz` and `vidaa-gzdoom-<version>.tar.gz` and prints their
SHA-256. The same files always give the same checksum.

## Installing

Download the package from this project's [releases](https://github.com/rtype-cpu/vidaa-retro/releases), then, in
a copy of alvidaa (v4.1 or later), with its launcher already on the TV:

```sh
python backends/directfb-launcher/tv-runner/install-standalone.py install-app vidaa-doom-0.1.6.tar.gz --host <tv> --port <port> --key <key> --execute
```

Without `--execute` it changes nothing on the TV.

Both are also in alvidaa's Homebrew catalog, as `vidaa-doom` and `vidaa-gzdoom`. That way needs no download first:
alvidaa fetches the package from our releases and checks it. We have installed and removed GZDoom that way on the TV; Doom's entry has not been tried on one.

```sh
python tools/homebrew/homebrew.py install vidaa-doom --host <tv> --port <port> --key <key> --execute
```

## Your game file

**No game is included, and neither program starts without one.** Copy yours (`DOOM.WAD`, `DOOM2.WAD` ..., or
the free [Freedoom](https://freedoom.github.io/)) to the TV:

| Put it in | Used by |
|---|---|
| `/APPS/alvidaa/app-data/doom/` | both |
| `/APPS/alvidaa/app-data/gzdoom/` | GZDoom only, and before the one above |
| `/APPS/doom/doom.wad` | both, if neither folder has one (where this project's own installer puts it) |

With several in a folder, `doom.wad` is used first, then the first by name. If there is none, the app closes
at once and its log says where to put it.

## Saves and settings

Kept in the app's folder under `/APPS/alvidaa/app-data/`, and left there when the app is updated or removed
(unless you ask for `--purge-data`). Doom's saved games are in `run/save/`. Doom's picture size and drawing
threads are lines 2 and 3 of a `game.txt` you can add there, as in [Doom's settings](../doom/README.md#settings).

## Leaving

- **Doom** is played with a game controller; the TV's remote is left to the TV. Select + Start quits, and so
  does pressing Home twice.
- **GZDoom** works with the remote and a controller. Quit from its menu, with Select + Start, by pressing Home
  twice, or by pressing Back five times within 3 seconds.
