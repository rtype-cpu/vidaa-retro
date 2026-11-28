#!/usr/bin/env python3
"""vidaa-retro installer: puts the ready-built programs on a rooted Hisense VIDAA TV, from a PC.

    python install.py                                   (it asks for the TV's address and your key)
    python install.py --tv TV_IP --key path/to/your/private/key        (python3 on Linux and macOS)

It talks to the TV over SSH with the tools already on the PC and needs nothing but Python 3:
  - an OpenSSH private key  -> the `ssh` command (part of Windows 10/11, macOS and Linux)
  - a PuTTY key (.ppk)       -> PuTTY's `plink` command
The key file is only handed to that command. This script never opens it beyond its first line (to see
which kind it is), never copies it and never changes it.

What it does, asking before each step that changes anything:
  1. connects, and runs the read-only compatibility check (tvcheck.sh, then `tvbench probe`)
  2. looks at which Home screen the TV runs, and warns if it is the stock one
  3. offers the on-screen benchmark
  4. lets you choose what to install (everything is ticked to begin with)
  5. copies the programs, keeping a dated copy of anything it replaces, and checks each copy arrived whole
  6. checks that each program starts
  7. says where your own game files go
It writes a list of what it installed to /APPS/vidaa-retro/installed.txt on the TV; `--uninstall` uses
that list to take the programs off again and put back what was there before. Games and saves are never touched.

  8. offers to copy your own games: you say where they are on the PC, it puts them in the right places
  9. offers Home-screen tiles, on a TV whose root set-up can run the launcher service they need
It does not restart the TV unless you say so. Other options: --check-only, --benchmark, --yes, --systems nes,snes,...,
--copy-games (only the games step, any time later), --games SYSTEM=PATH, --tiles / --no-tiles,
--put FILE PLACE, --port, --user, --uninstall. Running it again is harmless: what is already there is left alone.
"""
import argparse
import datetime
import hashlib
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
PRE = os.path.join(REPO, "prebuilt")
HOME = "/APPS/vidaa-retro"                      # this installer's own folder on the TV
LIST = HOME + "/installed.txt"
TODAY = datetime.date.today().strftime("%Y-%m-%d")
PY = "python" if os.name == "nt" else "python3"     # what to type to run this again
LIBPATH = ("pid=$(grep -l '^SystemUI' /proc/[0-9]*/comm 2>/dev/null | awk 'NR==1' | sed 's#/proc/##; s#/comm##'); "
           "export LD_LIBRARY_PATH=$(sed 's/\\x00/\\n/g' /proc/$pid/environ | grep '^LD_LIBRARY_PATH=' | sed 's/^[^=]*=//'); ")

# name: (title, [(file under prebuilt/, place on the TV, is a program)], [folders to make], how to check it starts, what you add)
SYSTEMS = {
    "nes": ("NES (Nestopia)",
            [("nes/nesdfb", "/APPS/nes/nesdfb", 1), ("nes/NstDatabase.xml", "/APPS/nes/system/NstDatabase.xml", 0)],
            ["/APPS/nes/save", "/APPS/nes/system"], "usage",
            ["/APPS/nes/nes.zip            one ordinary zip of your .nes files",
             "run: ./nesdfb /APPS/nes 864000 play"]),
    "snes": ("Super Nintendo (Snes9x)",
             [("snes/snesdfb", "/APPS/snes/snesdfb", 1)],
             ["/APPS/snes/save"], "usage",
             ["/APPS/snes/snes.zip          one ordinary zip of your .sfc / .smc files",
              "run: ./snesdfb /APPS/snes 864000 play"]),
    "psx": ("PlayStation (PCSX-ReARMed)",
            [("psx/psxlist", "/APPS/psx/psxlist", 1)],
            ["/APPS/psx/games", "/APPS/psx/system", "/APPS/psx/save"], "usage",
            ["/APPS/psx/games/             your disc images (.chd recommended)",
             "/APPS/psx/system/scph1001.bin  your PlayStation BIOS",
             "run: ./psxlist /APPS/psx 864000 play"]),
    "doom": ("Doom (PrBoom)",
             [("doom/doomdfb", "/APPS/doom/doomdfb", 1), ("doom/prboom.wad", "/APPS/doom/prboom.wad", 0)],
             ["/APPS/doom/save"], "usage",
             ["/APPS/doom/doom.wad          your game file (DOOM.WAD, DOOM2.WAD ...; the free Freedoom works too)",
              "run: ./doomdfb /APPS/doom 864000 play"]),
    "gzdoom": ("GZDoom",
               [("gzdoom/gzdoom", "/APPS/gzdoom/gzdoom", 1),
                ("gzdoom/gzdoom.pk3", "/APPS/gzdoom/gzdoom.pk3", 0), ("gzdoom/game_support.pk3", "/APPS/gzdoom/game_support.pk3", 0),
                ("gzdoom/brightmaps.pk3", "/APPS/gzdoom/brightmaps.pk3", 0), ("gzdoom/lights.pk3", "/APPS/gzdoom/lights.pk3", 0),
                ("gzdoom/game_widescreen_gfx.pk3", "/APPS/gzdoom/game_widescreen_gfx.pk3", 0),
                ("gzdoom/fm_banks/GENMIDI.GS.wopl", "/APPS/gzdoom/fm_banks/GENMIDI.GS.wopl", 0),
                ("gzdoom/fm_banks/gs-by-papiezak-and-sneakernets.wopn", "/APPS/gzdoom/fm_banks/gs-by-papiezak-and-sneakernets.wopn", 0),
                ("gzdoom/autoexec.cfg", "/APPS/gzdoom/.config/gzdoom/autoexec.cfg", 0)],
               ["/APPS/gzdoom/fm_banks", "/APPS/gzdoom/.config/gzdoom"], "loads",
               ["/APPS/doom/doom.wad          your game file, the same one Doom uses: GZDoom needs one to start,",
                "                             and its Home tile starts it with this file",
                "run: ./gzdoom -iwad /APPS/doom/doom.wad"]),
    "dreamcast": ("Dreamcast and Naomi (Flycast)",
                  [("dreamcast/dclist", "/APPS/dreamcast/dclist", 1), ("dreamcast/flycast_libretro.so", "/APPS/dreamcast/flycast_libretro.so", 0)],
                  ["/APPS/dreamcast/dreamcast", "/APPS/dreamcast/naomi", "/APPS/dreamcast/system/dc", "/APPS/dreamcast/save"], "usage",
                  ["/APPS/dreamcast/dreamcast/<Game name>/   one folder per disc (.gdi and its tracks; or a .chd / .cdi)",
                   "/APPS/dreamcast/naomi/<set>.zip          arcade sets under their MAME names",
                   "/APPS/dreamcast/system/dc/dc_boot.bin    your Dreamcast BIOS (naomi.zip there too for arcade sets)",
                   "run: ./dclist /APPS/dreamcast 864000 play"]),
    "padsetup": ("Controller setup (to teach the games a pad other than the 8BitDo M30)",
                 [("padsetup/padsetup", "/APPS/vidaa-retro/padsetup", 1)],
                 [], "loads",
                 ["nothing of yours is needed",
                  "run: /APPS/vidaa-retro/padsetup     (or its Home tile): press the control you want for each button"]),
}
ORDER = ["nes", "snes", "psx", "doom", "gzdoom", "dreamcast", "padsetup"]

# Home-screen tiles. name: (tile id, title, folder of the tile's page, icon, the launcher's line for it)
TILES = {
    "nes": ("nes-native", "Nintendo NES", "/var/local/nes-native", "nes.png", "nes=Launcher-nes /APPS/nes 864000 play"),
    "snes": ("snes-native", "Super Nintendo", "/var/local/snes-native", "snes-native.png", "snes=Launcher-snes /APPS/snes 864000 play"),
    "psx": ("psx", "PlayStation", "/var/local/psx-launcher", "playstation.png", "psx=Launcher-psx /APPS/psx 864000 play"),
    "doom": ("doom", "Doom", "/var/local/doom", "doom.png", "doom=Launcher-doom /APPS/doom 864000 play"),
    "gzdoom": ("gzdoom", "GZDoom", "/var/local/gzdoom", "gzdoom.png", "gzdoom=Launcher-gzdoom -iwad /APPS/doom/doom.wad"),
    "dreamcast": ("dreamcast", "Dreamcast + Naomi", "/var/local/dreamcast", "dreamcast-naomi.png", "dreamcast=Launcher-dreamcast /APPS/dreamcast 864000 play"),
    "padsetup": ("padsetup", "Controller setup", "/var/local/padsetup", "padsetup.png", "padsetup=Launcher-padsetup"),
}
LAUNCHER = "/APPS/launcher"
APPINFO = "/APPS/websdk/Appinfo.json"           # the Home screen's list of tiles
PACKAGE = "/APPS/re.vidaa-app-launcher.ipk"     # the launcher's package, which the TV reinstalls at every start
TOOLS = [("../tvcheck/tvcheck.sh", HOME + "/tvcheck.sh", 0), ("tvcheck/tvbench", HOME + "/tvbench", 1)]


