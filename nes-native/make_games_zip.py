"""Builds the single NES games file for the TV from the collection archive, which is only read.

Takes the US releases and the English translations and writes them into one new zip:
    US/<name>.nes
    Translations/<name>.nes (a few are Famicom Disk System .fds)
Each game's compressed data is copied across as it is (no decompress and recompress), so the result
is bit-identical per game and the job takes a minute or two. The new file is under 4 GB, so it is a
plain zip (the source is zip64).

Usage: python make_games_zip.py [source zip] [output zip]
"""
import os
import struct
import sys
import zipfile

SRC = sys.argv[1] if len(sys.argv) > 1 else r"E:\mister\games\NES\NES.zip"
OUT = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "games", "nes.zip")


def wanted(name):
    """Returns the name inside the new zip, or None to leave the file out."""
    parts = name.split("/")
    base = parts[-1]
    if not base.lower().endswith((".nes", ".fds", ".unf", ".unif")):
        return None
    if parts[0].startswith("1 US"):
        return "US/" + base
    if parts[0] == "4 Translations" and len(parts) > 2 and parts[1].startswith("English"):
        return "Translations/" + base
    return None


z = zipfile.ZipFile(SRC)
picked = sorted(((wanted(i.filename), i) for i in z.infolist() if not i.is_dir() and wanted(i.filename)),
                key=lambda t: t[0].lower())
names = [n for n, _ in picked]
assert len(set(n.lower() for n in names)) == len(names), "two files would get the same name"
os.makedirs(os.path.dirname(OUT), exist_ok=True)

central = []
with open(SRC, "rb") as src, open(OUT, "wb") as out:
    for name, info in picked:
        src.seek(info.header_offset)
        head = src.read(30)
        sig, _, _, _, _, _, _, _, _, name_len, extra_len = struct.unpack("<IHHHHHIIIHH", head)
        assert sig == 0x04034b50, "not a local file header at %d" % info.header_offset
        src.seek(info.header_offset + 30 + name_len + extra_len)
        raw = name.encode("utf-8")
        flags = 0x800 if any(b > 127 for b in raw) else 0
        offset = out.tell()
        dos_time = (info.date_time[3] << 11) | (info.date_time[4] << 5) | (info.date_time[5] // 2)
        dos_date = ((info.date_time[0] - 1980) << 9) | (info.date_time[1] << 5) | info.date_time[2]
        out.write(struct.pack("<IHHHHHIIIHH", 0x04034b50, 20, flags, info.compress_type, dos_time, dos_date,
                              info.CRC, info.compress_size, info.file_size, len(raw), 0))
        out.write(raw)
        left = info.compress_size
        while left:
            chunk = src.read(min(left, 1 << 20))
            assert chunk, "source ended early"
            out.write(chunk)
            left -= len(chunk)
        central.append(struct.pack("<IHHHHHHIIIHHHHHII", 0x02014b50, 20, 20, flags, info.compress_type, dos_time,
                                   dos_date, info.CRC, info.compress_size, info.file_size, len(raw), 0, 0, 0, 0, 0,
                                   offset) + raw)
    start = out.tell()
    for record in central:
        out.write(record)
    size = out.tell() - start
    assert start < 0xffffffff and len(central) < 0xffff
    out.write(struct.pack("<IHHHHIIH", 0x06054b50, 0, 0, len(central), len(central), size, start, 0))

us = sum(1 for n in names if n.startswith("US/"))
print("wrote %s: %d games (%d US, %d translations), %.1f MB" % (OUT, len(names), us, len(names) - us,
                                                                os.path.getsize(OUT) / 2 ** 20))
check = zipfile.ZipFile(OUT)
bad = check.testzip()
print("every game decompresses and matches its checksum" if bad is None else "FAILED on " + bad)
