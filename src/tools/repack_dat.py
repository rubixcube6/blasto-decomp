#!/usr/bin/env python3
"""Byte-exact repack of BLASTO.DAT + BLASTO.LFS from extracted/ + manifest.

DAT layout (proven): files in LFS traversal order, 4-byte aligned, with
builder-garbage gap bytes between them (captured in the manifest).
LFS: 540 x 24-byte records — preorder-serialized directory child lists;
each dir's `off` = -(first child index), allocated as "next free after the
parent list plus all earlier siblings' complete subtrees". Terminator
records (24,1) and stray record 1 carry captured builder garbage.

Usage: repack_dat.py <extracted_dir> <manifest.json> <out_dir>
"""
import json, os, struct, sys

TERM = (24, 1)


def main():
    src, man_path, outdir = sys.argv[1], sys.argv[2], sys.argv[3]
    m = json.load(open(man_path))
    children = m["children"]               # dir path -> [names in order]
    term_names = {int(k): v for k, v in m["term_names"].items()}
    extra = {int(k): v for k, v in m["extra_records"].items()}
    gaps = {g["offset"]: bytes.fromhex(g["hex"]) for g in m["gaps"]}

    # ---- pack DAT: files in manifest (traversal) order ----
    dat = bytearray()
    order = []                             # (path, offset, size)
    for f in m["files"]:
        off = f["offset"]
        while len(dat) < off:              # gap bytes verbatim
            g = gaps.get(len(dat))
            assert g is not None, "unexpected gap at 0x%X" % len(dat)
            dat += g
        assert len(dat) == off, "gap overshoot at 0x%X" % off
        payload = open(os.path.join(src, f["path"]), "rb").read()
        assert len(payload) == f["size"], "size mismatch %s" % f["path"]
        dat += payload
        order.append((f["path"], off, f["size"]))
    datsz = len(dat)

    # ---- rebuild LFS ----
    # preorder assign: dir's child-list index = free cursor; cursor starts
    # after the parent list + term, advances by each subtree's span.
    n = m["record_count"]
    recs = [None] * n
    for i, hexs in extra.items():          # verbatim junk/head records
        recs[i] = bytes.fromhex(hexs)
    fpos = {p: (o, s) for p, o, s in order}

    def span(path):                        # dir's list span incl. sublists
        c = children[path]
        return len(c) + 1 + sum(span(os.path.join(path, x) if path else x)
                                for x in c
                                if (os.path.join(path, x) if path else x)
                                in children)

    def write_dir(path, at):
        names = children[path]
        free = at + len(names) + 1
        for j, nm in enumerate(names):
            cpath = os.path.join(path, nm) if path else nm
            if cpath in children:          # directory
                recs[at + j] = (nm.encode("latin-1"), -free, 0)
                end = write_dir(cpath, free)
                free += span(cpath)
                assert free == end
            else:                          # file
                recs[at + j] = (nm.encode("latin-1"), *fpos[cpath])
        ti = at + len(names)
        recs[ti] = (bytes.fromhex(term_names[ti]), *TERM)
        return free

    end = write_dir("", 2)
    assert end == n, "record array ends at %d, want %d" % (end, n)

    lfs = bytearray()
    for i, r in enumerate(recs):
        assert r is not None, "record %d unwritten" % i
        if isinstance(r, bytes):           # captured raw record
            lfs += r
        else:
            nm, off, size = r
            nm = nm if isinstance(nm, bytes) else nm.encode("latin-1")
            assert len(nm) <= 16
            lfs += nm.ljust(16, b"\0") + struct.pack("<iI", off, size)

    os.makedirs(outdir, exist_ok=True)
    open(os.path.join(outdir, "BLASTO.DAT"), "wb").write(bytes(dat))
    open(os.path.join(outdir, "BLASTO.LFS"), "wb").write(bytes(lfs))
    print("wrote BLASTO.DAT ({:,} B) + BLASTO.LFS ({:,} B)"
          .format(datsz, len(lfs)))


main()
