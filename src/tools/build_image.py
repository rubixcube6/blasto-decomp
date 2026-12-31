#!/usr/bin/env python3
"""Byte-exact rebuild of the SCUS-94412 disc image.

Sector sources:
  0-15        license area     — donor bytes (Sony license block)
  16          PVD              — generated ISO9660
  17          VD terminator    — generated
  18-21       L/M path tables  — generated from the dir tree
  22+         dir records      — generated
  file extents:
    .XA/.STR  raw CD-XA sector streams — verbatim from the RIFF `data`
              chunk of the pre-master file (each record IS a 2352-byte
              sector, headers included)
    others    MODE2 FORM1 — 2048B data + subhdr + computed EDC/ECC
  tail        header-only zero sectors

Usage: build_image.py <retail_dir> <rebuilt_dir> <layout.json> <out.bin>
  rebuilt_dir contains blasto.bin babes.bin frontend.bin bootup.bin
  init2.bin scus.bin + repack/BLASTO.DAT repack/BLASTO.LFS
"""
import json, os, struct, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cdsector import form1_sector, zero_sector, SS

EXE_MAP = {
    "BABES.EXE": "babes.bin", "BLASTO.EXE": "blasto.bin",
    "BOOTUP.EXE": "bootup.bin", "FRONTEND.EXE": "frontend.bin",
    "INIT2.EXE": "init2.bin", "SCUS_944.12": "scus.bin",
    "BLASTO.DAT": "repack/BLASTO.DAT", "BLASTO.LFS": "repack/BLASTO.LFS",
}


def riff_data(d):
    """Return the raw 2352-byte sector records from RIFF CDXA bytes,
    or None for plain data-view files (raw ENDCAP*.STR, .GRR, .XH…)."""
    if d[:4] != b"RIFF" or d[8:12] != b"CDXA":
        return None
    pos = 12
    while pos < len(d) - 8:
        tag = d[pos:pos + 4]
        sz = struct.unpack_from("<I", d, pos + 4)[0]
        if tag == b"data":
            body = d[pos + 8:pos + 8 + sz]
            assert len(body) % SS == 0, len(body)
            return body
        pos += 8 + sz + (sz & 1)
    raise SystemExit("no data chunk")


# XA system-use trailer for directories and the PVD-embedded root record
DIR_SU = "000000008d555841000000000000"


