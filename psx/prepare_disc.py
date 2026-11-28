"""Copies a CHD disc image into disc/ as 4 MB pieces, and the US BIOS into system/.
Reads from the MiSTer folder only. Usage: python prepare_disc.py "path\\to\\game.chd"
"""
import hashlib
import json
import os
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
PIECE = 4 * 1024 * 1024
game = sys.argv[1]

os.makedirs(os.path.join(HERE, "disc"), exist_ok=False)
os.makedirs(os.path.join(HERE, "system"), exist_ok=True)
total, count, whole = 0, 0, hashlib.sha256()
with open(game, "rb") as f:
    while True:
        data = f.read(PIECE)
        if not data:
            break
        with open(os.path.join(HERE, "disc", "game.%03d" % count), "wb") as out:
            out.write(data)
        whole.update(data)
        total += len(data)
        count += 1
with open(os.path.join(HERE, "disc", "info.json"), "w") as f:
    json.dump({"size": total, "piece": PIECE, "pieces": count, "name": os.path.basename(game)}, f)

# check the pieces add back up to the original
again = hashlib.sha256()
for i in range(count):
    with open(os.path.join(HERE, "disc", "game.%03d" % i), "rb") as f:
        again.update(f.read())
assert again.digest() == whole.digest() and total == os.path.getsize(game)

bios = open(r"E:\mister\games\PSX\boot.rom", "rb").read()
assert zlib.crc32(bios) == 0x37157331, "not the expected US BIOS (SCPH-1001)"
with open(os.path.join(HERE, "system", "scph1001.bin"), "wb") as f:
    f.write(bios)
print("disc:", count, "pieces,", total, "bytes, verified; BIOS SCPH-1001 copied")
