# vidaa-retro

**Retro games running natively on a rooted Hisense VIDAA TV.** Emulators for NES, Super Nintendo,
PlayStation, Dreamcast and Naomi, plus Doom in two forms, as programs that run directly on the TV (not in
its browser): drawn with the TV's own GPU, in 4K where it can keep up, with sound, a game controller,
saves, game lists and Home-screen tiles. Built and tested on one TV only:

- **TV:** Hisense 100U7 series (model 100U7SAU), firmware V02.09.50U.Q0311
- **Chip:** MediaTek (reports as MT5896; packages are labelled mtk9655), 4 x Cortex-A73 at 1.8 GHz, Mali-G57,
  2.5 GB RAM; 32-bit ARM programs (glibc 2.31) on a 64-bit kernel
- **Controller:** 8BitDo M30 (2.4 GHz receiver). Other pads can be taught with the controller setup
  program, which has only been tried with the M30. The TV's remote works in the menus of some programs
- **Home screen:** alvidaa's own Home in place of the stock one (Lane 3), for everything here; and alvidaa's
  native launcher (Lane 4), for Doom and GZDoom. The stock Home is untested

| The installer's check, on the TV | Scores next to the test TV |
|---|---|
| ![What the TV has: one line per thing the programs need](tvcheck/pictures/first-screen.png) | ![Benchmark results and which systems should run](tvcheck/pictures/results.png) |

Both pictures are the project's own benchmark, saved from the test TV. It runs before anything is
installed and says whether your TV can run the programs.

![GZDoom on the test TV, playing Freedoom](gzdoom/pictures/freedoom.png)