def stop(msg):
    print("\n" + msg)
    sys.exit(1)


def ask(question, default=True, yes=False):
    if yes:
        return default
    while True:
        try:
            a = input("%s [%s] " % (question, "Y/n" if default else "y/N")).strip().lower()
        except EOFError:                    # nobody there to answer: take the default
            print()
            return default
        if not a:
            return default
        if a in ("y", "yes"):
            return True
        if a in ("n", "no"):
            return False


def md5_of(path):
    h = hashlib.md5()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


class TV:
    """Runs commands on the TV and copies files to it, through ssh or plink."""

    def __init__(self, a):
        try:
            with open(a.key, "rb") as f:
                first = f.readline(64)
        except OSError as e:
            stop("The key file cannot be read: %s" % e)
        self.putty = first.startswith(b"PuTTY-User-Key-File")
        target = "%s@%s" % (a.user, a.tv)
        if self.putty:
            tool = shutil.which("plink")
            if not tool:
                stop("This is a PuTTY key (.ppk), which needs PuTTY's `plink` command, and plink was not found.\n"
                     "Install PuTTY (it includes plink), or export the key from PuTTYgen with\n"
                     "Conversions > Export OpenSSH key and give that file to --key instead.")
            self.base = [tool, "-batch", "-ssh", "-i", a.key, "-P", str(a.port)]
            if a.hostkey:
                self.base += ["-hostkey", a.hostkey]
            self.base.append(target)
        else:
            tool = shutil.which("ssh")
            if not tool:
                stop("The `ssh` command was not found. On Windows 10/11 add it in Settings > System >\n"
                     "Optional features > OpenSSH Client.")
            # accept-new: the TV's identity is remembered the first time and checked ever after,
            # the same as answering "yes" to ssh's own first-connection question.
            self.base = [tool, "-i", a.key, "-p", str(a.port), "-o", "BatchMode=yes", "-o", "ConnectTimeout=15",
                         "-o", "StrictHostKeyChecking=accept-new", target]
        self.kind = "plink (PuTTY key)" if self.putty else "ssh (OpenSSH key)"

    def run(self, command, data=None, timeout=300):
        try:
            if data is None:
                r = subprocess.run(self.base + [command], stdin=subprocess.DEVNULL, capture_output=True, timeout=timeout)
            else:
                r = subprocess.run(self.base + [command], input=data, capture_output=True, timeout=timeout)
        except subprocess.TimeoutExpired:
            return 124, "", "no answer within %d seconds" % timeout
        out = r.stdout.decode("utf-8", "replace")
        err = "\n".join(l for l in r.stderr.decode("utf-8", "replace").splitlines()
                        if "post-quantum" not in l and "store now, decrypt later" not in l and "may need to be upgraded" not in l)
        return r.returncode, out, err

    def put(self, local, remote, program):
        """Copies one file. Returns 'same', 'new' or 'replaced:<backup>'. The copy is checked before it takes the old file's place."""
        want = md5_of(local)
        rc, out, _ = self.run("md5sum '%s' 2>/dev/null" % remote)
        have = out.split()[0] if rc == 0 and out.split() else ""
        if have == want:
            return "same", want
        folder = remote.rsplit("/", 1)[0]
        with open(local, "rb") as f:
            data = f.read()
        rc, out, err = self.run("mkdir -p '%s' && cat > '%s.new' && md5sum '%s.new'" % (folder, remote, remote), data=data, timeout=1800)
        got = out.split()[0] if out.split() else ""
        if rc != 0 or got != want:
            self.run("rm -f '%s.new'" % remote)
            stop("Copying %s failed (%s). Nothing was replaced." % (remote, err.strip() or "the copy on the TV does not match"))
        backup = ""
        if have:
            backup = "%s.before-install-%s" % (remote, TODAY)
            self.run("[ -e '%s' ] || cp -p '%s' '%s'" % (backup, remote, backup))
        rc, _, err = self.run("%s mv '%s.new' '%s'" % ("chmod 755 '%s.new' &&" % remote if program else "", remote, remote))
        if rc != 0:
            stop("Could not put %s in place: %s" % (remote, err.strip()))
        return ("replaced:" + backup) if have else "new", want


def put_one(tv, local, remote):
    """--put: copies one of your own files (a games zip, a disc image, a BIOS) to the TV, of any size."""
    if not os.path.isfile(local):
        stop("Not a file: %s" % local)
    remote = remote.replace("\\", "/")
    if "/APPS/" in remote and not remote.startswith("/APPS/"):
        remote = remote[remote.index("/APPS/"):]   # Git Bash on Windows turns /APPS/x into C:/Program Files/Git/APPS/x
    if not remote.startswith("/APPS/") or ".." in remote or "'" in remote:
        stop("The place on the TV must be a path under /APPS/, for example /APPS/nes/nes.zip")
    if remote.endswith("/"):
        remote += os.path.basename(local)
    size = os.path.getsize(local)
    print("Copying %s (%.1f MB) to %s ..." % (local, size / 1048576.0, remote))
    want = md5_of(local)
    folder = remote.rsplit("/", 1)[0]
    with open(local, "rb") as f:           # streamed, so a large disc image is never held in memory
        r = subprocess.run(tv.base + ["mkdir -p '%s' && cat > '%s.part' && md5sum '%s.part'" % (folder, remote, remote)],
                           stdin=f, capture_output=True)
    out = r.stdout.decode("utf-8", "replace").split()
    if r.returncode != 0 or not out or out[0] != want:
        tv.run("rm -f '%s.part'" % remote)
        stop("The copy failed or does not match the original (is there room on the TV?). Nothing was replaced.")
    rc, _, err = tv.run("mv '%s.part' '%s'" % (remote, remote))
    if rc != 0:
        stop("Could not put the file in place: %s" % err.strip())
    print("Done, and checked: the copy on the TV is identical.")


def check(tv, yes):
    print("\n== 1. Is this TV the right kind? (reads only) ==")
    rc, out, err = tv.run("mkdir -p %s && echo ready" % HOME)
    if "ready" not in out:
        stop("Could not make the folder %s on the TV: %s" % (HOME, err.strip()))
    for local, remote, program in TOOLS:
        path = os.path.normpath(os.path.join(PRE, local))
        if not os.path.exists(path):
            stop("Missing from this copy of the repository: %s" % path)
        tv.put(path, remote, program)
    rc, out, err = tv.run("sh %s/tvcheck.sh" % HOME)
    print(out.rstrip())
    stops = sum(1 for l in out.splitlines() if l.startswith("STOP"))
    if stops:
        stop("The check found %d thing(s) that stop the ready-built programs from running here (the STOP lines).\n"
             "Nothing was installed. tvcheck/README.md says what each line means." % stops)
    print("\n-- trying the TV's screen, GPU and sound libraries, and timing the processor (nothing is shown) --")
    rc, out, err = tv.run(LIBPATH + "cd %s && ./tvbench probe" % HOME, timeout=120)
    lines = [l for l in out.splitlines() if l[:5] in ("ok   ", "DIFF ", "STOP ", "     ") or l.startswith(("processor", "VERDICT"))]
    print("\n".join(lines))
    if rc != 0 or not any(l.startswith("VERDICT: what the programs need is here") for l in lines):
        stop("The second check did not pass, so nothing was installed.\n"
             "The report is on the TV as %s/tvbench-report.txt." % HOME)
    free = None
    for l in lines:
        if "Storage" in l and "MB free" in l:
            try:
                free = int(l.split("/APPS,")[1].split("MB")[0])
            except (IndexError, ValueError):
                pass
    return free


