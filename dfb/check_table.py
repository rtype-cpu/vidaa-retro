"""Pairs each slot of a dumped interface with the public method name and what the function calls.
Usage: python check_table.py dump.txt libdirectfb.so InterfaceName [method,method...]
"""
import glob
import os
import re
import subprocess
import sys

here = os.path.dirname(os.path.abspath(__file__))
dump, library, name = sys.argv[1:4]
wanted = sys.argv[4].split(",") if len(sys.argv) > 4 else None
header = open(os.path.join(here, "gen", "directfb.h"), encoding="latin-1").read()
body = re.search(r"DEFINE_INTERFACE\(\s*%s\s*,(.*?)\n\)" % name, header, re.S).group(1)
methods = ["AddRef", "Release"] + re.findall(r"\(\*(\w+)\)\s*\(", body)
slots = {}
for line in open(dump, errors="replace"):
    m = re.match(r"slot %s (\d+) offset ([0-9a-f]+) " % name, line)
    if m:
        slots[int(m.group(1))] = m.group(2)
print(name, "slots with functions:", len(slots), "| public methods:", len(methods), "| first function slot:", min(slots))
offsets = sorted(int(v, 16) & ~1 for v in slots.values())
out = subprocess.run([sys.executable, "-I", os.path.join(here, "..", "tools", "elf_calls.py"), library,
                      ",".join(slots[k] for k in sorted(slots))], capture_output=True, text=True).stdout.split("\n")
noise = {"pthread_mutex_lock", "pthread_mutex_unlock", "__printf_chk", "usleep", "__stack_chk_fail"}
for k, line in zip(sorted(slots), out):
    i = k - 3
    method = methods[i] if 0 <= i < len(methods) else "-"
    if wanted and method not in wanted:
        continue
    calls = [c for c in line.split(": ", 1)[-1].split(", ") if c not in noise]
    print("%3d %-26s %s" % (k, method, ", ".join(calls[:6])[:200]))