def direc(lba, size, date7, flags, name, su=""):
    """One ISO9660 dir record (both-endian fields, even-padded) + XA
    system-use trailer (14B: owner-zeros, attr, 'UXA', tail)."""
    nb = name if isinstance(name, bytes) else name.encode("latin-1")
    r = bytearray(33 + len(nb) + (len(nb) % 2 == 0) + len(su) // 2)
    r[0] = len(r)
    r[1] = 0
    struct.pack_into("<I", r, 2, lba)
    struct.pack_into(">I", r, 6, lba)
    struct.pack_into("<I", r, 10, size)
    struct.pack_into(">I", r, 14, size)
    r[18:25] = bytes.fromhex(date7)
    r[25] = flags
    r[26] = r[27] = 0
    struct.pack_into("<H", r, 28, 1)
    struct.pack_into(">H", r, 30, 1)
    r[32] = len(nb)
    r[33:33 + len(nb)] = nb
    r[33 + len(nb) + (len(nb) % 2 == 0):] = bytes.fromhex(su)
    return bytes(r)


def dir_sector(kids, self_lba, parent_lba, self_date, parent_date):
    """'.'/'..' + child records packed into 2048 bytes."""
    out = direc(self_lba, 2048, self_date, 2, b"\x00", DIR_SU) \
        + direc(parent_lba, 2048, parent_date, 2, b"\x01", DIR_SU)
    for k in kids:
        nm = k["name"] + ("" if k["is_dir"] else ";1")
        out += direc(k["lba"], k["size"], k["date"],
                     2 if k["is_dir"] else 0, nm, k["su"])
    return out.ljust(2048, b"\0")


def pvd(layout, nsec, pt_size, lpath_lba, mpath_lba, rootrec):
    """2048-byte primary volume descriptor (ISO9660 standard offsets)."""
    f = layout["pvd"]
    p = bytearray(2048)
    p[0] = 1
    p[1:6] = b"CD001"
    p[6] = 1
    p[8:40] = f["sysid"].encode("latin-1")
    p[40:72] = f["volid"].encode("latin-1")
    struct.pack_into("<I", p, 80, nsec)
    struct.pack_into(">I", p, 84, nsec)
    # 88-119: escape-sequences / unused
    struct.pack_into("<H", p, 120, 1)          # volume set size
    struct.pack_into(">H", p, 122, 1)
    struct.pack_into("<H", p, 124, 1)          # volume sequence number
    struct.pack_into(">H", p, 126, 1)
    struct.pack_into("<H", p, 128, 2048)       # logical block size
    struct.pack_into(">H", p, 130, 2048)
    struct.pack_into("<I", p, 132, pt_size)    # path table size
    struct.pack_into(">I", p, 136, pt_size)
    struct.pack_into("<I", p, 140, lpath_lba)      # L path table
    struct.pack_into("<I", p, 144, lpath_lba + 1)  # L optional
    struct.pack_into(">I", p, 148, mpath_lba)      # M path table
    struct.pack_into(">I", p, 152, mpath_lba + 1)  # M optional
    p[156:190] = rootrec.ljust(34, b"\0")       # root dir record (no SU)
    p[190:318] = bytes.fromhex(f["volset"])
    p[318:446] = f["publisher"].encode("latin-1")
    p[446:574] = f["preparer"].encode("latin-1")
    p[574:702] = f["appid"].encode("latin-1")
    p[702:739] = f["copyright"].encode("latin-1")
    p[739:776] = f["abstract"].encode("latin-1")
    p[776:813] = f["biblio"].encode("latin-1")
    p[813:830] = bytes.fromhex(f["created"])
    p[830:847] = bytes.fromhex(f["modified"])
    p[847:864] = bytes.fromhex(f["expires"])
    p[864:881] = bytes.fromhex(f["effective"])
    p[881] = 1                                  # file structure version
    p[883:1395] = bytes.fromhex(f["app_use"])
    return bytes(p)


def main():
    retail, rebuilt, laypath, out = sys.argv[1:5]
    layout = json.load(open(laypath))
    donor_path = os.path.join(os.path.dirname(laypath), "../../Blasto.bin")
    donor = open(donor_path, "rb").read()
    nsec = layout["nsec"]
    img = bytearray(nsec * SS)

    # license area
    img[:16 * SS] = donor[:16 * SS]

    dirs = layout["dirs"]
    files = layout["files"]

    def emit(lba, secbytes):
        img[lba * SS:(lba + 1) * SS] = secbytes

    # ---- directory record sectors ----
    root_kids = dirs[""]["kids"]
    for path, dd in dirs.items():
        parent = "/".join(path.split("/")[:-1])
        pdata = dir_sector(dd["kids"], dd["lba"],
                           dirs[parent]["lba"] if parent in dirs else 22,
                           dd["date"],
                           dirs[parent]["date"] if parent in dirs
                           else dd["date"])
        emit(dd["lba"], form1_sector(dd["lba"], pdata, endmark=True))

    # ---- path tables: captured L/L-opt/M/M-opt sector payloads ----
    pt_secs = [bytes.fromhex(h) for h in layout["path_tables"]]
    pt_size = len(pt_secs[0].rstrip(b"\0"))

    # ---- root dir record for PVD ----
    rootrec = direc(22, 2048, dirs[""]["date"], 2, b"\x00")

    emit(16, form1_sector(16, pvd(layout, nsec, pt_size, 18, 20, rootrec),
                          submode=0x09))
    vdst = bytearray(2048)
    vdst[0] = 0xFF
    vdst[1:6] = b"CD001"
    vdst[6] = 1
    emit(17, form1_sector(17, bytes(vdst), endmark=True))
    for i, tab in enumerate(pt_secs):
        emit(18 + i, form1_sector(18 + i, tab, endmark=True))

    # ---- file extents ----
    for frec in files:
        path, lba, size = frec["path"], frec["lba"], frec["size"]
        n = (size + 2047) // 2048
        src = EXE_MAP.get(path)
        if src:
            data = open(os.path.join(rebuilt, src), "rb").read()
        else:
            data = open(os.path.join(retail, path), "rb").read()
        body = riff_data(data)
        if body is not None:                  # RIFF CDXA: verbatim sectors
            assert len(body) == n * SS, (path, len(body), n * SS)
            img[lba * SS:(lba + n) * SS] = body
            continue
        assert len(data) == size, (path, len(data), size)
        for i in range(n):
            chunk = data[i * 2048:(i + 1) * 2048].ljust(2048, b"\0")
            emit(lba + i, form1_sector(lba + i, chunk, endmark=(i == n - 1)))

    # ---- every sector still unwritten (inter-extent gaps + the
    #      150-sector tail) is a header-only zero sector ----
    for i in range(nsec):
        if not any(img[i * SS:(i + 1) * SS]):
            emit(i, zero_sector(i))

    open(out, "wb").write(bytes(img))
    print("wrote %s (%d sectors)" % (out, nsec))

    # ---- verify vs donor ----
    nd = 0
    bad = []
    for i in range(nsec):
        a = img[i * SS:(i + 1) * SS]
        b = donor[i * SS:(i + 1) * SS]
        if a != b:
            nd += 1
            if len(bad) < 40:
                off = next(x for x in range(SS) if a[x] != b[x])
                bad.append((i, off))
    print("diff sectors:", nd)
    for i, off in bad:
        print("  sec %d first diff @+0x%X" % (i, off))


main()