def home_screen(tv, yes):
    print("\n== 2. Which Home screen does the TV run? ==")
    rc, out, _ = tv.run("n=0; for f in /APPS/pkgs/tv.vidaa.app.operationui/*/apps/launcher/js/app.js; do "
                        "[ -e \"$f\" ] && n=$((n + $(grep -c -i alvidaa \"$f\"))); done; echo lane3=$n; "
                        "[ -d /var/local/alvidaa ] && echo lane2=yes; "
                        "grep -l '^alvidaa-bridge' /proc/[0-9]*/comm 2>/dev/null | awk 'NR==1 {print \"bridge=yes\"}'")
    lane3 = any(l.startswith("lane3=") and l != "lane3=0" for l in out.splitlines())
    lane2 = "lane2=yes" in out or "bridge=yes" in out
    if lane3:
        print("alvidaa's own Home screen is installed in place of the stock one (its \"native Home\" lane).")
        print("That is the set-up these programs were made and tested on.")
        return
    if lane2:
        print("alvidaa's bridge is on this TV, with its Home shown as a web app over the stock Home screen.")
    else:
        print("This looks like the stock VIDAA Home screen (no sign of alvidaa's replacement Home).")
    print("""
  NOT TESTED: the programs share the TV's graphics layer with the Home screen. On the test TV,
  anything the TV draws while a game runs (the volume bar, for one) flashes over the game for a moment.
  The stock Home screen moves and reloads all the time, so it may flicker over the games or show
  through them. Nobody has tried it. The programs should still be safe to install and try.""")
    if not ask("Carry on anyway?", True, yes):
        stop("Stopped at your request. Nothing was installed.")


def benchmark(tv, yes, asked_for=False):
    print("\n== 3. The on-screen benchmark (optional) ==")
    print("It shows what the TV has, waits for OK on the remote (or a controller button), then runs about a")
    print("minute of tests on the TV's screen. Back leaves; Back five times quickly always closes it.")
    if not asked_for and not ask("Run it now, before choosing what to install?", False, yes):
        return
    print("Look at the TV and press OK on its remote to start the tests...")
    rc, out, err = tv.run(LIBPATH + "cd %s && ./tvbench" % HOME, timeout=900)
    shown = [l for l in out.splitlines() if l.startswith(("processor", "GPU fill", "sprites held", "steady 60", "estimate", "STOP", "VERDICT"))]
    print("\n".join(shown) if shown else out[-800:])


def choose(args, free):
    print("\n== 4. What to install ==")
    available = [n for n in ORDER if all(os.path.exists(os.path.join(PRE, f[0])) for f in SYSTEMS[n][1])]
    missing = [n for n in ORDER if n not in available]
    if missing:
        print("Not in this copy of the repository, so left out: " + ", ".join(missing))
    size = {n: sum(os.path.getsize(os.path.join(PRE, f[0])) for f in SYSTEMS[n][1]) / 1048576.0 for n in available}
    if args.systems:
        picked = [n.strip() for n in args.systems.split(",") if n.strip()]
        bad = [n for n in picked if n not in available]
        if bad:
            stop("Unknown or unavailable in --systems: %s (choose from %s)" % (", ".join(bad), ", ".join(available)))
    else:
        picked = list(available)
        while not args.yes:
            print()
            for i, n in enumerate(available, 1):
                print("  %d  [%s]  %-32s %5.1f MB" % (i, "x" if n in picked else " ", SYSTEMS[n][0], size[n]))
            total = sum(size[n] for n in picked)
            print("  Chosen: %.0f MB%s" % (total, "" if free is None else "   (the TV has %d MB free under /APPS, before your games)" % free))
            try:
                a = input("A number switches that one on or off; Enter goes on; q stops: ").strip().lower()
            except EOFError:                # nobody there to answer: go on with what is ticked
                a = ""
            if a == "":
                break
            if a == "q":
                stop("Stopped at your request. Nothing was installed.")
            for part in a.replace(",", " ").split():
                if part.isdigit() and 1 <= int(part) <= len(available):
                    n = available[int(part) - 1]
                    picked.remove(n) if n in picked else picked.append(n)
    picked = [n for n in available if n in picked]
    total = sum(size[n] for n in picked)
    if not picked:
        stop("Nothing chosen, so nothing was installed.")
    if free is not None and total + 20 > free:
        stop("That needs %.0f MB and the TV has %d MB free under /APPS. Choose less, or make room." % (total, free))
    return picked


def install(tv, picked, yes):
    print("\n== 5. Copying ==")
    print("To the TV: " + ", ".join(SYSTEMS[n][0] for n in picked))
    print("Anything already there is kept beside the new file as <name>.before-install-%s." % TODAY)
    if not ask("Copy them now?", True, yes):
        stop("Stopped at your request. Nothing was installed.")
    records = []
    for n in picked:
        title, files, folders, test, notes = SYSTEMS[n]
        print("\n%s" % title)
        for local, remote, program in files:
            what, md5 = tv.put(os.path.join(PRE, local), remote, program)
            backup = what[9:] if what.startswith("replaced:") else ""
            print("  %-9s %s%s" % ("same" if what == "same" else "copied", remote, "   (old one kept as %s)" % backup.rsplit("/", 1)[1] if backup else ""))
            if what != "same":
                records.append("file\t%s\t%s\t%s" % (remote, md5, backup or "-"))
            # a TV that already has Home tiles starts its own copy of each program: keep that one in step
            if program:
                twin = "/APPS/launcher/bin/Launcher-" + n
                rc, out, _ = tv.run("[ -e '%s' ] && md5sum '%s'" % (twin, twin))
                if rc == 0 and out.split() and out.split()[0] != md5:
                    if ask("  A Home tile on this TV starts its own copy (%s). Update that copy too?" % twin, True, yes):
                        what2, md5b = tv.put(os.path.join(PRE, local), twin, 1)
                        backup2 = what2[9:] if what2.startswith("replaced:") else ""
                        records.append("file\t%s\t%s\t%s" % (twin, md5b, backup2 or "-"))
                        print("  copied    %s" % twin)
        made = []
        for folder in folders:
            rc, out, _ = tv.run("[ -d '%s' ] && echo there || { mkdir -p '%s' && echo made; }" % (folder, folder))
            if "made" in out:
                made.append(folder)
                records.append("dir\t%s" % folder)
        if made:
            print("  folders made: " + ", ".join(made))
    if records:
        text = "".join(r + "\n" for r in records)
        tv.run("cat >> %s" % LIST, data=("# %s\n" % TODAY + text).encode("utf-8"))
    return records


def starts(tv, picked):
    print("\n== 6. Does each program start? (nothing is shown on the TV) ==")
    bad = 0
    for n in picked:
        title, files, folders, test, notes = SYSTEMS[n]
        program = [f[1] for f in files if f[2]][0]
        folder, name = program.rsplit("/", 1)
        if test == "usage":      # started with nothing to do, each program says how it is used and leaves
            rc, out, err = tv.run(LIBPATH + "cd '%s' && ./%s 2>&1" % (folder, name), timeout=60)
            good = "usage:" in out
        else:                    # ask the system's loader whether every library the program needs is there
            rc, out, err = tv.run(LIBPATH + "cd '%s' && /lib/ld-linux-armhf.so.3 --list ./%s 2>&1" % (folder, name), timeout=60)
            good = rc == 0 and "not found" not in out and "libc.so" in out
        print("  %-4s %s" % ("ok" if good else "FAIL", title))
        if not good:
            bad += 1
            print("       " + "\n       ".join((out + err).strip().splitlines()[-4:]))
    return bad


def games(picked):
    print("\n== 7. Your own files ==")
    print("Nothing here is a game. Copy your own files to the TV (GAMES.md has the details):")
    for n in picked:
        title, files, folders, test, notes = SYSTEMS[n]
        print("\n%s" % title)
        for line in notes:
            print("  " + line)
    print("""
To start a program by hand, over SSH on the TV:
  pid=$(grep -l "^SystemUI" /proc/[0-9]*/comm | head -1 | sed 's#/proc/##; s#/comm##')
  export LD_LIBRARY_PATH=$(sed 's/\\x00/\\n/g' /proc/$pid/environ | grep '^LD_LIBRARY_PATH=' | sed 's/^[^=]*=//')
  cd /APPS/<folder> && <the "run:" line above>
In a game, Select + Start on the controller leaves. With Home-screen tiles installed, A on the
controller chooses a tile and B goes back.
To copy one of your files to the TV:  %s installer/install.py --put nes.zip /APPS/nes/nes.zip
To take everything off again:        %s installer/install.py --uninstall
(Both remember your TV and key from this run.)""" % (PY, PY))


