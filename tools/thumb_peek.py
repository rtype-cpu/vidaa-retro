"""Minimal Thumb decoder: shows the instructions leading to a branch that reaches a given address.
Covers only the common load, compare, test, move and branch forms; others print as raw words.

Usage: python thumb_peek.py library.so start length target     (hex offsets from the load address)
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
argv = sys.argv[:]
sys.argv = [argv[0], argv[1], "0"]
import elf_calls as e   # noqa: E402

d, base = e.d, e.base
start, length, target = (int(x, 16) for x in argv[2:5])
CC = "eq ne cs cc mi pl vs vc hi ls ge lt gt le".split()


def sext(v, bits):
    return v - (1 << bits) if v & (1 << (bits - 1)) else v


out = []   # (offset, text, branch target or None)
a = start
while a < start + length:
    h, = struct.unpack_from("<H", d, e.at(base + a))
    if h >> 11 in (0b11101, 0b11110, 0b11111):
        h2, = struct.unpack_from("<H", d, e.at(base + a + 2))
        text, dest = "word %04x %04x" % (h, h2), None
        if h >> 11 == 0b11110 and h2 >> 14 == 0b11:
            text = "bl %s" % e.calls(base + a, base + a + 6)[0]
        elif h >> 11 == 0b11110 and h2 & 0xD000 == 0x8000 and (h >> 6) & 0xF < 14:     # b<cc>.w
            s, j1, j2 = (h >> 10) & 1, (h2 >> 13) & 1, (h2 >> 11) & 1
            off = sext((s << 20) | (j2 << 19) | (j1 << 18) | ((h & 0x3F) << 12) | ((h2 & 0x7FF) << 1), 21)
            dest = a + 4 + off
            text = "b%s.w %x" % (CC[(h >> 6) & 0xF], dest)
        elif h >> 11 == 0b11110 and h2 & 0xD000 == 0x9000:                              # b.w
            s, j1, j2 = (h >> 10) & 1, (h2 >> 13) & 1, (h2 >> 11) & 1
            i1, i2 = 1 - (j1 ^ s), 1 - (j2 ^ s)
            off = sext((s << 24) | (i1 << 23) | (i2 << 22) | ((h & 0x3FF) << 12) | ((h2 & 0x7FF) << 1), 25)
            dest = a + 4 + off
            text = "b.w %x" % dest
        elif h & 0xFFF0 in (0xF8D0, 0xF890, 0xF8B0):
            kind = {0xF8D0: "ldr", 0xF890: "ldrb", 0xF8B0: "ldrh"}[h & 0xFFF0]
            text = "%s.w r%d, [r%d, #%d]" % (kind, h2 >> 12, h & 0xF, h2 & 0xFFF)
        elif h & 0xFBF0 == 0xF010 and h2 & 0x0F00 == 0x0F00:
            text = "tst.w r%d, #imm(%03x)" % (h & 0xF, ((h >> 10 & 1) << 11) | ((h2 >> 4) & 0x700) | (h2 & 0xFF))
        out.append((a, text, dest))
        a += 4
        continue
    dest = None
    if h & 0xF800 == 0x6800:
        text = "ldr r%d, [r%d, #%d]" % (h & 7, (h >> 3) & 7, ((h >> 6) & 31) * 4)
    elif h & 0xF800 == 0x7800:
        text = "ldrb r%d, [r%d, #%d]" % (h & 7, (h >> 3) & 7, (h >> 6) & 31)
    elif h & 0xF800 == 0x2800:
        text = "cmp r%d, #%d" % ((h >> 8) & 7, h & 255)
    elif h & 0xFFC0 == 0x4200:
        text = "tst r%d, r%d" % (h & 7, (h >> 3) & 7)
    elif h & 0xFFC0 == 0x4280:
        text = "cmp r%d, r%d" % (h & 7, (h >> 3) & 7)
    elif h & 0xFF00 == 0x4600:
        text = "mov r%d, r%d" % ((h & 7) | ((h >> 4) & 8), (h >> 3) & 15)
    elif h & 0xF800 == 0x0000:
        text = "lsls r%d, r%d, #%d" % (h & 7, (h >> 3) & 7, (h >> 6) & 31)
    elif h & 0xF500 == 0xB100:
        dest = a + 4 + ((((h >> 9) & 1) << 6) | (((h >> 3) & 31) << 1))
        text = "cb%sz r%d, %x" % ("n" if h & 0x0800 else "", h & 7, dest)
    elif h & 0xF000 == 0xD000 and (h >> 8) & 0xF < 14:
        dest = a + 4 + sext(h & 255, 8) * 2
        text = "b%s %x" % (CC[(h >> 8) & 0xF], dest)
    elif h & 0xF800 == 0xE000:
        dest = a + 4 + sext(h & 0x7FF, 11) * 2
        text = "b %x" % dest
    else:
        text = "half %04x" % h
    out.append((a, text, dest))
    a += 2

hits = [i for i, (o, t, dest) in enumerate(out) if dest is not None and target - 8 <= dest <= target]
for i in hits:
    print("--- reaches %x:" % out[i][2])
    for o, t, _ in out[max(0, i - 14):i + 1]:
        print("  %6x  %s" % (o, t))
print("--- at target:")
for o, t, _ in out:
    if target - 12 <= o <= target + 6:
        print("  %6x  %s" % (o, t))
