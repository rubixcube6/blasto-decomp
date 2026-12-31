#!/usr/bin/env python3
"""PsyQ .LIB archive reader.

Layout: b"LIB\\x01" then members back-to-back:
  +0  name[8]  (space padded, e.g. b"PAD     ")
  +8  date u32
  +12 hdr_len u32   (member start -> LNK object start)
  +16 size u32      (whole member incl. header)
  +20 exported symbols: (u8 len, bytes)* terminated by len 0
  +hdr_len  SN LNK object (b"LNK\\x02"...)

Usage: psylib.py list LIB
       psylib.py extract LIB MEMBER OUT.OBJ
"""
import struct, sys


def members(path):
    d = open(path, "rb").read()
    assert d[:4] == b"LIB\x01", path
    pos = 4
    while pos < len(d):
        name = d[pos:pos + 8].decode("latin-1").rstrip()
        hdr, size = struct.unpack_from("<II", d, pos + 12)
        syms, p = [], pos + 20
        while d[p]:
            syms.append(d[p + 1:p + 1 + d[p]].decode("latin-1"))
            p += 1 + d[p]
        yield name, syms, d[pos + hdr:pos + size]
        pos += size


def main():
    cmd, lib = sys.argv[1], sys.argv[2]
    if cmd == "list":
        for name, syms, obj in members(lib):
            print("%-8s %6d  %s" % (name, len(obj), " ".join(syms)))
    elif cmd == "extract":
        for name, syms, obj in members(lib):
            if name == sys.argv[3]:
                open(sys.argv[4], "wb").write(obj)
                return
        raise SystemExit("no member " + sys.argv[3])


if __name__ == "__main__":
    main()