def typed_path(text):
    """A path as people give it: perhaps in quotes, and from a Linux or macOS terminal perhaps with spaces escaped."""
    text = text.strip()
    if len(text) >= 2 and text[0] == text[-1] and text[0] in "'\"":
        text = text[1:-1]
    elif os.name != "nt":
        text = text.replace("\\ ", " ")
    return os.path.expanduser(text)


def find_beside(folder, name):
    """A file named in a .cue, wherever the letter case differs (it matters on Linux, not on Windows)."""
    name = os.path.basename(name.replace("\\", "/"))
    path = os.path.join(folder, name)
    if os.path.isfile(path):
        return path
    try:
        for x in os.listdir(folder):
            if x.lower() == name.lower() and os.path.isfile(os.path.join(folder, x)):
                return os.path.join(folder, x)
    except OSError:
        pass
    return None


GAMES_ROOT = os.environ.get("VIDAA_RETRO_GAMES_ROOT", "/APPS")     # a test can point this somewhere harmless under /APPS
ROM_KINDS = {"nes": (".nes", ".fds"), "snes": (".sfc", ".smc")}
GAME_QUESTIONS = {
    "nes": "NES games: a folder of .nes files (or zips of them), or one zip holding them all",
    "snes": "Super Nintendo games: a folder of .sfc / .smc files (or zips of them), or one zip holding them all",
    "psx": "PlayStation: a folder with your disc images (.chd, or .cue with its .bin) and, if it is there, scph1001.bin",
    "doom": "Doom and GZDoom: your game file (DOOM.WAD, DOOM2.WAD ...; the free Freedoom works too) or a folder of them",
    "dreamcast": "Dreamcast and Naomi: a folder with your discs (one folder per .gdi disc, or .chd / .cdi files), arcade zips, and the BIOS files",
}


def stream_put(tv, local, remote):
    """One file of any size, to a .part name, checked, then moved into place. Returns 'same' or 'copied'."""
    size = os.path.getsize(local)
    rc, out, _ = tv.run("ls -ln '%s' 2>/dev/null | awk '{print $5}'" % remote)
    want = None
    if out.strip() == str(size):                       # same size already there: compare properly before skipping
        want = md5_of(local)
        rc, out, _ = tv.run("md5sum '%s'" % remote, timeout=1800)
        if out.split() and out.split()[0] == want:
            return "same"
    want = want or md5_of(local)
    folder = remote.rsplit("/", 1)[0]
    with open(local, "rb") as f:
        r = subprocess.run(tv.base + ["mkdir -p '%s' && cat > '%s.part' && md5sum '%s.part'" % (folder, remote, remote)], stdin=f, capture_output=True)
    out = r.stdout.decode("utf-8", "replace").split()
    if r.returncode != 0 or not out or out[0] != want:
        tv.run("rm -f '%s.part'" % remote)
        stop("Copying %s failed or the copy does not match (is the TV full?). Nothing was replaced." % os.path.basename(local))
    rc, _, err = tv.run("mv '%s.part' '%s'" % (remote, remote))
    if rc != 0:
        stop("Could not put %s in place: %s" % (remote, err.strip()))
    return "copied"


def safe_name(name):
    """A file name that is safe inside the single quotes of a command on the TV."""
    return name.replace("'", "").replace("\\", "").replace("/", "")


def one_zip(source, kinds, label):
    """NES and SNES: the program reads one ordinary zip. Returns (path of a zip to send, how many games, is it a temporary file)."""
    import tempfile
    import zipfile
    if os.path.isfile(source):
        if not source.lower().endswith(".zip"):
            stop("%s: give a folder, or one zip that holds the games." % label)
        try:
            with zipfile.ZipFile(source) as z:
                infos = z.infolist()
        except zipfile.BadZipFile:
            stop("%s is not a zip the installer can read." % source)
        roms = [i for i in infos if i.filename.lower().endswith(kinds)]
        if roms and len(infos) < 65535 and os.path.getsize(source) < 4 * 1024 ** 3 and \
           all(i.compress_type in (zipfile.ZIP_STORED, zipfile.ZIP_DEFLATED) for i in roms):
            return source, len(roms), False                 # already the kind of zip the program reads
        if not roms:
            stop("No %s files were found inside %s." % (" / ".join(kinds), source))
        source_files = [("zip", source, i.filename) for i in roms]     # wrong kind of zip: repack it
    else:
        source_files = []
        for folder, _, names in os.walk(source):
            for name in sorted(names):
                path = os.path.join(folder, name)
                if name.lower().endswith(kinds):
                    source_files.append(("file", path, name))
                elif name.lower().endswith(".zip"):          # a collection kept as one zip per game
                    try:
                        with zipfile.ZipFile(path) as z:
                            source_files += [("zip", path, i.filename) for i in z.infolist() if i.filename.lower().endswith(kinds)]
                    except (zipfile.BadZipFile, OSError):
                        pass
        if not source_files:
            stop("No %s files (loose or inside zips) were found under %s." % (" / ".join(kinds), source))
    if len(source_files) >= 65535:
        stop("%d games is more than one zip of the kind the program reads can hold (65,534)." % len(source_files))
    print("  making one zip of %d games on this PC (your files are only read)..." % len(source_files))
    tmp = tempfile.NamedTemporaryFile(prefix="vidaa-retro-", suffix=".zip", delete=False)
    tmp.close()
    seen, opened = set(), {}
    with zipfile.ZipFile(tmp.name, "w", zipfile.ZIP_DEFLATED, allowZip64=False) as out:
        for kind, path, name in source_files:
            base = os.path.basename(name.replace("\\", "/"))
            if base.lower() in seen:
                continue
            seen.add(base.lower())
            if kind == "file":
                info = zipfile.ZipInfo(base, date_time=(1980, 1, 1, 0, 0, 0))
                info.compress_type = zipfile.ZIP_DEFLATED
                with open(path, "rb") as f:
                    out.writestr(info, f.read())
            else:
                if path not in opened:
                    for z in opened.values():
                        z.close()
                    opened.clear()
                    opened[path] = zipfile.ZipFile(path)
                info = zipfile.ZipInfo(base, date_time=(1980, 1, 1, 0, 0, 0))
                info.compress_type = zipfile.ZIP_DEFLATED
                out.writestr(info, opened[path].read(name))
    for z in opened.values():
        z.close()
    return tmp.name, len(seen), True


