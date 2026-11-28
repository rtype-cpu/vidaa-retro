# Security: what installing this means for your TV

Plainly, so that you can decide.

## Everything runs as root

The programs here are started as root, by you over SSH or by the launcher service. That is what a
rooted TV gives, and these programs need it to reach the screen, the sound and the controller. So:

- Only install builds you trust. The ready-built programs in `prebuilt/` are what was tested; their
  sources and the changes made to them are listed in `THIRD-PARTY.md` and `SOURCES.md`, and every one
  can be rebuilt from this repository.
- An emulator reads the game files you give it. A malformed game file reaching a bug in an emulator
  would be running as root. Use files you trust.

## The launcher service

Home-screen tiles work through `vidaa-app-launcher`, a small service that runs as root on the TV all
the time. What limits it:

- It listens on the TV's own loopback address only (`127.0.0.1:8008`). Nothing on your network can
  reach it; only something running on the TV can.
- A request can only choose one entry from a fixed list on the TV (`/APPS/launcher/allowlist`). The
  program and its arguments come from that list, never from the request.
- It only starts files named `Launcher-*` in `/APPS/launcher/bin` that belong to root.
- A request must carry the TV's token, which the installer makes at random for each TV and stores in
  `/APPS/launcher/token`, readable by root only. The ready-built launcher holds no token.

It does one more thing, which needs no request at all: **while no program started from a tile is
running, it turns the game controller's A into the remote's OK and its B into Back**, so tiles can be
chosen from the controller. It does that by writing those two key presses into the TV's own
remote-control input device. It reads only the controller (the 8BitDo M30, or the one the controller
setup program was taught) and sends only those two keys. An empty file `/APPS/launcher/no-pad-keys`
turns it off.

What does not limit it: **the token is also inside each tile's page**, in a file under `/var/local`
that any web page opened in the TV's own browser tile system could in principle be made to read. The
token stops accidental and casual launches. It is not strong protection against something already
running on the TV. The worst a holder of the token can do is start one of the listed programs.

If you do not want a root service running, leave tiles out (`--no-tiles`) and start programs over SSH.

## The installer

- It talks to the TV through `ssh` or PuTTY's `plink`, with your key. It reads the first line of the
  key file to tell which kind it is, and otherwise only passes the file's path on. It never copies,
  changes or sends the key.
- It remembers the TV's address, the port and the *path* of your key (not the key) in
  `.vidaa-retro-installer.json` in your home folder, to save typing next time. Delete that file freely.
- It accepts the TV's SSH identity the first time and checks it from then on, as `ssh` does when you
  answer "yes" to its question.
- It changes nothing outside `/APPS` and `/var/local` on the TV, keeps a copy of every file it
  replaces, and lists what it installed in `/APPS/vidaa-retro/installed.txt`.

## SELinux

SELinux stays on and enforcing. Nothing here turns it off or works around it; the programs run from
`/APPS` because that is where the TV allows them to.

## Reporting a security problem

Open an issue. If the details should not be public at first, open an issue that says only that you
have a security matter to report and how you can be reached, and leave the details out until you have
been answered. Never post a key or a launcher token in an issue.
