# Bringing your own games

Nothing in this repository is a game, a BIOS or any other copyrighted game data. Each program looks for
your files in fixed places on the TV. Use copies of games you own.

All programs live under `/APPS` on the TV (on the test TV, programs elsewhere are refused by SELinux).
`installer/install.py` puts the programs there and makes the folders below, and its games step copies
your own files to these places if you tell it where they are on your PC:

```sh
python installer/install.py --tv TV_IP --key <your key> --copy-games
```

The folders below are for the installer and the Home-screen tiles. On alvidaa's Lane 4 launcher, Doom and GZDoom
look in other folders first: see [lane4/README.md](lane4/README.md#your-game-file).

To copy one file yourself (the test TV has no `scp` or `sftp`, so it goes through the SSH connection):

```sh
python installer/install.py --tv TV_IP --key <your key> --put nes.zip /APPS/nes/nes.zip
```

or by hand, `ssh -p <port> root@TV_IP "cat > /APPS/nes/nes.zip" < nes.zip`. If you install by hand,
create the `save` folders yourself; the programs do not.

To start a program by hand over SSH it needs the TV's library path, taken from a running system app:

```sh
pid=$(grep -l "^SystemUI" /proc/[0-9]*/comm | head -1 | sed 's#/proc/##; s#/comm##')
export LD_LIBRARY_PATH=$(sed 's/\x00/\n/g' /proc/$pid/environ | grep '^LD_LIBRARY_PATH=' | sed 's/^[^=]*=//')
```

In the commands below, `864000` is the longest time to run in seconds and `play` means "really play";
`dry` in its place shows five invisible frames and leaves, which is a safe first test.

## NES (`prebuilt/nes/nesdfb`)

```
/APPS/nes/nesdfb
/APPS/nes/nes.zip                 your games
/APPS/nes/system/NstDatabase.xml  from prebuilt/nes (optional, helps identify cartridges)
/APPS/nes/system/disksys.rom      Famicom Disk System BIOS, only needed for .fds games
/APPS/nes/save/
```

`nes.zip` is one ordinary zip holding all your `.nes` (and `.fds`) files, in any folders. Make it with
any zip tool. Limits: it must be a plain zip, not zip64 (so under 4 GB and under 65,535 files), and
compressed with "deflate" or stored. The list shows each file's name without folder and extension.

Run: `./nesdfb /APPS/nes 864000 play`

## Super Nintendo (`prebuilt/snes/snesdfb`)

```
/APPS/snes/snesdfb
/APPS/snes/snes.zip               your .sfc / .smc games, same rules as nes.zip
/APPS/snes/save/
```

Run: `./snesdfb /APPS/snes 864000 play`

`snes-native/make_games_zip.py` and `nes-native/make_games_zip.py` are the scripts that made the
original zips. They pick the US and English-translation folders out of one particular collection
archive and copy the games across without recompressing. They take `[source zip] [output zip]`, but the
folder names they look for are specific to that archive, so for your own files just zip them yourself
or adapt the `wanted()` function.

## PlayStation (`prebuilt/psx/psxlist`)

```
/APPS/psx/psxlist
/APPS/psx/games/                  your disc images: .chd (also .cue with its .bin, .pbp, .m3u)
/APPS/psx/system/scph1001.bin     your PlayStation BIOS
/APPS/psx/save/                   memory cards are written here, one file per game
```

Run: `./psxlist /APPS/psx 864000 play`

It shows a list of everything in `games/` (a file's name without its extension; a disc in a folder of
its own is shown by the folder's name). A, B or Start plays; Select + Start in a game comes back to the
list, and Select + Start in the list quits. Adding a game is just copying a file in. CHD files are made
from your own disc images with MAME's `chdman createcd`. Only CHD was tested.

The old single-game layout still works: a folder holding `game.chd`, `system/` and `save/` and no
`games/` folder starts that one game directly.

## Doom (`prebuilt/doom/doomdfb`)

```
/APPS/doom/doomdfb
/APPS/doom/prboom.wad             from prebuilt/doom (PrBoom's own data, free)
/APPS/doom/doom.wad               your game file (DOOM.WAD, DOOM2.WAD, PLUTONIA.WAD, TNT.WAD ...); required
/APPS/doom/game.txt               optional, three lines: game file, picture size, threads
/APPS/doom/save/
```

Without `game.txt` it loads `doom.wad`. Example `game.txt`: `doom2.wad`, `1600x1000`, `4`, one per line.
Picture sizes go from 320x200 up to 2560x1600 in steps (see `doom/TECH.md` for speeds). The free
Freedoom WADs work too.

Run: `./doomdfb /APPS/doom 864000 play`

## GZDoom (`prebuilt/gzdoom/`)

```
/APPS/gzdoom/gzdoom
/APPS/gzdoom/*.pk3 and fm_banks/                from prebuilt/gzdoom (GZDoom's own data)
/APPS/gzdoom/.config/gzdoom/autoexec.cfg        from prebuilt/gzdoom (controller bindings)
/APPS/doom/doom.wad                             your game file, the same one Doom uses
```

**GZDoom needs a game file (a WAD) of yours and will not start without one.** No game is included.
Its Home tile starts it with `/APPS/doom/doom.wad`, the file the other Doom program uses, so one copy
serves both, whether or not that other program is installed. Ultimate Doom, Doom II, Final Doom and
the free [Freedoom](https://freedoom.github.io/) all work; whichever you want, store it as
`doom.wad`. The installer's games step does this for you.

Run by hand: `./gzdoom -iwad /APPS/doom/doom.wad`, or with any other game file under `/APPS`.

It keeps its settings and saves under `/APPS/gzdoom` (set `TV_GZ_HOME` to move that) and writes what it
prints to `last-run.log` there. If the program is started from another folder, put the `.pk3` files and
`fm_banks/` in `/APPS/gzdoom/.config/gzdoom/` as well.

## Dreamcast and Naomi arcade (`prebuilt/dreamcast/`)

```
/APPS/dreamcast/dclist
/APPS/dreamcast/flycast_libretro.so          must sit beside dclist
/APPS/dreamcast/dreamcast/<Game name>/       one folder per disc: the .gdi and its track files
                                             (single-file .chd or .cdi images can sit directly in dreamcast/)
/APPS/dreamcast/naomi/<set>.zip              Naomi arcade sets, under their original MAME names
/APPS/dreamcast/naomi/names.txt              optional: lines such as  mvsc2=Marvel vs. Capcom 2
/APPS/dreamcast/system/dc/dc_boot.bin        your Dreamcast BIOS
/APPS/dreamcast/system/dc/naomi.zip          your Naomi BIOS, needed for the arcade sets
/APPS/dreamcast/save/
```

Run: `./dclist /APPS/dreamcast 864000 play`

Discs and arcade sets appear in one list; arcade entries are marked `[arcade]` and switch the controller
to the six-button arcade layout. Keep an arcade zip's original MAME name, because the emulator identifies
the game by it; `names.txt` only changes what the list shows. On the test TV the Naomi BIOS was not found
inside a merged game zip, hence the separate `naomi.zip`. A, B or Start plays; Select + Start in a game
comes back to the list, and Select + Start in the list quits. Only a GDI disc and one Naomi set were tested.

The old single-game layout still works: with no `dreamcast/` or `naomi/` folder, it starts
`game/game.gdi`, or the file named in `game.txt`.

## Home-screen tiles

Tiles start programs through the launcher service in `vidaa-app-launcher/`. The easy way is the last
step of `installer/install.py`, which installs the launcher, makes a token for your TV and adds a tile
for each system (see `installer/README.md`). To do it by hand, see the launcher's README; the tile
pages in `launcher-tiles/` show the pattern, with `YOUR_LAUNCHER_TOKEN` standing for your TV's token.
