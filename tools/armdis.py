"""Disassembles one function of a 32-bit ARM shared library, naming the calls and strings it uses.

Usage: python armdis.py library.so function [max_instructions]
       python armdis.py library.so 0xADDRESS [max_instructions]     (add 1 to the address for Thumb code)

Needs the capstone package. Calls through the procedure linkage table are shown by name; values
loaded from literal pools and then made relative to the program counter are shown as addresses, with
the text if they point at a string. This is a reading aid, not a decompiler.
"""
import struct
import sys

import capstone
from capstone import arm as A

path = sys.argv[1]
target = sys.argv[2]
limit = int(sys.argv[3]) if len(sys.argv) > 3 else 400
b = open(path, "rb").read()

shoff, = struct.unpack_from("<I", b, 32)
shentsize, shnum, shstrndx = struct.unpack_from("<HHH", b, 46)
secs = [struct.unpack_from("<IIIIIIIIII", b, shoff + i * shentsize) for i in range(shnum)]
shstr = secs[shstrndx][4]


def cstr(off):
    return b[off:b.index(b"\0", off)].decode(errors="replace")


names = {cstr(shstr + s[0]): s for s in secs}


def file_off(addr):
    for s in secs:
        if s[3] and s[3] <= addr < s[3] + s[5] and s[1] != 8:
            return addr - s[3] + s[4]
    return None


symbols, by_addr, dyn = {}, {}, []
for s in secs:
    if s[1] in (2, 11):
        stro = secs[s[6]][4]
        for i in range(s[5] // 16):
            n, value, size, info, other, shndx = struct.unpack_from("<IIIBBH", b, s[4] + i * 16)
            name = cstr(stro + n)
            if s[1] == 11:
                dyn.append(name)
            if name and shndx:
                symbols[name] = (value, size)
                by_addr.setdefault(value & ~1, name)

got_names = {}
for key in (".rel.plt", ".rel.dyn"):
    if key in names:
        s = names[key]
        for i in range(s[5] // 8):
            off, info = struct.unpack_from("<II", b, s[4] + i * 8)
            if info >> 8 < len(dyn) and dyn[info >> 8]:
                got_names[off] = dyn[info >> 8]

md_arm = capstone.Cs(capstone.CS_ARCH_ARM, capstone.CS_MODE_ARM)
md_thumb = capstone.Cs(capstone.CS_ARCH_ARM, capstone.CS_MODE_THUMB)
md_arm.detail = md_thumb.detail = True
plt = names.get(".plt")


def plt_name(addr):
    """Name of the function a procedure-linkage stub jumps to."""
    if not plt or not (plt[3] <= addr < plt[3] + plt[5]):
        return None
    for start in (addr, addr + 4):
        o = file_off(start)
        ins = list(md_arm.disasm(b[o:o + 12], start))
        if len(ins) == 3 and ins[0].mnemonic == "add" and ins[2].mnemonic == "ldr":
            try:
                ip = start + 8 + ins[0].operands[2].imm + ins[1].operands[2].imm
                slot = ip + ins[2].operands[1].mem.disp
                return got_names.get(slot)
            except Exception:
                pass
    return None


def text_at(addr):
    o = file_off(addr)
    if o is None:
        return None
    end = b.find(b"\0", o)
    raw = b[o:end]
    if 3 <= len(raw) < 200 and all(32 <= c < 127 or c in (9, 10) for c in raw):
        return raw.decode().replace("\n", "\\n")
    return None


if target.startswith("0x"):
    start = int(target, 16)
    size = limit * 4
else:
    start, size = symbols[target]
thumb = start & 1
start &= ~1
md = md_thumb if thumb else md_arm
code = b[file_off(start):file_off(start) + (size or limit * 4)]
print("%s at 0x%x, %d bytes, %s" % (target, start, size, "Thumb" if thumb else "ARM"))

reg = {}
count = 0
for ins in md.disasm(code, start):
    count += 1
    if count > limit:
        break
    note = ""
    ops = ins.operands
    pc = (ins.address + 4) & ~3 if thumb else ins.address + 8
    if ins.mnemonic.startswith("ldr") and len(ops) == 2 and ops[1].type == A.ARM_OP_MEM and ops[1].mem.base == A.ARM_REG_PC:
        lit = pc + ops[1].mem.disp
        o = file_off(lit)
        if o is not None:
            value, = struct.unpack_from("<I", b, o)
            reg[ops[0].reg] = value
            note = "= 0x%x" % value
    elif ins.mnemonic in ("add", "adds") and len(ops) >= 2 and ops[-1].type == A.ARM_OP_REG and ops[-1].reg == A.ARM_REG_PC and ops[0].reg in reg:
        addr = (reg[ops[0].reg] + (ins.address + 4 if thumb else ins.address + 8)) & 0xffffffff
        t = text_at(addr)
        note = "-> 0x%x%s" % (addr, ' "%s"' % t if t else (" <%s>" % by_addr[addr & ~1] if addr & ~1 in by_addr else ""))
        reg.pop(ops[0].reg, None)
    elif ins.mnemonic in ("bl", "blx", "b", "b.w") and ops and ops[0].type == A.ARM_OP_IMM:
        dest = ops[0].imm & 0xffffffff
        n = plt_name(dest & ~1) or by_addr.get(dest & ~1)
        if n:
            note = "<%s>" % n
    elif ins.mnemonic.startswith("mov") and len(ops) == 2 and ops[0].type == A.ARM_OP_REG:
        reg.pop(ops[0].reg, None)
    print("%8x  %-7s %-34s %s" % (ins.address, ins.mnemonic, ins.op_str, note))
