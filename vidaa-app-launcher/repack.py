"""Rebuilds the launcher package with a new copy of one program, changing nothing else.

The TV re-extracts /APPS/re.vidaa-app-launcher.ipk at every boot, so a program change only lasts
if it is inside the package. Usage:
    python repack.py <package in> <package out> <name inside launcher-pkg> <new file>
Example:
    python repack.py build/re.vidaa-app-launcher.ipk build/new.ipk Launcher-psx ../psx/native/psxdfb
Prints the contents of the result with checksums so it can be compared with the original.
"""
import gzip
import hashlib
import io
import sys
import tarfile
import time

src, out_path, member, new_file = sys.argv[1:5]
new_data = open(new_file, "rb").read()
b = open(src, "rb").read()
assert b[:8] == b"!<arch>\n"
parts, off = [], 8
while off < len(b):
    head = b[off:off + 60]
    size = int(head[48:58])
    parts.append([head, b[off + 60:off + 60 + size]])
    off += 60 + size + (size & 1)

now = int(time.time())
replaced = 0
for part in parts:
    if part[0][:16].decode().rstrip() != "data.tar.gz/":
        continue
    old = tarfile.open(fileobj=io.BytesIO(gzip.decompress(part[1])))
    buf = io.BytesIO()
    new = tarfile.open(fileobj=buf, mode="w", format=tarfile.GNU_FORMAT)
    for info in old.getmembers():
        data = old.extractfile(info).read() if info.isfile() else None
        if info.name == "APPS/launcher-pkg/" + member:
            data, info.size, info.mtime = new_data, len(new_data), now
            replaced += 1
        new.addfile(info, io.BytesIO(data) if data is not None else None)
    new.close()
    packed = io.BytesIO()
    with gzip.GzipFile(fileobj=packed, mode="wb", mtime=0, compresslevel=9) as g:
        g.write(buf.getvalue())
    part[1] = packed.getvalue()
    head = part[0]
    part[0] = head[:16] + ("%-12d" % now).encode() + head[28:48] + ("%-10d" % len(part[1])).encode() + head[58:]
assert replaced == 1, "member not found exactly once"

result = b"!<arch>\n" + b"".join(h + d + (b"\n" if len(d) & 1 else b"") for h, d in parts)
open(out_path, "wb").write(result)

off = 8
while off < len(result):
    head = result[off:off + 60]
    name, size = head[:16].decode().rstrip(), int(head[48:58])
    data = result[off + 60:off + 60 + size]
    print(name, size)
    if name.endswith(".tar.gz/"):
        t = tarfile.open(fileobj=io.BytesIO(gzip.decompress(data)))
        for info in t.getmembers():
            d = t.extractfile(info).read() if info.isfile() else b""
            print("   %o %d:%d %8d %s %s" % (info.mode, info.uid, info.gid, info.size, info.name,
                                             hashlib.md5(d).hexdigest() if d else ""))
    off += 60 + size + (size & 1)
print("package", len(result), "bytes, md5", hashlib.md5(result).hexdigest())
