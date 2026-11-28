"""Prints the sections of a 32-bit ELF file and any symbols matching a pattern.
Usage: python elf_info.py file [regex]
"""
import re
import struct
import sys

d = open(sys.argv[1], "rb").read()
pattern = re.compile(sys.argv[2]) if len(sys.argv) > 2 else None
shoff, = struct.unpack_from("<I", d, 32)
shentsize, shnum, shstrndx = struct.unpack_from("<HHH", d, 46)
sections = [struct.unpack_from("<10I", d, shoff + i * shentsize) for i in range(shnum)]


def cstr(base, offset):
    end = d.index(b"\0", base + offset)
    return d[base + offset:end].decode("latin-1")


names = [cstr(sections[shstrndx][4], s[0]) for s in sections]
print("sections:", " ".join(n for n in names if n))
for name, s in zip(names, sections):
    if s[1] in (2, 11):                       # symbol tables
        strings = sections[s[6]][4]
        symbols = []
        for off in range(s[4], s[4] + s[5], 16):
            n, value, size, info, other, index = struct.unpack_from("<IIIBBH", d, off)
            symbols.append((cstr(strings, n), value, size, info & 15, index))
        print(name, len(symbols), "symbols")
        if pattern:
            for sym in sorted((x for x in symbols if pattern.search(x[0])), key=lambda x: x[1])[:80]:
                print("   %08x %5d %s" % (sym[1], sym[2], sym[0]))
