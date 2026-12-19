# Installing from a PC

`install.py` puts the ready-built programs on the TV for you. It runs on the PC, talks to the TV over
SSH, and needs only Python 3 and the SSH tool that goes with your key.

```sh
python installer/install.py
```

It asks for the TV's address and for your key file. On Windows you can double-click `install.bat` in the
repository's top folder instead. To give them on the command line:

```sh
python installer/install.py --tv TV_IP --key path/to/your/private/key
```

The address, the port and the path of your key (not the key) are remembered in
`.vidaa-retro-installer.json` in your home folder, so later runs such as `--copy-games` or `--uninstall`
need no options.

Run it from the unpacked installer zip of a release, or from a full copy of this repository (it takes
the programs from `prebuilt/`). On Linux and macOS the command is `python3`.

**On alvidaa's Lane 4 launcher** this installer is untested. Doom and GZDoom have packages of their own for it:
see [lane4/](../lane4/README.md).

## What you need first

- **A rooted TV you can already reach over SSH as root.** This project does not root the TV. On the
  test TV that was done with [alvidaa](https://github.com/carteakey/alvidaa).
- **The TV's address** on your network. **The SSH port** is found for you if it is one of the two
  known ones (2222 in alvidaa's notes, 8009 on the test TV); otherwise the script asks, or give `--port`.
- **Your private key** for the TV's root user, in either form:

| Your key | What the script uses | Comes with |
|---|---|---|
| OpenSSH private key (the usual kind, as made by `ssh-keygen`; a text file) | the `ssh` command | Windows 10 and 11, macOS, Linux |
| PuTTY key (`.ppk`, made by PuTTYgen) | PuTTY's `plink` command | PuTTY |

The script tells the two apart by the first line of the file. It hands the file to `ssh` or `plink` and
does nothing else with it: it does not read the rest, copy it or change it.

With a PuTTY key, `plink` must already know the TV: connect to it once with PuTTY and accept its key,
or give the TV's fingerprint with `--hostkey`. With an OpenSSH key, the TV's identity is remembered on
the first connection and checked from then on, the same as answering "yes" to `ssh`'s own question.

## On Linux and macOS

The script is tested on Windows. Nothing in it depends on Windows, and it was written with the
differences in mind, but **it has not been run on Linux or macOS**. What to know:

- Every command is handed to `ssh` or `plink` as a list of separate arguments, never as a line for a
  shell to split, so spaces and special characters in the key's path or in file names are safe.
- **`ssh` will refuse a key file that other users can read.** If it says the key is unprotected, run
  `chmod 600` on your key file; the script tells you so if it sees that message.
- A path typed at one of its questions may be in quotes of either kind, or have its spaces escaped
  with a backslash, as happens when a folder is dragged into a terminal.
- File names are matched without regard to letter case where it matters (the files a `.cue` names, the
  BIOS files), since Linux tells `Track 1.BIN` from `Track 1.bin` and Windows does not.
- A PuTTY key needs `plink` there too (the `putty-tools` package on many Linux systems); or convert the
  key with PuTTYgen and use `ssh`.

## What it does

It asks before every step that changes anything on the TV.

1. **Checks the TV** (reads only): `tvcheck.sh`, then `tvbench probe`. If either says the ready-built
   programs cannot run there, it stops and nothing is installed. See [tvcheck/](../tvcheck/README.md).
2. **Looks at the Home screen.** The programs were made on a TV running alvidaa's own Home screen in
   place of the stock one. On the stock Home screen they are untested and may flicker (below); the
   script says which it found and asks whether to go on.
3. **Offers the on-screen benchmark**, before you choose anything.
4. **Lets you choose what to install.** Every emulator, both Doom versions and the controller setup
   program are ticked to begin with; type a number to untick one. It shows the sizes and the space free
   on the TV.
5. **Copies the programs.** Each file is checked after copying and only then takes its place. A file
   that was already there is kept beside it as `<name>.before-install-<date>`. Files that are already
   identical are left alone, so running it again is harmless.
6. **Checks that each program starts**, without showing anything on the TV.
7. **Tells you where your own game files go.**
8. **Offers to copy your games.** You say where they are on the PC and it puts them in the right places
   (see below). You can say no and do this later.
9. **Offers Home-screen tiles**, one for each system installed (see below).

On a TV that already has Home tiles for these programs, each tile starts its own copy of its program
(`/APPS/launcher/bin/Launcher-<name>`). The script notices and offers to update that copy too.

## Options

| | |
|---|---|
| `--check-only` | Steps 1 and 2 only. Nothing is installed apart from the two check tools in `/APPS/vidaa-retro` |
| `--benchmark` | Run the on-screen benchmark without asking. With `--check-only`: checks, benchmark, stop |
| `--systems nes,snes,psx,doom,gzdoom,dreamcast,padsetup` | Install just these, without the list |
| `--yes` | Do not ask; take the default answer everywhere. The benchmark, copying games and the tiles are then left out unless you ask for them with `--benchmark`, `--games` or `--tiles` |
| `--tiles`, `--no-tiles` | Add Home-screen tiles, or leave them out, without asking |
| `--port`, `--user` | The TV's SSH port and user (`root`) |
| `--hostkey` | PuTTY keys only: the TV's host key fingerprint |
| `--copy-games` | Only the games step, for the systems already on the TV. Run it whenever you have more games to add |
| `--games SYSTEM=PATH` | Copy one system's games without being asked, for example `--games nes=D:/roms/nes`. Repeatable |
| `--put FILE PLACE` | Copy one of your own files to the TV and stop, for example `--put nes.zip /APPS/nes/nes.zip`. Any size; the copy is checked. The TV has no `scp` or `sftp`, so this is the easy way to get games onto it |
| `--uninstall` | Take off what this script installed |

## Taking it off again

```sh
python installer/install.py --tv ... --key ... --uninstall
```

The script keeps a list on the TV, `/APPS/vidaa-retro/installed.txt`, of every file it copied and
every folder it made. Uninstalling removes a file only if it is still exactly the file that was
installed, puts back the older file where one was kept, and removes folders only if they are empty.
Your games, BIOS files and saves are never touched.

A few small things are left on purpose, because they are yours or the TV's rather than copies of files
from here: the check tools, their reports and a saved controller layout in `/APPS/vidaa-retro`; the
launcher's token, its list and its log; and each program's settings. Delete `/APPS/vidaa-retro` and
`/APPS/launcher` by hand if you want them gone. A launcher that is running keeps running until the TV
is next restarted.

## Copying your games

Step 8 asks, for each system you installed, where your own files are on the PC. It only reads them. It
shows what it found and how big it is, checks there is room on the TV, and copies each file to the
place its program looks in, checking every copy. A file that is already on the TV and identical is
left alone, so the step can be run again and again:

```sh
python installer/install.py --tv ... --key ... --copy-games
```

Answer no at the question, or press Enter for a system, to leave it out; the script then lists where
each system's files go, so you can copy them yourself.

| System | Point it at | What it does |
|---|---|---|
| NES, Super Nintendo | A folder of games (loose files, or one zip per game, in any sub-folders), or one zip holding them all | Makes the one zip the program reads (`nes.zip`, `snes.zip`) on your PC and sends that. A zip that is already the right kind is sent as it is. For NES, a `disksys.rom` in the folder is taken as the Disk System BIOS |
| PlayStation | A folder | `.chd`, `.pbp` and `.m3u` files go to `games/`; a `.cue` goes into a folder of its own with the files it names; `scph1001.bin` is taken as the BIOS |
| Doom | Your game file, or a folder of them | A single file is stored as `doom.wad`, the name both Doom programs start with. Several files keep their own names, so one of them must be `doom.wad` |
| Dreamcast and Naomi | A folder | Each folder with a `.gdi` is copied as one disc; `.chd` and `.cdi` files as discs; zips as arcade sets, under their own names; `dc_boot.bin`, `dc_flash.bin` and `naomi.zip` as BIOS files |

GZDoom uses Doom's game file, so the Doom question is asked when either of them is installed.

Games copied this way are yours to manage. `--uninstall` does not remove them.

## Home-screen tiles

A tile is only a web page; it cannot start a program itself. It asks a small launcher service on the
TV to do so ([vidaa-app-launcher/](../vidaa-app-launcher/README.md)). Step 9 sets all of that up:

- installs or updates the launcher service, from the ready-built one in `prebuilt/launcher/`;
- makes a token for this TV (a shared secret between the launcher and the tile pages) and keeps it on
  the TV in `/APPS/launcher/token`, readable by root only. It is made on your PC, sent straight to the
  TV and never shown;
- adds each installed system to the launcher's list of programs, and gives the launcher its own copy
  of each program (a hard link where the TV allows it, so nothing is stored twice);
- writes a page for each tile under `/var/local/`, and adds the tiles, with their icons, to the Home
  screen's tile list `/APPS/websdk/Appinfo.json`;
- on a TV that has never had the launcher, adds it to the TV's start-up services.

Once the launcher service is running it also makes the controller's A act as OK and B as Back on the
Home screen, so a tile can be chosen without the remote. [SECURITY.md](../SECURITY.md) says what
that involves and how to turn it off.

Every file it changes is kept beside the new one. **The tiles appear after the TV is restarted**; the
script asks whether to restart it and does not do so otherwise. New tiles show at the front of the
Home screen's row of apps.

This step is only offered where the TV has what the launcher depends on: that tile list, JavaScript
start-up services with a `re_sshd` service among them, and the package installer's socket. That is the
root set-up the test TV has. alvidaa's current notes describe a different one (a boot hook and SSH on
port 2222), where the script will say tiles are left out; the programs still install and run over SSH.

## Installing with an AI assistant

If you use an AI coding assistant that can run commands on your PC (Claude Code and the like), it can
do the install with you. It is the better route when your TV is not the same as the test TV, because
the assistant can read what the checks say and explain it.

[AI-INSTALL.md](AI-INSTALL.md) is written for the assistant to read. Open your assistant in the
folder where you unpacked this project and tell it:

```text
Read installer/AI-INSTALL.md and follow it to install vidaa-retro on my TV.
```

It will ask you for the TV's address, where your key file is and how the TV was rooted, and then
work through the same steps as this script, using this script for every change to the TV.

**You stay in charge of the TV.** The instructions tell the assistant to ask before anything that
shows on the screen, changes a file on the TV or restarts it, never to open your key, and to stop
and report when something does not match. If it wants to break one of those rules "just to test",
say no. What to expect:

- On a TV like the test TV the assistant does little more than run this script and explain it.
- On a different model the honest answer may well be "this TV cannot run the ready-built programs",
  with a report saying why. That is a useful result: see [COMPATIBILITY.md](../COMPATIBILITY.md).
- An assistant can misread things, and a TV is easy to freeze. The rules are there so that a mistake
  costs a restart and nothing more.

## What it does not do

- **Find your games for you.** You say where they are.
- **Restart the TV** without asking.

## The stock Home screen

The programs draw into the same graphics layer as the TV's Home screen. On the test TV anything the TV
draws while a game runs, such as the volume bar, flashes over the game for a moment. The stock Home
screen moves and reloads constantly, so it may flicker over a game or show through it. Nobody has tried
it: the test TV runs alvidaa's Home, which sits still. If you try it on the stock Home screen, what you
see would be worth reporting.

## Tested, and not

All on the one test TV, from a Windows PC with an OpenSSH key:

- **Tested:** the checks; a full install; the check that each program starts; an uninstall, which put
  the older files back; a second install; `--put`; the tiles step on a TV that already had the launcher,
  and on the same TV with the launcher, its start-up service, tile pages and tiles all removed first.
  After a restart the launcher came back by itself and every tile started its program.
- **Tested with made-up files only:** copying games. Loose files, a zip per game, a `.cue` disc, a
  `.gdi` disc, arcade zips and BIOS files went to the right places, and a second run found them
  already there. Real games and a large collection were not tried.
- **Not tested:** PuTTY keys through `plink`; running on macOS or Linux (read through only, see above);
  a TV that has never had any of this installed; a TV on the stock Home screen; any other TV.