def plan_games(n, source):
    """Works out what would be copied where. Returns a list of (file on the PC, place on the TV, note)."""
    root = GAMES_ROOT
    jobs = []
    if n in ROM_KINDS:
        return None                                          # handled by one_zip
    files = [source] if os.path.isfile(source) else [os.path.join(f, x) for f, _, names in os.walk(source) for x in sorted(names)]
    if n == "psx":
        cues = [p for p in files if p.lower().endswith(".cue")]
        used = set()
        for cue in cues:                                     # a .cue disc goes in a folder of its own, with the files it names
            folder = safe_name(os.path.splitext(os.path.basename(cue))[0])
            here = os.path.dirname(cue)
            try:
                named = [l.split('"')[1] for l in open(cue, encoding="utf-8", errors="replace") if l.strip().upper().startswith("FILE") and l.count('"') >= 2]
            except OSError:
                named = []
            for part in [os.path.basename(cue)] + named:
                path = find_beside(here, part)
                if path:
                    jobs.append((path, "%s/psx/games/%s/%s" % (root, folder, safe_name(os.path.basename(part.replace("\\", "/")))), "disc"))
                    used.add(os.path.normcase(path))
                else:
                    print("  note: %s names a file that is not beside it: %s" % (os.path.basename(cue), part))
        for p in files:
            low = p.lower()
            if os.path.normcase(p) in used:
                continue
            if low.endswith((".chd", ".pbp", ".m3u")):
                jobs.append((p, "%s/psx/games/%s" % (root, safe_name(os.path.basename(p))), "disc"))
            elif os.path.basename(low) == "scph1001.bin":
                jobs.append((p, "%s/psx/system/scph1001.bin" % root, "BIOS"))
    elif n == "doom":
        wads = [p for p in files if p.lower().endswith(".wad")]
        for p in wads:
            name = safe_name(os.path.basename(p)).lower()
            if len(wads) == 1 and name != "prboom.wad":
                name = "doom.wad"                            # the one game file: under the name both Doom programs look for
            if name != "prboom.wad":
                jobs.append((p, "%s/doom/%s" % (root, name), "game file"))
        if len(wads) > 1 and not any(j[1].endswith("/doom.wad") for j in jobs):
            print("  note: none of these is named doom.wad, which is the one both Doom programs start with.\n"
                  "        Give the one you want by itself to have it stored as doom.wad (the others can stay).")
    elif n == "dreamcast":
        used = set()
        for p in files:                                      # a .gdi disc is a folder: the .gdi and every track beside it
            if p.lower().endswith(".gdi"):
                here = os.path.dirname(p)
                folder = safe_name(os.path.basename(here)) or safe_name(os.path.splitext(os.path.basename(p))[0])
                for x in sorted(os.listdir(here)):
                    path = os.path.join(here, x)
                    if os.path.isfile(path):
                        jobs.append((path, "%s/dreamcast/dreamcast/%s/%s" % (root, folder, safe_name(x)), "disc"))
                        used.add(os.path.normcase(path))
        for p in files:
            low, base = p.lower(), os.path.basename(p).lower()
            if os.path.normcase(p) in used:
                continue
            if base in ("dc_boot.bin", "dc_flash.bin", "naomi.zip"):
                jobs.append((p, "%s/dreamcast/system/dc/%s" % (root, base), "BIOS"))
            elif low.endswith((".chd", ".cdi")):
                jobs.append((p, "%s/dreamcast/dreamcast/%s" % (root, safe_name(os.path.basename(p))), "disc"))
            elif low.endswith(".zip"):
                jobs.append((p, "%s/dreamcast/naomi/%s" % (root, safe_name(os.path.basename(p))), "arcade set"))
            elif base == "names.txt":
                jobs.append((p, "%s/dreamcast/naomi/names.txt" % root, "arcade names"))
    return jobs


def copy_games(tv, picked, args, free):
    """Asks where the owner's own files are, for each system installed, and copies them to their places."""
    print("\n== 8. Copying your own games (optional) ==")
    given = {}
    for item in args.games or []:
        if "=" not in item or item.split("=", 1)[0] not in GAME_QUESTIONS:
            stop("--games wants SYSTEM=PATH, with SYSTEM one of: " + ", ".join(GAME_QUESTIONS))
        given[item.split("=", 1)[0]] = item.split("=", 1)[1]
    later = "%s installer/install.py --copy-games      (it remembers your TV and key)" % PY
    if args.yes and not given:
        print("Left out. To have this script copy them later:  " + later)
        return
    if not given:
        print("The script can copy your own game files to the right places on the TV: for each system you say")
        print("where they are on this PC. Your files are only read, never changed.")
        if not ask("Copy games now?", True):
            print("\nSkipped. Where each system looks for its files:")
            for n in picked:
                print("  %s" % SYSTEMS[n][0])
                for line in SYSTEMS[n][4]:
                    if not line.startswith("run:"):
                        print("      " + line)
            print("\nCopy them yourself (GAMES.md has the details; the TV has no scp, so use --put or ssh),")
            print("or have this script do it whenever you like:")
            print("  " + later)
            return
        print("Press Enter at any question to leave that system out.")
    wanted = [n for n in picked if n in GAME_QUESTIONS]
    if "gzdoom" in picked and "doom" not in wanted:      # GZDoom alone still needs a game file, in Doom's place
        wanted.append("doom")
    for n in wanted:
        if given:
            source = given.get(n, "")
        else:
            print("\n%s" % GAME_QUESTIONS[n])
            try:
                source = input("  Where? ")
            except EOFError:
                source = ""
        if not source:
            continue
        source = typed_path(source)
        if not os.path.exists(source):
            print("  Not found: %s (left out)" % source)
            continue
        temporary = None
        if n in ROM_KINDS:
            path, count, is_temp = one_zip(source, ROM_KINDS[n], SYSTEMS[n][0])
            temporary = path if is_temp else None
            jobs = [(path, "%s/%s/%s.zip" % (GAMES_ROOT, n, n), "%d games" % count)]
            if n == "nes" and os.path.isdir(source):
                for folder, _, names in os.walk(source):
                    for x in names:
                        if x.lower() == "disksys.rom":
                            jobs.append((os.path.join(folder, x), "%s/nes/system/disksys.rom" % GAMES_ROOT, "Disk System BIOS"))
        else:
            jobs = plan_games(n, source)
        try:
            if not jobs:
                print("  Nothing for %s was found there." % SYSTEMS[n][0])
                continue
            total = sum(os.path.getsize(j[0]) for j in jobs) / 1048576.0
            kinds = {}
            for j in jobs:
                kinds[j[2]] = kinds.get(j[2], 0) + 1
            print("  Found: " + ", ".join("%s%s" % (("%d x " % c) if not k[0].isdigit() else "", k) for k, c in kinds.items())
                  + "; %.0f MB in %d file%s" % (total, len(jobs), "" if len(jobs) == 1 else "s"))
            if free is not None and total + 20 > free:
                print("  That is more than the %d MB free on the TV, so it is left out." % free)
                continue
            if not given and not ask("  Copy to the TV now?", True):
                continue
            copied = 0
            for i, (local, remote, note) in enumerate(jobs, 1):
                mb = os.path.getsize(local) / 1048576.0
                print("  %d/%d  %s  (%.0f MB) ..." % (i, len(jobs), remote, mb), end=" ", flush=True)
                what = stream_put(tv, local, remote)
                print("already there" if what == "same" else "done")
                if what != "same":
                    copied += mb
            if free is not None:
                free -= int(copied)
        finally:
            if temporary:
                try:
                    os.remove(temporary)
                except OSError:
                    pass
    print("\nGames copied this way are yours to manage: --uninstall does not remove them.")
    print("To add more later, run this step by itself:  " + later)


def edit_in_place(tv, path, new_bytes, label):
    """Replaces a file's contents without changing who owns it. Keeps one dated copy of the old contents."""
    backup = "%s.before-install-%s" % (path, TODAY)
    rc, out, err = tv.run("[ -e '%s' ] || cp -p '%s' '%s'; cat > '%s.tmp-install' && md5sum '%s.tmp-install'" % (backup, path, backup, path, path), data=new_bytes)
    got = out.split()[0] if out.split() else ""
    if rc != 0 or got != hashlib.md5(new_bytes).hexdigest():
        tv.run("rm -f '%s.tmp-install'" % path)
        stop("Could not prepare the new %s (%s). Nothing was changed." % (label, err.strip() or "the copy does not match"))
    rc, out, err = tv.run("cat '%s.tmp-install' > '%s' && rm -f '%s.tmp-install' && md5sum '%s'" % (path, path, path, path))
    if rc != 0 or not out.split() or out.split()[0] != got:
        stop("Writing %s failed: %s\nThe old one is kept as %s." % (path, err.strip(), backup))
    return backup


