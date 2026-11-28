"""Finds Thumb instructions that set or test bit 0x20000 and names the nearest exported function
before each. Usage: python elf_flag.py library.so
"""
import bisect
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
argv = sys.argv[:]
sys.argv = [argv[0], argv[1], "0"]
import elf_calls as e   # noqa: E402

d, base = e.d, e.base
text = e.by_name[".text"]
known = sorted((v, n) for v, n in e.local.items())
starts = [v for v, _ in known]
for a in range(text[3], text[3] + text[5] - 3, 2):
    h1, h2 = struct.unpack_from("<HH", d, e.at(a))
    if h2 & 0x70FF != 0x3000 or h1 & 0xFB00 != 0xF000 or not h1 & 0x0400:
        continue
    if (h2 >> 8) & 0xF not in range(16):
        continue
    op = (h1 >> 5) & 0xF
    rd = (h2 >> 8) & 0xF
    kind = {0b0010: "orr (set)", 0b0000: "tst (test)" if rd == 15 else "and"}.get(op)
    if not kind or (op == 0b0010 and h1 & 0xF == 15):
        continue
    i = bisect.bisect_right(starts, a) - 1
    name, distance = (known[i][1], a - known[i][0]) if i >= 0 else ("?", 0)
    print("%6x %-10s after %s +0x%x" % (a - base, kind, name, distance))
