#!/usr/bin/env python3
"""Packs Doom and GZDoom as alvidaa Lane 4 native apps (app.json schema 1).

Usage: python lane4/build.py [doom] [gzdoom]        (both when none is named)

Writes lane4/dist/vidaa-<name>-<version>.tar.gz and prints each file's SHA-256, which is what alvidaa's
catalogue (tools/homebrew/catalog.json) pins. It uses the ready-built programs in prebuilt/ and adds no
game. The same input always gives the same bytes: no dates, names or file order from this PC go in.
"""
import gzip
import hashlib
import io
import sys
import tarfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parent
VERSION = "0.1.6"

NOTICE = """%(title)s for rooted Hisense VIDAA TVs, packed for alvidaa's Lane 4 launcher.

Source: https://github.com/rtype-cpu/vidaa-retro (release v%(version)s). THIRD-PARTY.md there names the exact
upstream version and the changes made; SOURCES.md says how to fetch and build it.
Licence: %(licence)s. The texts are in licences/.
No game is included.
"""

APPS = {
    "doom": {
        "title": "PrBoom",
        "licence": "GPL-2.0-or-later",
        "files": {"bin/doomdfb": "prebuilt/doom/doomdfb", "prboom.wad": "prebuilt/doom/prboom.wad",
                  "licences/GPL-2.0.txt": "lane4/licences/GPL-2.0.txt"},
        "trees": {},
        "programs": ["bin/doomdfb"],
    },
    "gzdoom": {
        "title": "GZDoom 4.14.2",
        "licence": "GPL-3.0-or-later, with ZMusic (GPL-3.0 and LGPL parts), OpenAL Soft (LGPL-2.0-or-later) and SDL2 (zlib)",
        "files": {"bin/gzdoom": "prebuilt/gzdoom/gzdoom", "bin/autoexec.cfg": "prebuilt/gzdoom/autoexec.cfg",
                  "licences/SDL2-zlib.txt": "lane4/licences/SDL2-zlib.txt",
                  "licences/openal-soft-LGPL-2.0.txt": "lane4/licences/openal-soft-LGPL-2.0.txt",
                  "licences/openal-soft-pffft.txt": "lane4/licences/openal-soft-pffft.txt",
                  "licences/openal-soft-fmt.txt": "lane4/licences/openal-soft-fmt.txt"},
        "trees": {"licences/gzdoom": "lane4/licences/gzdoom", "licences/zmusic": "lane4/licences/zmusic",
                  "bin/fm_banks": "prebuilt/gzdoom/fm_banks"},
        "globs": {"bin": "prebuilt/gzdoom/*.pk3"},
        "programs": ["bin/gzdoom"],
    },
}


def build(name):
    app = APPS[name]
    out = {}
    for src, dst in (("app.json", "app.json"), ("start.sh", "bin/start.sh")):
        out[dst] = (HERE / name / src).read_bytes().replace(b"\r\n", b"\n")
    out["icon.png"] = (HERE / name / "icon.png").read_bytes()
    out["README.txt"] = (NOTICE % dict(app, version=VERSION)).encode()
    for dst, src in app["files"].items():
        out[dst] = (REPO / src).read_bytes()
    for dst, src in app["trees"].items():
        for p in sorted((REPO / src).iterdir()):
            out["%s/%s" % (dst, p.name)] = p.read_bytes()
    for dst, pattern in app.get("globs", {}).items():
        for p in sorted(REPO.glob(pattern)):
            out["%s/%s" % (dst, p.name)] = p.read_bytes()
    for dst in list(out):                                    # texts checked out with Windows line endings
        if dst.startswith("licences/") or dst.endswith(".cfg"):
            out[dst] = out[dst].replace(b"\r\n", b"\n")

    programs = set(app["programs"]) | {"bin/start.sh"}
    raw = io.BytesIO()
    with tarfile.open(fileobj=raw, mode="w", format=tarfile.USTAR_FORMAT) as tar:
        for dst in sorted(out):
            info = tarfile.TarInfo(dst)
            info.size = len(out[dst])
            info.mode = 0o755 if dst in programs else 0o644
            tar.addfile(info, io.BytesIO(out[dst]))
    packed = io.BytesIO()
    with gzip.GzipFile(filename="", mode="wb", fileobj=packed, compresslevel=9, mtime=0) as gz:
        gz.write(raw.getvalue())
    (HERE / "dist").mkdir(exist_ok=True)
    path = HERE / "dist" / ("vidaa-%s-%s.tar.gz" % (name, VERSION))
    path.write_bytes(packed.getvalue())
    print("%s  %s  (%d files, %.1f MB)" % (hashlib.sha256(packed.getvalue()).hexdigest(), path.name, len(out),
                                          len(packed.getvalue()) / 1e6))


if __name__ == "__main__":
    for which in sys.argv[1:] or sorted(APPS):
        if which not in APPS:
            sys.exit("unknown app %r: choose from %s" % (which, ", ".join(sorted(APPS))))
        build(which)