def tiles(tv, picked, args):
    """Home-screen tiles: the launcher service, one page and one tile for each installed system."""
    import base64
    import json
    import secrets
    print("\n== 9. Home-screen tiles (optional) ==")
    rc, out, _ = tv.run(
        "grep -l '^vidaa-app-launc' /proc/[0-9]*/comm 2>/dev/null | awk 'NR==1 {print \"running=yes\"}'; "
        "for d in /APPS/pkgs/tv.vidaa.jsservice.basic/*/services; do [ -e \"$d/serviceList.json\" ] && echo \"services=$d\"; done; "
        "[ -e /var/run/superwatch_socket ] && echo socket=yes; [ -e '%s' ] && echo appinfo=yes; "
        "[ -d '%s/re_sshd' ] 2>/dev/null; for d in /APPS/pkgs/tv.vidaa.jsservice.basic/*/services/re_sshd; do [ -d \"$d\" ] && echo resshd=yes; done; "
        "for p in /proc/[0-9]*; do c=$(cat $p/comm 2>/dev/null); case \"$c\" in Launcher-*) echo game=yes;; esac; done"
        % (APPINFO, LAUNCHER))
    facts = dict(l.split("=", 1) for l in out.splitlines() if "=" in l)
    running = facts.get("running") == "yes"
    services = facts.get("services", "")
    if "appinfo" not in facts or not (running or (services and "socket" in facts and "resshd" in facts)):
        print("Tiles are started by a small launcher service, which needs the kind of root set-up the test TV has")
        print("(the Home screen's tile list at %s, JavaScript services with a re_sshd service among" % APPINFO)
        print("them, and the package installer's socket). This TV does not show all of those, so tiles are left out.")
        print("The programs are installed all the same; start them over SSH as shown above.")
        return
    print("A tile is a small page on the TV that asks a launcher service to start a program. This step:")
    print("  - %s the launcher service (it listens on the TV itself only, and starts only the programs listed)"
          % ("updates" if running else "installs"))
    print("  - gives this TV its own launcher token, kept in %s/token" % LAUNCHER)
    print("  - adds a tile and a page for: " + ", ".join(TILES[n][1] for n in picked if n in TILES))
    print("  - changes the Home screen's tile list (%s); the old list is kept beside it" % APPINFO)
    if not running:
        print("  - adds the launcher to the TV's start-up services (%s/serviceList.json); the old list is kept" % services)
    print("New tiles show after the TV has been restarted.")
    want = args.tiles if args.tiles is not None else (False if args.yes else ask("Add the tiles?", True))
    if not want:
        print("Tiles left out.")
        return
    if "game" in facts:
        stop("A program started from a tile is running on the TV. Leave it (Select + Start), then run this again.")
    records = []

    def put(local, remote, program=0):
        what, md5 = tv.put(local, remote, program)
        if what != "same":
            records.append("file\t%s\t%s\t%s" % (remote, md5, what[9:] if what.startswith("replaced:") else "-"))
        return what

    # 1. the launcher itself, and the package the TV reinstalls it from at every start
    share = os.path.join(PRE, "launcher")
    for name in ("vidaa-app-launcher", "re.vidaa-app-launcher.ipk"):
        if not os.path.exists(os.path.join(share, name)):
            stop("Missing from this copy of the repository: prebuilt/launcher/%s" % name)
    tv.run("mkdir -p %s/bin" % LAUNCHER)
    changed = put(os.path.join(share, "vidaa-app-launcher"), LAUNCHER + "/vidaa-app-launcher", 1) != "same"
    put(os.path.join(share, "re.vidaa-app-launcher.ipk"), PACKAGE)

    # 2. this TV's token: kept if there is a usable one, made here otherwise. It is never shown.
    rc, out, _ = tv.run("cat %s/token 2>/dev/null" % LAUNCHER)
    token = out.strip().splitlines()[0] if out.strip() else ""
    if not (16 <= len(token) <= 60 and token.isalnum()):
        token = secrets.token_hex(16)
        rc, _, err = tv.run("cat > %s/token.new && chmod 600 %s/token.new && mv %s/token.new %s/token" % ((LAUNCHER,) * 4), data=(token + "\n").encode())
        if rc != 0:
            stop("Could not write the launcher's token: %s" % err.strip())
        records.append("file\t%s/token\t-\t-" % LAUNCHER)
        print("  a new token was made for this TV")
    else:
        print("  the TV's existing token is kept")

    # 3. the launcher's list of programs: other people's lines stay, ours are added or brought up to date
    rc, out, _ = tv.run("cat %s/allowlist 2>/dev/null" % LAUNCHER)
    keys = {TILES[n][4].split("=")[0]: TILES[n][4] for n in picked if n in TILES}
    lines = [l for l in out.splitlines() if l.split("=")[0].strip() not in keys]
    lines += [keys[k] for k in keys]
    new = ("\n".join(lines) + "\n").encode()
    if new != (out if out.endswith("\n") else out + "\n").encode():
        tv.run("[ -e %s/allowlist ] && cp -p %s/allowlist %s/allowlist.before-install-%s; true" % (LAUNCHER, LAUNCHER, LAUNCHER, TODAY))
        rc, _, err = tv.run("cat > %s/allowlist.new && chmod 644 %s/allowlist.new && mv %s/allowlist.new %s/allowlist" % ((LAUNCHER,) * 4), data=new)
        if rc != 0:
            stop("Could not write the launcher's list of programs: %s" % err.strip())
    for k in keys:
        records.append("allow\t%s" % k)

    # 4. each tile starts its own copy of its program, in the launcher's folder. A hard link is used
    #    where the TV allows it, so that the program is not stored twice.
    def twin(source, name):
        target = "%s/bin/%s" % (LAUNCHER, name)
        rc, out, _ = tv.run("a=$(md5sum '%s' | awk '{print $1}'); b=$(md5sum '%s' 2>/dev/null | awk '{print $1}'); [ \"$a\" = \"$b\" ] && echo same || "
                            "{ [ -e '%s' ] && cp -p '%s' '%s.before-install-%s'; rm -f '%s'; ln '%s' '%s' 2>/dev/null || cp -p '%s' '%s'; echo made; }; md5sum '%s'"
                            % (source, target, target, target, target, TODAY, target, source, target, source, target, target))
        if "made" in out:
            records.append("file\t%s\t%s\t-" % (target, out.split()[-2] if len(out.split()) >= 2 else "-"))

    for n in picked:
        if n not in TILES:
            continue
        program = [f[1] for f in SYSTEMS[n][1] if f[2]][0]
        twin(program, "Launcher-" + n)
        if n == "dreamcast":                    # the emulator itself must sit beside the program that loads it
            twin("/APPS/dreamcast/flycast_libretro.so", "flycast_libretro.so")
        if n == "gzdoom":                       # started from the launcher's folder, GZDoom looks for its data here
            rc, out, _ = tv.run("[ -d /APPS/gzdoom/.config/gzdoom/fm_banks ] || { mkdir -p /APPS/gzdoom/.config/gzdoom/fm_banks && echo dir; }; "
                                "cd /APPS/gzdoom && for f in *.pk3 fm_banks/*; do [ -e \".config/gzdoom/$f\" ] || "
                                "{ ln \"$f\" \".config/gzdoom/$f\" 2>/dev/null || cp -p \"$f\" \".config/gzdoom/$f\"; "
                                "echo \"made $(md5sum \".config/gzdoom/$f\" | awk '{print $1}') $f\"; }; done")
            for l in out.splitlines():      # listed, so that --uninstall takes these copies off again too
                if l == "dir":
                    records.append("dir\t/APPS/gzdoom/.config/gzdoom/fm_banks")
                elif l.startswith("made ") and len(l.split(" ", 2)) == 3:
                    records.append("file\t/APPS/gzdoom/.config/gzdoom/%s\t%s\t-" % (l.split(" ", 2)[2], l.split(" ", 2)[1]))

    # 5. each tile's page
    template = open(os.path.join(HERE, "tile.html"), encoding="utf-8").read()
    for n in picked:
        if n not in TILES:
            continue
        tid, title, folder, icon, line = TILES[n]
        page = template.replace("@TOKEN@", token).replace("@TITLE@", title).replace("@KEY@", line.split("=")[0]).encode("utf-8")
        rc, out, _ = tv.run("md5sum '%s/index.html' 2>/dev/null" % folder)
        if not out.split() or out.split()[0] != hashlib.md5(page).hexdigest():
            had = bool(out.split())
            if had:
                tv.run("[ -e '%s/index.html.before-install-%s' ] || cp -p '%s/index.html' '%s/index.html.before-install-%s'" % (folder, TODAY, folder, folder, TODAY))
            rc, _, err = tv.run("mkdir -p '%s' && cat > '%s/index.html.new' && chmod 644 '%s/index.html.new' && mv '%s/index.html.new' '%s/index.html'" % ((folder,) * 5), data=page)
            if rc != 0:
                stop("Could not write the tile page %s: %s" % (folder, err.strip()))
            records.append("file\t%s/index.html\t%s\t%s" % (folder, hashlib.md5(page).hexdigest(), ("%s/index.html.before-install-%s" % (folder, TODAY)) if had else "-"))

    # 6. the Home screen's list of tiles
    rc, out, err = tv.run("cat '%s'" % APPINFO)
    try:
        info = json.loads(out)
        entries = info["AppInfo"]
    except (ValueError, KeyError, TypeError):
        stop("The Home screen's tile list (%s) is not in the form expected, so it was left alone.\n"
             "The launcher and the tile pages are in place; the tiles themselves were not added." % APPINFO)
    before = json.dumps(info, sort_keys=True)
    for n in picked:
        if n not in TILES:
            continue
        tid, title, folder, icon, line = TILES[n]
        picture = base64.b64encode(open(os.path.join(REPO, "launcher-tiles", "icons", icon), "rb").read()).decode("ascii")
        entry = {"Title": title, "StoreType": "hisense", "mediaId": tid, "Id": tid, "Image": "data:image/png;base64," + picture,
                 "URL": "file://%s/index.html" % folder, "configUrlDownload": 0, "configUrl": ""}
        for i, e in enumerate(entries):
            if isinstance(e, dict) and e.get("Id") == tid:
                entries[i] = entry
                break
        else:
            entries.append(entry)
        records.append("tile\t%s" % tid)
    if json.dumps(info, sort_keys=True) != before:
        kept = edit_in_place(tv, APPINFO, json.dumps(info, ensure_ascii=False, separators=(",", ":")).encode("utf-8"), "tile list")
        print("  tile list updated (the old one is kept as %s)" % kept.rsplit("/", 1)[1])
    else:
        print("  the tile list already has these tiles")

    # 7. start-up: a small service that has the TV reinstall the launcher's package each time it starts
    if services:
        folder = services + "/vidaa_app_launcher"
        boot = os.path.join(REPO, "vidaa-app-launcher", "boot-service")
        for name in ("index.js", "package.json"):
            data = open(os.path.join(boot, name), "rb").read().replace(b"\r\n", b"\n")
            rc, out, _ = tv.run("md5sum '%s/%s' 2>/dev/null" % (folder, name))
            if not out.split() or out.split()[0] != hashlib.md5(data).hexdigest():
                rc, _, err = tv.run("mkdir -p '%s' && cat > '%s/%s' && chown 314:314 '%s' '%s/%s' && chmod 750 '%s' && chmod 640 '%s/%s'"
                                    % (folder, folder, name, folder, folder, name, folder, folder, name), data=data)
                if rc != 0:
                    stop("Could not install the start-up service file %s: %s" % (name, err.strip()))
                records.append("file\t%s/%s\t%s\t-" % (folder, name, hashlib.md5(data).hexdigest()))
        rc, out, _ = tv.run("cat '%s/serviceList.json'" % services)
        try:
            listed = json.loads(out)
            ids = [e.get("id") for e in listed]
        except (ValueError, AttributeError, TypeError):
            stop("The TV's list of start-up services is not in the form expected, so it was left alone.\n"
                 "The tiles are added but the launcher will not start by itself after a restart.")
        if "vidaa_app_launcher" not in ids:
            entry = {"id": "vidaa_app_launcher", "autoStart": True, "isKeepAlive": False}
            # before re_sshd: on the test TV, services listed after it never started
            listed.insert(ids.index("re_sshd") if "re_sshd" in ids else len(listed), entry)
            kept = edit_in_place(tv, services + "/serviceList.json", (json.dumps(listed, indent=4) + "\n").encode(), "list of start-up services")
            records.append("service\t%s/serviceList.json" % services)
            print("  launcher added to the start-up services (the old list is kept as %s)" % kept.rsplit("/", 1)[1])

    # 8. the launcher running now is replaced by the new one, so that it uses the token file
    if changed or not running:
        tv.run("for p in /proc/[0-9]*; do [ \"$(cat $p/comm 2>/dev/null)\" = 'vidaa-app-launc' ] && kill ${p#/proc/}; done; sleep 1; %s/vidaa-app-launcher; sleep 1" % LAUNCHER, timeout=40)
    rc, out, _ = tv.run("grep -l '^vidaa-app-launc' /proc/[0-9]*/comm 2>/dev/null | awk 'NR==1 {print \"up\"}'; grep -i ':1F48 ' /proc/net/tcp | awk 'NR==1 {print \"listening\"}'")
    print("  launcher service: %s" % ("running and listening" if "up" in out and "listening" in out else "NOT RUNNING: see /var/local/vidaa-app-launcher.log on the TV"))
    if records:
        tv.run("cat >> %s" % LIST, data=("# %s tiles\n" % TODAY + "".join(r + "\n" for r in records)).encode("utf-8"))
    print("\nThe tiles show on the Home screen after the TV has been restarted (its tile list is read at start-up).")
    if not args.yes and ask("Restart the TV now?", False):
        tv.run("reboot", timeout=20)
        print("The TV is restarting. Give it a couple of minutes.")
    else:
        print("Restart it when it suits you (switch it off at the wall for a few seconds, or `reboot` over SSH).")