GZDoom on the test TV, saved by the game's own screenshot command. The game shown is
[Freedoom](https://freedoom.github.io/) (Phase 1, the first map), a free game whose files may be
shared; © the contributors to the Freedoom project, BSD licence. No game is included here: see
[GAMES.md](GAMES.md).

## Highlights

- **True 4K.** Apps on this TV normally get a 1920x1080 picture that the TV stretches. These programs
  switch the TV's graphics layer to 3840x2160 and draw into it with the GPU, one layer pixel per panel
  pixel. [How that works](video/README.md).
- **Pixel-perfect integer scaling.** With 2160 real lines to work with, a 240-line game gets exactly 9
  screen lines to every game line, and a whole number of screen pixels across (11 for the NES). Every
  game pixel is the same size, with no uneven rows, shimmer or blur. This is how the NES, Super
  Nintendo and PlayStation are shown, and it is what makes their scanline and CRT filters line up.
- **Native, not in the browser.** Each emulator is compiled for the TV and started directly, with the
  TV's own GPU, sound and USB controller. Versions tried in the TV's browser first were far slower.
- **Six systems that feel alike.** The same controller shortcuts everywhere, and game lists, saves
  and scanline and CRT filters on the consoles.
- **Starts from the Home screen.** Each system has a tile, and the controller chooses it.
- **An installer that looks before it touches.** It checks the TV, benchmarks it if you like, asks
  before each change, keeps what it replaces, and can take everything off again.
- **Not tied to one controller.** The layouts are made for a six-button pad, and a setup program
  teaches the games another one (so far tried only with the pad it was made for).

## Quick start

1. **Have a rooted TV.** Your Hisense VIDAA TV must already be rooted with root SSH working. This
   project does not do that: see [alvidaa](https://github.com/carteakey/alvidaa), and "Before you
   start" below.
2. **Get it onto a PC with Python 3.** The installer zip on the latest release is the smallest
   download and has everything needed to install; unpack it. Or take the whole repository (Code,
   Download ZIP, or clone it).
3. **Install it**, one of two ways (on alvidaa's Lane 4 launcher, use [its own packages](#on-alvidaas-lane-4-launcher) instead):

   **Option 1: run the installer yourself.** On Windows, double-click `install.bat`. Anywhere:
   ```sh
   python installer/install.py
   ```
   It asks for the TV's address and your SSH key, checks whether the TV can run the programs, and then
   asks what you want: which systems, whether to copy your games, whether to add Home-screen tiles.
   It changes nothing before asking, and `--uninstall` takes it all off again.

   **Option 2: have an AI assistant do it with you.** If you use an AI coding assistant that can run
   commands on your PC (Claude Code and the like), open it in the unpacked folder and tell it:
   ```text
   Read installer/AI-INSTALL.md and follow it to install vidaa-retro on my TV.
   ```
   [installer/AI-INSTALL.md](installer/AI-INSTALL.md) is the prompt: it tells the assistant what to ask
   you, which steps to take and what it must never do. It uses the same installer, asks before every
   change, and is the better route if your TV differs from the test TV. More:
   [installing with an AI assistant](installer/README.md#installing-with-an-ai-assistant).
4. **Play.** Start a system from its Home tile: on the controller, A chooses and B goes back. In a
   game, Select + Start leaves.

Not sure about your TV? `python installer/install.py --check-only` only looks. If something goes wrong:
[TROUBLESHOOTING.md](TROUBLESHOOTING.md).

**Sister projects:** [sdl2-vidaa](https://github.com/rtype-cpu/sdl2-vidaa), SDL2 for the same TV. It
began here as the layer under GZDoom and is kept separately so that other SDL2 programs can use it.
And [vidaa-hdhr](https://github.com/rtype-cpu/vidaa-hdhr), live TV from an HDHomeRun on the same TV,
started from a Home tile through the launcher service here.

**No games, BIOS files or keys are included.** You supply your own; see [GAMES.md](GAMES.md).

**Written largely by an AI assistant**, directed and tested by the TV's owner: see
[How this was made](#how-this-was-made-ai-use).

> **Use at your own risk.** This needs a TV you have already rooted and can reach over SSH, which is
> outside what the maker supports. Everything here was worked out by experiment on a single TV. Other
> models and firmware versions may behave differently, and some mistakes freeze the picture until the TV
> is restarted (the ones found so far are listed in `NATIVE-APP-GUIDE.md` and `video/README.md`).

## Before you start

**You need a Hisense VIDAA TV that is already rooted, with root SSH working.** This project does not
root a TV, does not explain how, and cannot help with it. That is the work of
[alvidaa](https://github.com/carteakey/alvidaa): start there, and come back when you can log in to
your TV as root.

alvidaa describes four ways of setting a TV up, which it calls lanes. Which one you are on decides
what you can use here:

| alvidaa lane | Root on the TV? | What works from this project |
|---|---|---|
| 1. External bridge (a server on another machine) | No | **Nothing.** These are programs that run on the TV as root |
| 2. On-TV bridge | Yes | **Untested.** The programs should install and start over SSH. The stock Home screen is still running underneath, and it may flicker over the games or show through them. Home-screen tiles are probably not available: the installer checks, and leaves them out if the TV lacks what the launcher needs |
| 3. Native Home (alvidaa's own Home in place of the stock one) | Yes | **This is what everything was built and tested on**: the programs, the installer and the Home-screen tiles |
| 4. Native launcher (alvidaa's own program in place of the whole Home screen) | Yes | **Doom and GZDoom only, as separate packages** in [lane4/](lane4/README.md), tried on the test TV. The other systems have no package for it yet |

**Lanes 3 and 4 are both supported**, with the same programs for both. Which to use depends on the Home screen
your TV shows:

| | Lane 3 | Lane 4 |
|---|---|---|
| Systems | All of them | Doom and GZDoom |
| Installed with | This project's installer | alvidaa's own app installer, from the packages on the release page |
| Started from | Home-screen tiles | The launcher's apps list |
| Kept in | `/APPS/<system>/` | `/APPS/alvidaa/apps/` (programs) and `/APPS/alvidaa/app-data/` (games, saves, settings) |
| Closing a game | Select + Start | Select + Start, or Home twice |

One TV can hold both, and the Lane 4 packages find a `doom.wad` that the installer put in `/APPS/doom/`. Saved
games and settings are separate, though. Lane 4 also lists your Home-screen tiles, so a game installed both ways
appears there twice; starting this project's tiles from Lane 4 is untested.

Then check your TV before installing anything: `tvcheck/` has a script that only reads, and it says
whether the TV is the right kind at all. The installer runs it for you and tells you which Home screen
it found.

The test TV's root set-up may also differ in detail from what alvidaa's notes describe today (its SSH
is on port 8009, where the notes use 2222), so expect to adapt, and treat anything that does not match
as a reason to stop and look.

Full details of the test TV, what the programs depend on, how to check another TV, and what is needed
to build: **[REQUIREMENTS.md](REQUIREMENTS.md)**.

## Installing

**Will it run on my TV?** The installer finds out before it changes anything, with the two small tools
in [tvcheck/](tvcheck/README.md): a script that only reads, and an on-screen benchmark that scores the
TV next to the test one. Which TVs it has run on so far, and how to add yours to the list:
[COMPATIBILITY.md](COMPATIBILITY.md).

**Install from a PC** with [installer/install.py](installer/README.md), or `install.bat` on Windows.
It asks for the TV's address and your key, runs those checks, lets you choose which systems to install,
copies them over SSH keeping anything it replaces, can copy your own games to the right places, can
add Home-screen tiles, and can take it all off again. It works with an OpenSSH key or a PuTTY one.

```sh
python installer/install.py
```

### On alvidaa's Lane 4 launcher

Doom and GZDoom come as two packages on the [release page](https://github.com/rtype-cpu/vidaa-retro/releases),
`vidaa-doom-<version>.tar.gz` and `vidaa-gzdoom-<version>.tar.gz`, which alvidaa's own app installer puts on the
TV. They are in its Homebrew catalog too. Use alvidaa v4.1 or later. The steps, and where your game file goes, are in
[lane4/README.md](lane4/README.md).

### More about installing

- What installing means for your TV, in plain terms: [SECURITY.md](SECURITY.md).
- When something goes wrong: [TROUBLESHOOTING.md](TROUBLESHOOTING.md).
- With an AI assistant doing it alongside you, useful when your TV differs from the test TV:
  [installer/README.md](installer/README.md#installing-with-an-ai-assistant) says how, and
  [installer/AI-INSTALL.md](installer/AI-INSTALL.md) is the instruction file the assistant reads.

## What is here

| System | Emulator | Result on the test TV | Folder |
|---|---|---|---|
| NES | Nestopia | 60 frames a second in 4K; game list, saves, save states, cable looks, palettes, CRT filters | [nes-native/](nes-native/README.md) |
| Super Nintendo | Snes9x | 60 a second in 4K; game list, saves, save states, CRT filters | [snes-native/](snes-native/README.md) |
| PlayStation | PCSX-ReARMed | Full speed in 4K; game list, memory cards, CRT filters | [psx/native/](psx/native/README.md) |
| Doom | PrBoom | 60 a second, drawn by the processor at up to 2132x1000 widescreen | [doom/](doom/README.md) |
| Doom (GPU) | GZDoom 4.14.2 | 60 frames a second on the 4K layer, with the scene drawn at 2560x1440; about 77 with Vertical Sync off | [gzdoom/](gzdoom/README.md) |
| Dreamcast and Naomi arcade | Flycast | One game list for discs and arcade sets; Marvel vs. Capcom 2 at 55 to 60 frames a second in 4K, disc and arcade versions alike | [dreamcast/](dreamcast/README.md) |

All but GZDoom share one host program, `native-host/host.c`: it owns the screen (a DirectFB layer
switched to 3840x2160, drawn through EGL by the Mali GPU), ALSA sound, the controller, the filters and
the game list. GZDoom instead sits on SDL2, built with the screen and sound drivers from
[sdl2-vidaa](https://github.com/rtype-cpu/sdl2-vidaa); that repository, not this one, is the place to
start for bringing another SDL2 program to the TV.

Alongside the systems: a compatibility check and on-screen benchmark (`tvcheck/`), a controller setup
program for pads other than the M30 (`padsetup/`), and the service behind the Home-screen tiles
(`vidaa-app-launcher/`), which also lets the controller's A and B choose and go back on the Home screen.

Earlier experiments that run inside the TV's browser are in `nes/`, `snes/`, `neogeo/` and `psx/` (the
non-`native` part). They are much slower and are kept for reference.

## Finding your way around

There is a lot in this repository, because it holds the source and the technical notes as well as the
programs.

**To use it, you need only these:**

| | |
|---|---|
| `install.bat`, [installer/](installer/README.md) | The installer |
| [GAMES.md](GAMES.md) | Which files of your own each system needs, and where they go |
| [CONTROLLERS.md](CONTROLLERS.md) | Button layouts and shortcuts |
| [padsetup/](padsetup/README.md) | Controller setup, for any pad other than the 8BitDo M30 |
| [TROUBLESHOOTING.md](TROUBLESHOOTING.md) | When something goes wrong |
| `prebuilt/` | The ready-built programs the installer copies ([what they are](prebuilt/README.md)) |
| [tvcheck/](tvcheck/README.md) | The compatibility check and the benchmark |

**To understand it, or bring it to another TV:**

| | |
|---|---|
| [NATIVE-APP-GUIDE.md](NATIVE-APP-GUIDE.md) | How a program gets the screen, sound and controller on this TV, and what never to do |
| [REQUIREMENTS.md](REQUIREMENTS.md), [COMPATIBILITY.md](COMPATIBILITY.md) | What the programs depend on; which TVs have been tried |
| `native-host/` | The program every emulator here is built around |
| `nes-native/`, `snes-native/`, `psx/native/`, `doom/`, `gzdoom/`, `dreamcast/` | Each system: a `README.md` for using it and a `TECH.md` on how it is built and how it performs |
| [video/](video/README.md), [gpu/](gpu/README.md) | The 4K graphics layer and the GPU: how a program uses them, and what must never be done |
| [lane4/](lane4/README.md) | Doom and GZDoom packed for alvidaa's Lane 4 launcher, and the script that packs them |
| [vidaa-app-launcher/](vidaa-app-launcher/README.md), [VIDAA-APP-LAUNCHER-README.md](VIDAA-APP-LAUNCHER-README.md), `launcher-tiles/` | Home-screen tiles: the service behind them, and how to add your own |
| [sdl2-vidaa](https://github.com/rtype-cpu/sdl2-vidaa) (separate repository) | For an SDL2 program instead of an emulator core |

**Also here:**

| | |
|---|---|
| `dfb/`, `tools/` | The patched headers for the TV's graphics library, and small scripts for reading the TV's libraries |
| `nes/`, `snes/`, `neogeo/`, `psx/` (outside `native/`) | The first experiments, which ran in the TV's browser and were much slower |

## Building

Everything is cross-compiled on a Windows PC with [Zig](https://ziglang.org) 0.17.1 as the C/C++
compiler (target `arm-linux-gnueabihf`, glibc 2.31, `-mcpu=cortex_a73`), Python 3, and for GZDoom and
Flycast also CMake and Ninja. The emulators' sources are not in this repository: `SOURCES.md` and each
system's `README.md` give the exact upstream commit, and `*/patches/` hold the changes made to them.
Building GZDoom also needs a copy of sdl2-vidaa (`gzdoom/README.md` says how).
Paths in the scripts assume this repository's layout with Zig unpacked under `tools/zig/`.

## Contributing

**Pull requests that add support for another TV are welcome**, and so are reports from TVs this has
not been tried on, whether it worked or not.

- **Tried it on your TV?** Send a compatibility report: [COMPATIBILITY.md](COMPATIBILITY.md) says how.
  It takes a few minutes and is the most useful thing you can give back.
- **Got it running on another model or firmware?** Open a pull request. Say which model and firmware
  it was tested on, include the output of `tvcheck.sh`, and add your TV's row to COMPATIBILITY.md.
  Keep the test TV working: put what is specific to your TV behind a check for that TV, and do not
  loosen the checks that guard the firmware-specific steps (they are what stops a wrong guess from
  freezing someone's screen). `NATIVE-APP-GUIDE.md`, `video/README.md` and each system's `TECH.md` say
  how things work today.
- **Another controller, a fix, a clearer page?** Also welcome. For a controller, the output of
  `padsetup show` is what is needed.
- **Changes to the SDL2 drivers** go to [sdl2-vidaa](https://github.com/rtype-cpu/sdl2-vidaa).

Nothing can be merged that contains a game, a BIOS, a key or a launcher token. A change is tested on
the one test TV before it is merged, so one that cannot be tried there may take longer.

## How this was made: AI use

In the interest of transparency: **most of this project was written by an AI assistant.** The host
program, the launcher, the installer, the build scripts, the patches and these pages were written by
Anthropic's Claude (through Claude Code), working with the TV's owner over many sessions. The owner
set the goals, made the decisions, and did the testing that needs a person: watching the screen,
playing the games, and saying what was wrong. The assistant wrote and ran the code, and worked out
how the TV's screen, sound and input can be reached.

What that means for you:

- The code has been tested by use on one TV, as each page describes. It has **not** had an
  independent review by an experienced developer. Read it with that in mind, especially before
  running anything as root on your own TV.
- Statements in these pages about what was tested and what was not are meant literally. Where
  something was not tried, the page says so.
- The emulators, engines and libraries are not AI work: they are their authors' own, used under their
  licences and credited below.

Corrections and reviews are welcome: please open an issue.

## Credits and thanks

None of this would exist without the project that opened up the TV, and the people who wrote the
emulators and engines it runs. **Thank you** to:

- **[alvidaa](https://github.com/carteakey/alvidaa)** by carteakey and its contributors: the root path and launcher project for VIDAA TVs. Root
  access to the test TV, and the knowledge of its services, installer and Home tiles that the launcher
  here builds on, come from that project
- **Nestopia**: Martin Freij and the Nestopia UE / JG maintainers (NES), with Shay Green's (blargg) NTSC filter
- **Snes9x**: Gary Henderson, Jerremy Koot and the Snes9x team (Super Nintendo)
- **PCSX-ReARMed**: notaz, Ari64, Exophase and the PCSX teams (PlayStation)
- **PrBoom**: id Software, TeamTNT, Florian Schulze, Colin Phipps and the PrBoom team (Doom)
- **GZDoom and ZMusic**: Marisa Heit, Christoph Oelckers and the ZDoom team (GPU Doom)
- **Flycast**: flyinghead and the reicast team (Dreamcast and Naomi)
- **libretro**, **SDL2** (Sam Lantinga and contributors), **OpenAL Soft** (Chris Robinson), **miniz**, **DirectFB**
  and **Zig**

The full list, with links and what each is used for, is in **[CREDITS.md](CREDITS.md)**; licences are in
[THIRD-PARTY.md](THIRD-PARTY.md).

## Private details

Addresses and tokens from the original set-up have been replaced: `TV_IP` stands for your TV's address
and `YOUR_LAUNCHER_TOKEN` for the launcher's token.

## Licence

The code written for this project (the host program, scripts and notes) is under the MIT licence, see
[LICENSE](LICENSE). The SDL2 drivers are in sdl2-vidaa under the zlib licence. The emulators and
libraries the programs are built from keep their own licences, listed in
[THIRD-PARTY.md](THIRD-PARTY.md); the ready-built programs in `prebuilt/` are covered by those.
[NOTICE](NOTICE) says which files the MIT licence covers.
