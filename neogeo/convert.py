"""Converts MiSTer's Metal Slug zip into the .neo format Geolith loads, plus an aes.zip BIOS.

Reads from the MiSTer folder only; writes next to this script. Every chip is checked against
MAME's published checksums before anything is written.

Layout notes come from Main_MiSTer support/neogeo/neogeo_loader.cpp: .neo graphics data equals
MiSTer's crom0 with the two middle bytes of every 4-byte group swapped.
"""
import os
import struct
import zipfile
import zlib

SOURCE = r"E:\mister\games\NEOGEO"
HERE = os.path.dirname(os.path.abspath(__file__))
MB = 1024 * 1024


def check(name, data, want):
    got = zlib.crc32(data)
    print("%-12s %9d bytes  crc %08x  %s" % (name, len(data), got, "ok" if got == want else "MISMATCH, want %08x" % want))
    if got != want:
        raise SystemExit("stopped: %s does not match the official chip" % name)


with zipfile.ZipFile(os.path.join(SOURCE, "mslug.zip")) as z:
    prom, srom, m1, vrom, crom = (z.read(n) for n in ("prom", "srom", "m1rom", "vroma0", "crom0"))

# graphics: swap the middle bytes of each group of four
gfx = bytearray(crom)
gfx[1::4], gfx[2::4] = crom[2::4], crom[1::4]
gfx = bytes(gfx)

check("201-p1", prom[MB:] + prom[:MB], 0x08D8DAA5)
check("201-s1", srom, 0x2F55958D)
check("201-m1", m1, 0xC28B3253)
check("201-v1", vrom[:4 * MB], 0x23D22ED1)
check("201-v2", vrom[4 * MB:], 0x472CF9DB)
check("201-c1", gfx[0:8 * MB:2], 0x72813676)
check("201-c2", gfx[1:8 * MB:2], 0x96F62574)
check("201-c3", gfx[8 * MB::2], 0x5121456A)
check("201-c4", gfx[8 * MB + 1::2], 0xF4AD59A3)

# .neo: 4096-byte header, then P, S, M, V1, V2, C
header = bytearray(4096)
header[0:4] = b"NEO\x01"
struct.pack_into("<10I", header, 4, len(prom), len(srom), len(m1), len(vrom), 0, len(gfx),
                 1996, 0, 0, 0x201)
header[44:44 + 11] = b"Metal Slug\0"
header[77:77 + 6] = b"Nazca\0"
with open(os.path.join(HERE, "mslug.neo"), "wb") as f:
    f.write(bytes(header) + prom + srom + m1 + vrom + gfx)

# home-console (AES) BIOS set: the two files Geolith asks for
with zipfile.ZipFile(os.path.join(HERE, "aes.zip"), "w", zipfile.ZIP_STORED) as z:
    for name, want in (("neo-epo.bin", 0xD27A71F1), ("000-lo.lo", 0x5A86CFF2)):
        source = "neo-epo.sp1" if name == "neo-epo.bin" else name
        data = open(os.path.join(SOURCE, source), "rb").read()
        check(name, data, want)
        z.writestr(name, data)

print("written:", os.path.join(HERE, "mslug.neo"), os.path.getsize(os.path.join(HERE, "mslug.neo")), "bytes")
