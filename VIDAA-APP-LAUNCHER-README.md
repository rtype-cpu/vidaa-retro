# Adding your own program and tile to the launcher

How to put one more program behind a Home-screen tile, once the launcher is installed and running. For
what the launcher is and how to install it, see [vidaa-app-launcher/README.md](vidaa-app-launcher/README.md);
`installer/install.py` installs it and adds the tiles for the six systems of this repository, and for
the controller setup program, by itself.

Back up every file on the TV before you change it. If something here does not match the TV in front of
you, stop: do not improvise.

## 1. Place the program

- The program goes in `/APPS/launcher/bin/` as `Launcher-<name>`, where `<name>` is 1 to 32 letters,
  digits, `_` or `-`.
- It must be a regular file (not a symbolic link; a hard link is fine), owned by root, mode `0755`.
- It runs as root. Keep it to something that takes no instructions from outside: no network fetchers,
  no shells.

## 2. Add it to the launcher's list

Add a line to `/APPS/launcher/allowlist`:

```
<key>=Launcher-<name> <fixed arguments>
```

for example

```
nes=Launcher-nes /APPS/nes 864000 play
```

- `<key>` is 1 to 32 lower-case letters, digits or `-`, and must be unique in the file. It is what the
  tile sends as `program`.
- The arguments are passed exactly as written. A tile can never add to them or change them.
- The launcher only starts a file named `Launcher-*` whose key is in this list.
- The list is read again at every launch request, so the new line works at once, and it is not
  overwritten when the TV restarts.

If the program prints a usage line when run with no arguments, read it first: a wrong set of arguments
makes the program leave at once, which looks exactly like "the tile does nothing".

## 3. Make the tile's page

Each tile is a small web page that asks the launcher to start its key. Copy `installer/tile.html` to
`/var/local/<folder>/index.html` on the TV and replace three things in it:

| In the file | Replace with |
|---|---|
| `@TITLE@` (twice) | The name shown on the page |
| `@KEY@` | Your key from step 2 |
| `@TOKEN@` | The TV's launcher token: the one line in `/APPS/launcher/token` |

What the page does: on opening it asks the launcher whether something is already running; if not, it
launches its program; while the program runs it asks every second, and when the program has ended it
closes itself, so the TV returns to Home. If the program ended within 5 seconds it stays open and says
so, since that usually means the program failed to start.

Two things learned on the test TV: the page must use `XMLHttpRequest`, because `fetch` in the TV's tile
browser never reached the launcher; and `window.close()` does work there.

## 4. Add the tile to the Home screen

The Home screen's tiles are listed in `/APPS/websdk/Appinfo.json`. Add one entry to its `AppInfo` list:

```
{"Title":"<name>","StoreType":"hisense","mediaId":"<id>","Id":"<id>",
 "Image":"data:image/png;base64,<your icon, base64-encoded>",
 "URL":"file:///var/local/<folder>/index.html","configUrlDownload":0,"configUrl":""}
```

- Keep `Id` and `mediaId` unique and short. Do not touch the other entries.
- **The icon** must be inside the entry as a `data:` value, or an `https://` address: Home could not
  read an icon from a file under `/var/local` (it showed a blank tile). Keep it small: 260x260 pixels
  and a few kilobytes. `launcher-tiles/make_icon.py` makes icons in the style of the others.
- Write the file back **in place** (`cat new > /APPS/websdk/Appinfo.json`), so that it keeps its owner
  and permissions; replacing it with a new file changes them.

The tile appears after the TV has been restarted. On the test TV new tiles showed at the front of the
Home screen's row of apps.

## 5. Check it

Press the tile. If nothing happens, look at the launcher's log, `/var/local/vidaa-app-launcher.log`:

| Line | Meaning |
|---|---|
| `manifest loaded: <key> -> ...` | The list as the launcher read it |
| `launched: <key> pid=N` | Started |
| `rejected: bad token` or `no usable token` | The page's token is not the one in `/APPS/launcher/token` |
| `rejected: unknown program` | The key is not in the list, or its `Launcher-` file is missing or not root's |
| `rejected: already running` | Another launched program has not ended |
| `child pid=N exited code=M` / `killed by signal M` | How the program ended |

For start-up problems: `/var/local/vidaa_app_launcher_log` (what the package's install script did at
the last start) and `/dev/shm/shm_tmp/vidaa_app_launcher_boot.log` (the start-up service; wiped at each
restart).

## 6. Take one out again

Remove its entry from `Appinfo.json`, its line from the allowlist, its `Launcher-<name>` file and its
page folder, in that order.

## Rules that are not optional

- A request decides nothing except which key fires. Never make a program or a list entry that takes
  paths, addresses or arguments from the tile.
- Root-owned program files only; the launcher runs everything as root.
- No programs that fetch from the network, run what they are given, or stay running after their
  picture has gone.
- One program at a time: the launcher refuses a second while the first is running.
