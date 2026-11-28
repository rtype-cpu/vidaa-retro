"""Builds the launcher daemon and its install package (re.vidaa-app-launcher.ipk).

    python build_launcher.py [--token <your own secret>] [--allowlist FILE] [--program Launcher-xyz ...]
                             [--zig PATH] [--out re.vidaa-app-launcher.ipk]

--token      leave it out for a daemon that reads its token from /APPS/launcher/token on the TV (the
             installer writes that file; such a build holds no secret and can be shared). Or give
             one (letters and digits, 16 to 60 long) to compile it into the daemon as before: then
             never publish the daemon or package you built.
--allowlist  the list of programs that may be started (default: package/allowlist.example)
--program    a program file named Launcher-<name> to carry inside the package (repeatable). Large
             programs are better copied to /APPS/launcher/bin on the TV by hand: they stay there.
--zig        the Zig compiler (default: ../tools/zig/zig-x86_64-windows-0.17.1/zig.exe, else "zig")

The daemon is built static for 64-bit ARM (aarch64-linux-musl), as the TV's kernel is 64-bit; it does
not use the TV's libraries. The package layout is the one the TV's installer accepted on the test TV:
an "ar" archive of debian-binary, control.tar.gz (./control, ./postinst) and data.tar.gz
(APPS/launcher-pkg/...), everything owned by root.
"""
import argparse
import gzip
import io
import os
import re
import subprocess
import tarfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
a = argparse.ArgumentParser()
a.add_argument("--token", default=None)
a.add_argument("--allowlist", default=os.path.join(HERE, "package", "allowlist.example"))
a.add_argument("--program", action="append", default=[])
a.add_argument("--zig", default=None)
a.add_argument("--out", default=os.path.join(HERE, "re.vidaa-app-launcher.ipk"))
args = a.parse_args()

if args.token is not None and (not re.fullmatch(r"[A-Za-z0-9]{16,60}", args.token) or args.token == "change-me"):
    raise SystemExit("--token must be 16 to 60 letters and digits of your own choosing")
for p in args.program:
    if not re.fullmatch(r"Launcher-[A-Za-z0-9_-]{1,32}", os.path.basename(p)):
        raise SystemExit("program files must be named Launcher-<name>: " + p)

zig = args.zig
if not zig:
    bundled = os.path.join(HERE, "..", "tools", "zig", "zig-x86_64-windows-0.17.1", "zig.exe")
    zig = bundled if os.path.exists(bundled) else "zig"
daemon = os.path.join(HERE, "vidaa-app-launcher")
r = subprocess.run([zig, "cc", "-target", "aarch64-linux-musl", "-static", "-O2", "-s",
                    ] + (['-DTOKEN="%s"' % args.token] if args.token else []) + ["-o", daemon, os.path.join(HERE, "daemon.c")],
                   capture_output=True, text=True)
if r.returncode:
    raise SystemExit("the daemon did not compile:\n" + r.stderr[:3000])

now = int(time.time())


def unix_text(path):                      # a script with Windows line ends would not run on the TV
    return open(path, "rb").read().replace(b"\r\n", b"\n")


def tar_gz(members):
    """members: (name, bytes or None for a folder, mode)"""
    raw = io.BytesIO()
    with tarfile.open(fileobj=raw, mode="w", format=tarfile.GNU_FORMAT) as t:
        for name, data, mode in members:
            info = tarfile.TarInfo(name)
            info.mode, info.mtime, info.uid, info.gid, info.uname, info.gname = mode, now, 0, 0, "", ""
            if data is None:
                info.type = tarfile.DIRTYPE
                t.addfile(info)
            else:
                info.size = len(data)
                t.addfile(info, io.BytesIO(data))
    out = io.BytesIO()
    with gzip.GzipFile(fileobj=out, mode="wb", mtime=now) as g:
        g.write(raw.getvalue())
    return out.getvalue()


control = tar_gz([(".", None, 0o755),
                  ("./control", unix_text(os.path.join(HERE, "package", "control")), 0o644),
                  ("./postinst", unix_text(os.path.join(HERE, "package", "postinst")), 0o755)])
data_members = [("APPS", None, 0o755), ("APPS/launcher-pkg", None, 0o755),
                ("APPS/launcher-pkg/allowlist", unix_text(args.allowlist), 0o644)]
for p in args.program:
    data_members.append(("APPS/launcher-pkg/" + os.path.basename(p), open(p, "rb").read(), 0o644))
data_members.append(("APPS/launcher-pkg/vidaa-app-launcher", open(daemon, "rb").read(), 0o644))
data = tar_gz(data_members)

with open(args.out, "wb") as f:
    f.write(b"!<arch>\n")
    for name, body in (("debian-binary", b"2.0\n"), ("control.tar.gz", control), ("data.tar.gz", data)):
        head = "%-16s%-12d%-6d%-6d%-8s%-10d`\n" % (name + "/", now, 0, 0, "100644", len(body))
        assert len(head) == 60
        f.write(head.encode("ascii") + body + (b"\n" if len(body) % 2 else b""))
print("daemon: %s (%d bytes)" % (daemon, os.path.getsize(daemon)))
print("package: %s (%d bytes)" % (args.out, os.path.getsize(args.out)))
print("Both contain your token. Keep them private." if args.token else
      "No token inside: the daemon reads it from /APPS/launcher/token on the TV. These two files can be shared.")
