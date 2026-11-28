"""For functions inside a 32-bit ARM (Thumb) shared library, list the named functions each one calls.

Usage: python elf_calls.py library.so offset[,offset...]   (hex offsets from the load address)
Used to identify unnamed functions: what they call says what they do.
"""
import struct
import sys

d = open(sys.argv[1], "rb").read()
phoff, = struct.unpack_from("<I", d, 28)
phentsize, phnum = struct.unpack_from("<HH", d, 42)
loads = []
for i in range(phnum):
    ptype, off, vaddr, _, filesz = struct.unpack_from("<5I", d, phoff + i * phentsize)
    if ptype == 1:
        loads.append((vaddr, off, filesz))
base = min(v for v, _, _ in loads)


def at(vaddr):
    for v, off, size in loads:
        if v <= vaddr < v + size:
            return off + vaddr - v
    raise ValueError(hex(vaddr))


shoff, = struct.unpack_from("<I", d, 32)
shentsize, shnum, shstrndx = struct.unpack_from("<HHH", d, 46)
sections = [struct.unpack_from("<10I", d, shoff + i * shentsize) for i in range(shnum)]


def cstr(start):
    return d[start:d.index(b"\0", start)].decode("latin-1")


names = [cstr(sections[shstrndx][4] + s[0]) for s in sections]
by_name = dict(zip(names, sections))
dynsym, dynstr = by_name[".dynsym"], by_name[".dynstr"]
symbols = []
for off in range(dynsym[4], dynsym[4] + dynsym[5], 16):
    n, value, size, info, other, index = struct.unpack_from("<IIIBBH", d, off)
    symbols.append((cstr(dynstr[4] + n), value, size, index))
local = {v & ~1: n for n, v, s, i in symbols if i and v and n}

# procedure linkage table: each stub loads its target from a slot named by a relocation
got = {}
rel = by_name[".rel.plt"]
for off in range(rel[4], rel[4] + rel[5], 8):
    r_offset, r_info = struct.unpack_from("<II", d, off)
    got[r_offset] = symbols[r_info >> 8][0]


def rotated(word):
    value, rot = word & 0xFF, ((word >> 8) & 0xF) * 2
    return ((value >> rot) | (value << (32 - rot))) & 0xFFFFFFFF


plt = by_name[".plt"]
stubs = {}
a = plt[3]
while a < plt[3] + plt[5] - 8:
    w1, w2, w3 = struct.unpack_from("<III", d, at(a))
    if w1 >> 12 == 0xE28FC and w2 >> 12 == 0xE28CC and w3 >> 12 == 0xE5BCF:
        slot = (a + 8 + rotated(w1) + rotated(w2) + (w3 & 0xFFF)) & 0xFFFFFFFF
        stubs[a] = got.get(slot, "?")
        h = struct.unpack_from("<H", d, at(a - 4))[0]
        if h == 0x4778:                       # Thumb entry stub just before it
            stubs[a - 4] = stubs[a]
        a += 12
    else:
        a += 4


def calls(start, end):
    found = []
    a = start
    while a < end - 2:
        h1, h2 = struct.unpack_from("<HH", d, at(a))
        if h1 >> 11 in (0b11101, 0b11110, 0b11111):          # 32-bit instruction
            if h1 >> 11 == 0b11110 and h2 >> 14 == 0b11:     # BL / BLX
                s = (h1 >> 10) & 1
                i1 = 1 - (((h2 >> 13) & 1) ^ s)
                i2 = 1 - (((h2 >> 11) & 1) ^ s)
                offset = (s << 24) | (i1 << 23) | (i2 << 22) | ((h1 & 0x3FF) << 12) | ((h2 & 0x7FF) << 1)
                if s:
                    offset -= 1 << 25
                target = a + 4 + offset
                if not (h2 >> 12) & 1:                       # BLX: switches to ARM, word aligned
                    target = (a + 4 & ~3) + offset
                name = stubs.get(target) or local.get(target)
                found.append(name or "local_%x" % (target - base))
            a += 4
        else:
            a += 2
    return found


if __name__ == "__main__":
    wanted = [int(x, 16) & ~1 for x in sys.argv[2].split(",")]
    starts = sorted(set(wanted + [v - base for v in local if v >= base]))
    for w in wanted:
        later = [s for s in starts if s > w]
        end = min(later) if later else w + 0x400
        print("0x%x (%d bytes): %s" % (w, end - w, ", ".join(calls(base + w, base + min(end, w + 0x600)))))
