"""Prints what a .wasm file imports and exports. Usage: python wasm_info.py file.wasm"""
import sys

d = open(sys.argv[1], "rb").read()


def leb(i):
    r = s = 0
    while True:
        b = d[i]
        i += 1
        r |= (b & 127) << s
        s += 7
        if not b & 128:
            return r, i


def name(i):
    n, i = leb(i)
    return d[i:i + n].decode(), i + n


i = 8
while i < len(d):
    sid = d[i]
    n, j = leb(i + 1)
    if sid == 2:
        count, k = leb(j)
        for _ in range(count):
            module, k = name(k)
            field, k = name(k)
            kind = d[k]
            k += 1
            if kind != 0:
                raise SystemExit("unexpected non-function import %s.%s" % (module, field))
            _, k = leb(k)
            print("import", module, field)
    if sid == 7:
        count, k = leb(j)
        exports = []
        for _ in range(count):
            field, k = name(k)
            k += 1
            _, k = leb(k)
            exports.append(field)
        print("exports:", ", ".join(exports))
    i = j + n
