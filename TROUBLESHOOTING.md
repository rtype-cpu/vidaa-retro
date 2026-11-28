# When something goes wrong

## A program is stuck on the screen

Try these in order. Each is stronger than the one before.

1. **Select + Start** on the controller. In a game it goes back to the game list, or leaves.
2. **Back five times within 3 seconds** on the TV's remote. This works for GZDoom, the benchmark and
   Controller setup, which take the remote while they run; it closes them even if they have stopped answering.
3. **Home** on the remote. If the picture is only a leftover (black, or a frozen last frame) this
   brings the TV's own screen back.
4. **End it over SSH.** Log in to the TV and run:
   ```sh
   for p in /proc/[0-9]*; do case "$(cat $p/comm 2>/dev/null)" in Launcher-*|nesdfb|snesdfb|psxlist|dclist|doomdfb|gzdoom|tvbench|padsetup) kill ${p#/proc/};; esac; done
   ```
   The programs put the screen back when they are ended this way.
5. **Switch the TV off at the wall** for a few seconds. Nothing here changes what the TV does when it
   starts, so it comes back as it was.

## The screen is black after a program ends

Press Home. The programs empty their picture when they leave and then make the TV draw its own screen
again; if that last step ever fails, Home does it.

## A tile does nothing, or shows "Not launched"

Look at the launcher's log on the TV, `/var/local/vidaa-app-launcher.log`. The last lines say why:

| Line in the log | Meaning | What to do |
|---|---|---|
| `rejected: bad token` or `no usable token` | The tile's page and the launcher disagree about the token | Run the installer again with `--tiles`: it rewrites the pages |
| `rejected: unknown program` | The launcher has no entry for this tile, or its program file is missing | Run the installer again |
| `rejected: already running` | An earlier program has not ended | See "A program is stuck" above |
| `launched: ...` then `exited code=...` within a second | The program started and left at once | Usually its games or BIOS are missing: see [GAMES.md](GAMES.md), and the program's own `last-run.log` in its folder under `/APPS` |
| Nothing new at all | The launcher is not running | `/APPS/launcher/vidaa-app-launcher` starts it; after a restart of the TV it starts by itself within a minute or two |

The page saying "Launcher unreachable" means the same as the last row.

## Tiles are missing after installing

The Home screen reads its list of tiles when the TV starts. Restart the TV.

## A game list is empty, or a game will not start

- **NES and Super Nintendo:** the program reads one zip, `nes.zip` or `snes.zip`, in its folder. It
  must be an ordinary zip (not zip64: under 4 GB and under 65,535 files).
- **PlayStation:** it needs your BIOS as `system/scph1001.bin`, and discs in `games/`.
- **Dreamcast and Naomi:** it needs `system/dc/dc_boot.bin`; arcade sets also need `system/dc/naomi.zip`
  and must keep their MAME file names.
- **Doom:** it needs your game file as `/APPS/doom/doom.wad`, and `prboom.wad` beside it.
- **GZDoom:** its tile needs the same `/APPS/doom/doom.wad`, even if the other Doom program is not
  installed.

`python installer/install.py --copy-games` puts files in the right places for you. Each program writes
what it found to `last-run.log` in its folder when started from a tile.

## The controller does nothing, or the wrong buttons do things

Only the 8BitDo M30 (2.4 GHz receiver) has been tried. For any other pad, run the controller setup
program (its "Controller setup" tile, or `/APPS/vidaa-retro/padsetup`): it asks you to press what you
want for each control, and the games use that from their next start. `padsetup show` over SSH lists
the controllers the TV sees and the saved layout. To go back to the built-in layouts, run it and press
OK on the remote at its first screen. See `padsetup/README.md` and `CONTROLLERS.md`.

## A or B on the controller does something unwanted in one of the TV's own apps

With tiles installed, the launcher service makes the controller's A the remote's OK and B the
remote's Back while no game is running, so that tiles can be chosen from the controller. To turn
that off, make an empty file on the TV: `touch /APPS/launcher/no-pad-keys`. Delete it to turn it
back on.

## The picture flickers, or the Home screen shows through

Anything the TV itself draws while a game runs flashes over the game for a moment: the volume bar does
this on the test TV. On the stock Home screen, which moves all the time, it may be constant. That
set-up is untested; see "Before you start" in the main page.

## Sound stutters

Look at the ten-second lines in the program's `last-run.log`: they give the game's speed and the number
of sound gaps. A game running below 60 frames a second will stutter. For Doom, lower the picture size
in `game.txt` (see `doom/README.md`); for GZDoom, see `gzdoom/README.md`.

## The installer cannot connect

- **Check the address and the port.** The script tries ports 2222 and 8009; give `--port` for another.
- **"Permission denied":** the key is not the one for this TV's root user.
- **"Unprotected private key file"** (Linux, macOS): `chmod 600` your key file.
- **PuTTY key and "host key not cached":** connect once with PuTTY and accept the TV's key.

## Taking everything off again

```sh
python installer/install.py --uninstall
```

removes what the installer put on the TV and puts back what it replaced. It does not remove your games
or saves, which are in the folders under `/APPS` named in [GAMES.md](GAMES.md).

## After a firmware update

Everything here was worked out on one firmware version, and some of it depends on details of that
version. After an update, run `sh tvcheck.sh` and `tvbench probe` (see `tvcheck/`) before starting any
program, and treat anything that differs as a reason to stop.

## Reporting a problem

Open an issue and pick the form that fits:

- **"Something does not work"** when the checks passed and a program, the installer or a tile then
  misbehaved. Add the last lines of the log that applies.
- **"TV compatibility report"** when the checks said STOP or DIFF, or to say how it went on your
  model. Add the output of `tvcheck.sh`, and `tvbench-report.txt` if you ran the benchmark.

None of those files holds addresses or serial numbers, but read them before posting. Never post your
key or the launcher token.