def remove_tiles(tv, rows):
    """Takes our tiles back out of the Home screen's list, our lines out of the launcher's list, and the launcher out of the start-up services if this script put it there."""
    import json
    tile_ids = [r[1] for r in rows if r[0] == "tile" and len(r) >= 2]
    keys = [r[1] for r in rows if r[0] == "allow" and len(r) >= 2]
    if tile_ids:
        rc, out, _ = tv.run("cat '%s'" % APPINFO)
        try:
            info = json.loads(out)
            kept_entries = [e for e in info["AppInfo"] if not (isinstance(e, dict) and e.get("Id") in tile_ids)]
            if len(kept_entries) != len(info["AppInfo"]):
                info["AppInfo"] = kept_entries
                edit_in_place(tv, APPINFO, json.dumps(info, ensure_ascii=False, separators=(",", ":")).encode("utf-8"), "tile list")
                print("  tiles removed from the Home screen's list: " + ", ".join(sorted(set(tile_ids))))
        except (ValueError, KeyError, TypeError):
            print("  the Home screen's tile list could not be read, so the tiles were left in it")
    if keys:
        rc, out, _ = tv.run("cat %s/allowlist 2>/dev/null" % LAUNCHER)
        lines = [l for l in out.splitlines() if l.split("=")[0].strip() not in keys]
        tv.run("cat > %s/allowlist.new && chmod 644 %s/allowlist.new && mv %s/allowlist.new %s/allowlist" % ((LAUNCHER,) * 4), data=("\n".join(lines) + "\n").encode())
        print("  lines removed from the launcher's list: " + ", ".join(sorted(set(keys))))
    for path in sorted(set(r[1] for r in rows if r[0] == "service" and len(r) >= 2)):
        rc, out, _ = tv.run("cat '%s'" % path)
        try:
            listed = json.loads(out)
            kept_services = [e for e in listed if e.get("id") != "vidaa_app_launcher"]
            if len(kept_services) != len(listed):
                edit_in_place(tv, path, (json.dumps(kept_services, indent=4) + chr(10)).encode(), "list of start-up services")
                print("  launcher taken out of the TV's start-up services")
        except (ValueError, AttributeError, TypeError):
            print("  the list of start-up services could not be read, so the launcher's entry was left in it")
    if tile_ids or keys:
        print("  The launcher's own files are handled like the others below: removed if this script put them there,")
        print("  put back if it replaced older ones. The tiles go from the Home screen at the TV's next restart,")
        print("  and a launcher that is running now keeps running until then.")


def uninstall(tv, yes):
    print("\n== Taking the programs off again ==")
    rc, out, _ = tv.run("cat %s 2>/dev/null" % LIST)
    rows = [l.split("\t") for l in out.splitlines() if l and not l.startswith("#")]
    if not rows:
        stop("There is no list of installed files on the TV (%s), so there is nothing this can safely remove." % LIST)
    files = [r for r in rows if r[0] == "file" and len(r) >= 4 and r[2] != "-"]
    dirs = [r[1] for r in rows if r[0] == "dir" and len(r) >= 2]
    print("%d files were installed by this script. Each is removed only if it is still the file that was installed;" % len(files))
    print("where an older file was kept, it is put back. Folders are removed only if empty. Games and saves stay.")
    if not yes and not ask("Go ahead?", False):       # --uninstall with --yes is itself the answer
        stop("Stopped at your request. Nothing was removed.")
    remove_tiles(tv, rows)
    done = set()
    for kind, path, md5, backup in reversed([r[:4] for r in files]):
        if path in done:
            continue
        done.add(path)
        rc, out, _ = tv.run("md5sum '%s' 2>/dev/null" % path)
        have = out.split()[0] if out.split() else ""
        if not have:
            print("  gone already   %s" % path)
        elif have != md5:
            print("  left alone     %s (it has changed since it was installed)" % path)
            continue
        else:
            tv.run("rm -f '%s'" % path)
            print("  removed        %s" % path)
        if backup != "-":
            rc, out, _ = tv.run("[ -e '%s' ] && mv '%s' '%s' && echo back" % (backup, backup, path))
            if "back" in out:
                print("  put back       %s" % path)
    for folder in sorted(set(dirs), key=len, reverse=True):
        rc, out, _ = tv.run("[ -d '%s' ] && [ -z \"$(ls -A '%s')\" ] && rm -r '%s' && echo removed" % (folder, folder, folder))
        if "removed" in out:
            print("  folder removed %s" % folder)
    tv.run("mv %s %s.removed-%s" % (LIST, LIST, TODAY))
    print("\nDone. The check tools and reports are still in %s; delete that folder by hand if you want it gone." % HOME)


