"""Walks a stretch of Thumb code and prints, in order, the calls it makes, any DirectFB result codes
it loads, and its function entry/exit points. A rough reading aid, not a disassembler.

Usage: python elf_trace.py library.so start_offset length
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
argv = sys.argv[:]
sys.argv = [argv[0], argv[1], "0"]
import elf_calls as e   # noqa: E402  (reuses its symbol and stub tables)

d, base = e.d, e.base
start, length = int(argv[2], 16), int(argv[3], 16)
CODES = {422552488 + i: n for i, n in enumerate(
    "OK? FAILURE INIT BUG DEAD UNSUPPORTED UNIMPLEMENTED ACCESSDENIED INVAREA INVARG NOMEM NOSHM LOCKED".split())}
regs = {}
a = base + start
end = a + length
while a < end:
    h1, = struct.unpack_from("<H", d, e.at(a))
    off = a - base
    if h1 >> 11 in (0b11101, 0b11110, 0b11111):
        h2, = struct.unpack_from("<H", d, e.at(a + 2))
        if h1 >> 11 == 0b11110 and h2 >> 14 == 0b11:
            print("%6x  call %s" % (off, e.calls(a, a + 6)[0]))
        elif h1 & 0xFBF0 in (0xF240, 0xF2C0) and not h2 & 0x8000:      # movw / movt
            imm = ((h1 & 0xF) << 12) | (((h1 >> 10) & 1) << 11) | (((h2 >> 12) & 7) << 8) | (h2 & 0xFF)
            r = (h2 >> 8) & 0xF
            if h1 & 0xFBF0 == 0xF240:
                regs[r] = imm
            else:
                value = (regs.get(r, 0) & 0xFFFF) | (imm << 16)
                regs[r] = value
                if 0x192F0000 <= value <= 0x192FFFFF:
                    print("%6x  result code in r%d: %s (%d)" % (off, r, CODES.get(value, "?"), value))
        a += 4
        continue
    if h1 >> 11 == 0b01001:                                             # ldr literal
        target = ((a + 4) & ~3) + (h1 & 0xFF) * 4
        value, = struct.unpack_from("<I", d, e.at(target))
        if 0x192F0000 <= value <= 0x192FFFFF:
            print("%6x  result code in r%d: %s (%d)" % (off, (h1 >> 8) & 7, CODES.get(value, "?"), value))
    elif h1 & 0xFF00 == 0xB500:
        print("%6x  --- function starts ---" % off)
    elif h1 & 0xFF00 == 0xBD00:
        print("%6x  return" % off)
    a += 2
