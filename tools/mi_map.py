"""Summarises functions of the TV maker's libmi.so: for each exported function whose name starts with
a given prefix, the kernel request code(s) it sends, the size carried in that code, sizes of memory
copies it makes, and the names of the error messages it prints (which often name the parameters).

Usage: python mi_map.py libmi.so PREFIX [PREFIX ...]
"""
import re
import struct
import sys

import capstone
from capstone import arm as A

path = sys.argv[1]
prefixes = sys.argv[2:]
b = open(path, "rb").read()
shoff, = struct.unpack_from("<I", b, 32)
shentsize, shnum, shstrndx = struct.unpack_from("<HHH", b, 46)
secs = [struct.unpack_from("<IIIIIIIIII", b, shoff + i * shentsize) for i in range(shnum)]


def cstr(off):
    return b[off:b.index(b"\0", off)].decode(errors="replace")


names = {cstr(secs[shstrndx][4] + s[0]): s for s in secs}


def file_off(addr):
    for s in secs:
        if s[3] and s[3] <= addr < s[3] + s[5] and s[1] != 8:
            return addr - s[3] + s[4]
    return None


symbols, dyn = {}, []
for s in secs:
    if s[1] == 11:
        stro = secs[s[6]][4]
        for i in range(s[5] // 16):
            n, value, size, info, other, shndx = struct.unpack_from("<IIIBBH", b, s[4] + i * 16)
            name = cstr(stro + n)
            dyn.append(name)
            if name and shndx:
                symbols[name] = (value, size)
got = {}
for key in (".rel.plt", ".rel.dyn"):
    if key in names:
        s = names[key]
        for i in range(s[5] // 8):
            off, info = struct.unpack_from("<II", b, s[4] + i * 8)
            if info >> 8 < len(dyn) and dyn[info >> 8]:
                got[off] = dyn[info >> 8]
md_arm = capstone.Cs(capstone.CS_ARCH_ARM, capstone.CS_MODE_ARM)
md_thumb = capstone.Cs(capstone.CS_ARCH_ARM, capstone.CS_MODE_THUMB)
md_arm.detail = md_thumb.detail = True
plt = names.get(".plt")
by_addr = {v[0] & ~1: k for k, v in symbols.items()}


def plt_name(addr):
    if not plt or not (plt[3] <= addr < plt[3] + plt[5]):
        return by_addr.get(addr)
    for start in (addr, addr + 4):
        o = file_off(start)
        ins = list(md_arm.disasm(b[o:o + 12], start))
        if len(ins) == 3 and ins[0].mnemonic == "add" and ins[2].mnemonic == "ldr":
            try:
                return got.get(start + 8 + ins[0].operands[2].imm + ins[1].operands[2].imm + ins[2].operands[1].mem.disp)
            except Exception:
                pass
    return None


def text_at(addr):
    o = file_off(addr)
    if o is None:
        return None
    raw = b[o:b.find(b"\0", o)]
    if 3 <= len(raw) < 160 and all(32 <= c < 127 or c == 10 for c in raw):
        return raw.decode().strip()
    return None


for name in sorted(symbols):
    if not any(name.startswith(p) for p in prefixes):
        continue
    start, size = symbols[name]
    thumb = start & 1
    start &= ~1
    md = md_thumb if thumb else md_arm
    reg, lit, codes, copies, texts = {}, {}, [], [], []
    for ins in md.disasm(b[file_off(start):file_off(start) + size], start):
        ops = ins.operands
        pc = (ins.address + 4) & ~3 if thumb else ins.address + 8
        m = ins.mnemonic
        if m in ("movw", "movs", "mov", "mov.w") and len(ops) == 2 and ops[1].type == A.ARM_OP_IMM:
            reg[ops[0].reg] = ops[1].imm & 0xffffffff
        elif m == "movt" and ops[0].reg in reg:
            reg[ops[0].reg] = (reg[ops[0].reg] & 0xffff) | ((ops[1].imm & 0xffff) << 16)
        elif m.startswith("ldr") and len(ops) == 2 and ops[1].type == A.ARM_OP_MEM and ops[1].mem.base == A.ARM_REG_PC:
            o = file_off(pc + ops[1].mem.disp)
            if o is not None:
                lit[ops[0].reg] = struct.unpack_from("<I", b, o)[0]
                reg[ops[0].reg] = lit[ops[0].reg]
        elif m in ("add", "adds") and ops[-1].type == A.ARM_OP_REG and ops[-1].reg == A.ARM_REG_PC and ops[0].reg in lit:
            t = text_at((lit.pop(ops[0].reg) + (ins.address + 4 if thumb else ins.address + 8)) & 0xffffffff)
            if t and t != name and not t.startswith("\x1b") and re.search(r"[A-Za-z]{4}", t) and t not in texts:
                texts.append(t)
        elif m in ("bl", "blx") and ops and ops[0].type == A.ARM_OP_IMM:
            callee = plt_name(ops[0].imm & ~1) or ""
            if "ioctl" in callee and A.ARM_REG_R1 in reg:
                codes.append(reg[A.ARM_REG_R1])
            if callee in ("memcpy", "memset") and A.ARM_REG_R2 in reg:
                copies.append("%s %d" % (callee, reg[A.ARM_REG_R2]))
            for r in (A.ARM_REG_R0, A.ARM_REG_R1, A.ARM_REG_R2, A.ARM_REG_R3):
                reg.pop(r, None)
    code_txt = ", ".join("0x%08x (%s%d bytes)" % (c, {0: "", 1: "in ", 2: "out ", 3: "in/out "}[c >> 30], (c >> 16) & 0x3fff) for c in codes)
    msgs = [t for t in texts if re.search(r"NULL|invalid|Error|param|pst|ps[A-Z]|u32|e[A-Z]", t)][:4]
    print("%-34s %s%s%s" % (name, code_txt or "no kernel request found", (" | " + "; ".join(copies)) if copies else "",
                             (" | " + " / ".join(m[:70] for m in msgs)) if msgs else ""))