def main():
    for stream in (sys.stdout, sys.stderr):
        try:
            stream.reconfigure(errors="replace")
        except (AttributeError, ValueError):
            pass
    p = argparse.ArgumentParser(description="Installs the ready-built vidaa-retro programs on a rooted Hisense VIDAA TV.")
    p.add_argument("--tv", default=None, help="the TV's address on your network, for example TV_IP (asked for if left out)")
    p.add_argument("--key", default=None, help="your private key for the TV's root SSH: OpenSSH format, or a PuTTY .ppk (asked for if left out)")
    p.add_argument("--port", type=int, default=None, help="the TV's SSH port (asked for if left out; alvidaa's notes use 2222, the test TV used 8009)")
    p.add_argument("--user", default="root")
    p.add_argument("--hostkey", default=None, help="PuTTY only: the TV's host key fingerprint, if plink has not seen this TV before")
    p.add_argument("--systems", default=None, help="what to install, without asking: any of " + ",".join(ORDER))
    p.add_argument("--tiles", dest="tiles", action="store_true", default=None, help="add Home-screen tiles without asking")
    p.add_argument("--no-tiles", dest="tiles", action="store_false", help="leave Home-screen tiles out without asking")
    p.add_argument("--games", action="append", metavar="SYSTEM=PATH",
                   help="copy your own games for one system without being asked, for example --games nes=D:/roms/nes (repeatable)")
    p.add_argument("--copy-games", action="store_true", help="only the games step: ask where your games are and copy them (run it as often as you like)")
    p.add_argument("--put", nargs=2, metavar=("FILE", "PLACE"), help="copy one of your own files to the TV and stop, for example --put nes.zip /APPS/nes/nes.zip")
    p.add_argument("--check-only", action="store_true", help="run the checks and stop: nothing is installed")
    p.add_argument("--benchmark", action="store_true", help="run the on-screen benchmark without asking (it shows on the TV and waits for OK on the remote)")
    p.add_argument("--yes", action="store_true", help="do not ask; take the default answer everywhere")
    p.add_argument("--uninstall", action="store_true", help="remove what this script installed, and put back what it replaced")
    a = p.parse_args()

    # Anything not given is asked for. The address, the port and where the key is (never the key itself)
    # are remembered in a small file in your home folder, and offered as the answer next time.
    memory = os.path.join(os.path.expanduser("~"), ".vidaa-retro-installer.json")
    last = {}
    try:
        import json
        last = json.load(open(memory, encoding="utf-8"))
        if not isinstance(last, dict):
            last = {}
    except (OSError, ValueError):
        pass

    def question(text, default):
        if a.yes:
            return default or ""
        try:
            answer = input("%s%s: " % (text, " [%s]" % default if default else "")).strip()
        except EOFError:
            answer = ""
        return answer or default or ""

    if not a.tv or not a.key:
        print("vidaa-retro installer. It needs to know where your TV is and which key opens its root SSH.")
        print("(Your TV must already be rooted: see \"Before you start\" in README.md.)\n")
    if not a.tv:
        a.tv = question("The TV's address on your network (the TV shows it under Settings > Network)", last.get("tv"))
        if not a.tv:
            stop("The TV's address is needed. Give it with --tv, or answer the question.")
    if not a.key:
        a.key = typed_path(question("The private key file for the TV's root SSH (OpenSSH, or a PuTTY .ppk)", last.get("key")))
        if not a.key:
            stop("The key file is needed. Give it with --key, or answer the question.")
    if not os.path.isfile(a.key):
        stop("There is no file at %s. Check the path to your key." % a.key)
    if a.port is None and last.get("tv") == a.tv and isinstance(last.get("port"), int):
        a.port = last["port"]
    if not os.path.isdir(PRE):
        stop("The prebuilt/ folder is not beside this script's folder (%s). Run it from a full copy of the repository." % PRE)
    if a.port is None:
        import socket
        open_ports = []
        for candidate in (2222, 8009):          # alvidaa's notes, and the test TV
            try:
                socket.create_connection((a.tv, candidate), timeout=3).close()
                open_ports.append(candidate)
            except OSError:
                pass
        if len(open_ports) == 1:
            a.port = open_ports[0]
            print("SSH port: %d answers on the TV, so that is used (give --port to choose another)." % a.port)
        else:
            if open_ports:
                print("Ports %s both answer on the TV." % " and ".join(str(x) for x in open_ports))
            else:
                print("Neither of the usual SSH ports (2222, 8009) answers on %s. Is the address right and the TV on?" % a.tv)
            answer = question("Which port is the TV's SSH on?", str(open_ports[0] if open_ports else 2222))
            a.port = int(answer) if answer.isdigit() else (open_ports[0] if open_ports else 2222)

    tv = TV(a)
    print("Connecting to %s@%s on port %d with %s ..." % (a.user, a.tv, a.port, tv.kind))
    rc, out, err = tv.run("echo connected")
    if "connected" not in out:
        hint = ""
        if tv.putty and "host key" in err.lower():
            hint = ("\nplink has not seen this TV before. Connect once with PuTTY and accept the TV's key, or pass its\n"
                    "fingerprint with --hostkey.")
        elif "UNPROTECTED PRIVATE KEY" in err or "bad permissions" in err:
            hint = ("\nssh will not use a key file that other users of this computer can read. Make it yours alone:\n"
                    "  chmod 600 '%s'" % a.key)
        elif "Permission denied" in err:
            hint = "\nThe TV refused the key. Check that it is the private key for this TV's root user."
        elif "refused" in err or "timed out" in err.lower():
            hint = "\nCheck the address and the port (--port), and that the TV is on."
        stop("Could not connect:\n%s%s" % (err.strip() or "(no message)", hint))
    print("Connected.")
    try:
        import json
        with open(memory, "w", encoding="utf-8") as f:
            json.dump({"tv": a.tv, "port": a.port, "key": os.path.abspath(a.key)}, f)
    except OSError:
        pass

    if a.put:
        put_one(tv, a.put[0], a.put[1])
        return
    if a.copy_games:
        # just the games step, for the systems whose programs are on the TV
        rc, out, _ = tv.run("; ".join("[ -e '%s' ] && echo %s" % ([f[1] for f in SYSTEMS[n][1] if f[2]][0], n) for n in ORDER) + "; true")
        here = [n for n in ORDER if n in out.split()]
        if not here:
            stop("None of the programs are on the TV yet. Run the installer without --copy-games first.")
        print("Installed on the TV: " + ", ".join(SYSTEMS[n][0] for n in here))
        free = None
        rc, out, _ = tv.run(LIBPATH + "cd %s 2>/dev/null && ./tvbench probe 2>/dev/null | grep Storage" % HOME, timeout=60)
        if "MB free" in out:
            try:
                free = int(out.split("/APPS,")[1].split("MB")[0])
                print("Free on the TV under /APPS: %d MB" % free)
            except (IndexError, ValueError):
                pass
        copy_games(tv, here, a, free)
        return
    if a.uninstall:
        uninstall(tv, a.yes)
        return
    free = check(tv, a.yes)
    home_screen(tv, a.yes)
    if a.check_only:
        if a.benchmark:
            benchmark(tv, a.yes, True)
        print("\nChecks finished. Nothing was installed (--check-only).")
        return
    benchmark(tv, a.yes, a.benchmark)
    picked = choose(a, free)
    install(tv, picked, a.yes)
    bad = starts(tv, picked)
    games(picked)
    copy_games(tv, picked, a, free)
    tiles(tv, picked, a)
    print("\n%s" % ("Finished. Everything chosen is on the TV and starts." if not bad else
                    "Finished, but %d program(s) did not start: see the FAIL lines above." % bad))


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        print("\nStopped. Files already copied stay where they are; run again to carry on, or use --uninstall.")
        sys.exit(1)
