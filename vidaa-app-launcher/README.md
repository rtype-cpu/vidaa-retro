# vidaa-app-launcher

The small service that lets a Home-screen tile start a program on the TV. A tile is only a web page;
it cannot run anything itself. This daemon listens on the TV's own loopback address, and a tile page
asks it to start one of a fixed list of programs.

- `daemon.c`: the whole daemon (one file, no libraries; built static for 64-bit ARM).
- `tile-index.html`: the page a tile shows. It asks the daemon to launch, then watches until the
  program ends.
- `package/`: what goes into the install package: `control`, `postinst` (runs as root on install:
  copies the daemon, the allowlist and any `Launcher-*` programs into `/APPS/launcher`, starts the
  daemon) and `allowlist.example`.
- `boot-service/`: the service that makes the TV reinstall the package at every start-up.
- `build_launcher.py`: builds the daemon (with no token inside unless you ask) and assembles the
  package.
- `repack.py`: swaps one file inside an existing package without rebuilding the rest.
- `../VIDAA-APP-LAUNCHER-README.md`: how to add a program and a tile once the launcher is running.

## What it needs

This is **not standalone**. It was built for a Hisense VIDAA TV that had already been rooted with the
community root project [alvidaa](https://github.com/carteakey/alvidaa), which it borrows its conventions from (the names `re.vidaa-app-launcher` and `re_sshd`,
the "BaseService" JavaScript services, the package installer reached through
`/var/run/superwatch_socket`). You need root SSH to the TV and that project's service set-up in place.
The mechanisms were worked out on one TV (100U7 series, firmware V02.09.50U.Q0311); nothing here is
supported by the TV's maker.

## How it behaves

| Request | Answer |
|---|---|
| `GET /healthz` | `{"ok":true}` |
| `GET /status` | `{"running":true}` or `false`: is a launched program still running |
| `POST /launch` with `{"token":"...","program":"<key>"}` | starts the allowlist entry `<key>`; `403` wrong token, `400` missing or malformed program, `404` unknown key, `409` something is already running |

- It binds `127.0.0.1:8008` only, so nothing outside the TV can reach it.
- A request chooses **only** which allowlist key fires. Paths and arguments come from the allowlist
  file on the TV, never from the caller. Program files must be named `Launcher-<name>` and sit in
  `/APPS/launcher/bin`.
- It runs as root, and so does everything it starts. One program at a time.
- The allowlist is read when the daemon starts and again at every launch request, so a program added
  to it works without a restart. It lives in `/APPS/launcher` and belongs to the TV: the package only
  supplies one if the TV has none, so a restart never undoes an added program.
- The log is `/var/local/vidaa-app-launcher.log`.
- **Controller as OK and Back.** The TV moves around its Home screen with a controller's direction
  pad but gives its buttons no meaning, so nothing could be chosen. While no program started from a
  tile is running, the daemon turns the controller's A into the remote's OK and B into Back, by
  writing `KEY_ENTER` and `KEY_BACK` into the TV's remote-control input device (the one whose name
  contains "IR Receiver"). A and B come from `/APPS/vidaa-retro/pad.txt` for the controller that
  file names, otherwise from the built-in codes of the 8BitDo M30's receiver; any other controller
  is left alone. The games take the controller for themselves while they run, so nothing reaches
  the TV then. An empty file `/APPS/launcher/no-pad-keys` turns it off within a few seconds, and
  removing the file turns it on again. Controllers plugged in later are found within a few seconds.

## The token

The token is a shared secret between the daemon and each tile page. It stops other web pages opened on
the TV from starting programs. It is not strong protection: anyone who can read a tile page on the TV
can read it.

The daemon reads it from `/APPS/launcher/token` on the TV (one line, 16 to 60 letters and digits) at
every launch request. So one built daemon can be shared and every TV has its own token: the daemon and
package in `prebuilt/launcher/` hold no secret, and `installer/install.py` makes the token. With no
usable token file, nothing can be launched.

A token can still be compiled in with `--token`, as the first version did; then the file is not used,
and **a daemon or package built that way must never be published**: the token is inside the binary
even though it does not show as readable text.

## Build

Needs Python 3 and the Zig compiler.

```
python build_launcher.py [--allowlist my-allowlist]
```

This writes `vidaa-app-launcher` (the daemon) and `re.vidaa-app-launcher.ipk` (the package), with no
token inside. Put a token of your own in `/APPS/launcher/token` on the TV and the same one in your tile
pages in place of `YOUR_LAUNCHER_TOKEN`; or let `installer/install.py` do all of it.

## Installing by hand

`installer/install.py` does all of this. By hand:

`installer/install.py` does all of this. By hand:

`installer/install.py` does all of this. By hand:

1. Copy the package to `/APPS/re.vidaa-app-launcher.ipk`.
2. Copy your programs to `/APPS/launcher/bin/Launcher-<name>` (mode 755). Small ones can go inside
   the package with `--program`; the emulators here were copied by hand, which survives restarts.
3. Install the boot service: `boot-service/index.js` and `package.json` into a folder named
   `vidaa_app_launcher` beside the root project's other services, owned by uid 314, folder mode 750,
   files 640; then add the entry from `boot-service/serviceList.example.json` to the root project's
   `serviceList.json` **before** `re_sshd` (on the test TV, services listed after it never started).
   Back that file up first.
4. Restart the TV. The boot service asks the installer to install the package, whose `postinst` starts
   the daemon. Check with `grep 1F48 /proc/net/tcp` (port 8008 listening) and the log.

To try it without the boot service, run `postinst`'s steps by hand: put the daemon at
`/APPS/launcher/vidaa-app-launcher`, the allowlist at `/APPS/launcher/allowlist`, and start the daemon.

## Tested, and not

On the one test TV:

- **Requests:** health, status, the browser's preflight request, a wrong token, a missing, malformed
  or unknown program, a body that arrives after its headers, no token file, and a token file too
  short were each answered correctly; the right token launched.
- **Installing:** by `installer/install.py`, both over an existing launcher and on the TV with every
  part of the launcher removed first. After a restart the boot service had the TV's installer
  reinstall the package, the daemon came up by itself with the TV's own list and token untouched, and
  the tiles started their programs.
- **Controller as OK and Back:** with the 8BitDo M30 and a saved layout, on alvidaa's Home.
- **Not tested:** carrying a program inside the package with `--program`; the switch file; plugging a
  controller in while the daemon runs; other controllers; the TV's other apps; the stock Home screen.
