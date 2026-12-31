#!/usr/bin/env python3
"""Put the PsyQ SDKs in place, untouched, one folder per release:

    src/sdk/psyq-4.0/   from the US "Programmer Tools - Run-time Library 4.0" CD (Release 2.0)
    src/sdk/psyq-4.1/   from the US "Programmer Tools Runtime Library 4.1" CD (Release 2.1, DTL-S2002, Dec 1997)

Each folder mirrors the CD's own directories (GNU, PSSN/BIN, PSX/BIN, PSX/INCLUDE, PSX/LIB) with the CD's file names and bytes;
nothing is renamed, merged or patched.  The build picks pieces by path (src/config/SN.INI; tools/ccpsx.sh runs one tool by hand).
The SDKs are Sony/SN Systems property and are never committed (src/sdk/ is gitignored): you supply your own discs.

usage:
  sdk_setup.py --psyq40 SRC --psyq41 SRC      extract and verify against src/sdk_manifest.sha1
  sdk_setup.py --verify                       re-check what is installed
  sdk_setup.py --write-manifest               (maintainers) record the checksums of what is installed
SRC is a CD image of the data track — .iso (2048-byte sectors) or raw .bin (2352-byte sectors) — or a directory holding the
CD's files (a mounted disc).  Only the Python standard library is needed.
"""
import argparse, hashlib, os, shutil, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
SDK = os.path.join(HERE, '..', 'sdk')
MANIFEST = os.path.join(HERE, '..', 'sdk_manifest.sha1')
TREES = ('GNU', 'PSSN/BIN', 'PSX/BIN', 'PSX/INCLUDE', 'PSX/LIB')
RELEASES = {'psyq40': 'psyq-4.0', 'psyq41': 'psyq-4.1'}


class Iso:
    """Minimal ISO9660 reader over a 2048-byte-sector .iso or a raw 2352-byte-sector .bin."""

    def __init__(self, path):
        self.f = open(path, 'rb')
        head = self.f.read(16)
        if head[:12] == b'\x00' + b'\xff' * 10 + b'\x00':       # raw sector sync pattern
            self.size, self.skip = 2352, (24 if head[15] == 2 else 16)
        else:
            self.size, self.skip = 2048, 0
        pvd = self.sector(16)
        if pvd[1:6] != b'CD001':
            raise SystemExit('%s: not an ISO9660 data track' % path)
        self.root = self.record(pvd[156:190])

    def sector(self, lba):
        self.f.seek(lba * self.size + self.skip)
        return self.f.read(2048)

    @staticmethod
    def record(r):
        name = r[33:33 + r[32]].decode('ascii', 'replace').split(';')[0].rstrip('.')
        return {'lba': struct.unpack_from('<I', r, 2)[0], 'len': struct.unpack_from('<I', r, 10)[0], 'dir': bool(r[25] & 2), 'name': name}

    def listdir(self, d):
        out = []
        for s in range((d['len'] + 2047) // 2048):
            sec = self.sector(d['lba'] + s)
            i = 0
            while i < 2048 and sec[i]:
                r = sec[i:i + sec[i]]
                if r[32] != 1 or r[33] not in (0, 1):          # skip "." and ".."
                    out.append(self.record(r))
                i += sec[i]
        return out

    def find(self, path):
        d = self.root
        for part in path.split('/'):
            d = next((e for e in self.listdir(d) if e['name'].upper() == part.upper() and e['dir']), None)
            if d is None:
                return None
        return d

    def read(self, e):
        return b''.join(self.sector(e['lba'] + s) for s in range((e['len'] + 2047) // 2048))[:e['len']]

    def walk(self, d, rel):
        for e in self.listdir(d):
            p = rel + '/' + e['name']
            if e['dir']:
                yield from self.walk(e, p)
            else:
                yield p, self.read(e)


def files_from(src):
    """yield (CD-relative path, bytes) for every file under the wanted trees"""
    if os.path.isdir(src):
        for tree in TREES:
            top = os.path.join(src, tree)
            if not os.path.isdir(top):
                raise SystemExit('%s: no %s directory — is this the CD root?' % (src, tree))
            for base, _, names in os.walk(top):
                for n in names:
                    full = os.path.join(base, n)
                    yield os.path.relpath(full, src).replace(os.sep, '/').upper(), open(full, 'rb').read()
    else:
        iso = Iso(src)
        for tree in TREES:
            d = iso.find(tree)
            if d is None:
                raise SystemExit('%s: no /%s on this disc' % (src, tree))
            yield from iso.walk(d, tree)


def installed(release):
    top = os.path.join(SDK, release)
    for base, _, names in os.walk(top):
        for n in names:
            full = os.path.join(base, n)
            yield os.path.relpath(full, SDK).replace(os.sep, '/'), full


def sha1(path):
    return hashlib.sha1(open(path, 'rb').read()).hexdigest()


def verify():
    if not os.path.exists(MANIFEST):
        raise SystemExit('missing %s' % MANIFEST)
    want = dict(reversed(l.split(None, 1)) for l in open(MANIFEST).read().splitlines() if l and not l.startswith('#'))
    bad = 0
    for rel, digest in sorted(want.items()):
        full = os.path.join(SDK, rel)
        if not os.path.exists(full):
            print('MISSING  ' + rel); bad += 1
        elif sha1(full) != digest:
            print('DIFFERS  ' + rel); bad += 1
    extra = [rel for r in RELEASES.values() for rel, _ in installed(r) if rel not in want]
    for rel in extra:
        print('EXTRA    ' + rel)
    print('sdk: %d files checked, %d wrong, %d not in the manifest' % (len(want), bad, len(extra)))
    return bad == 0 and not extra


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--psyq40'); ap.add_argument('--psyq41')
    ap.add_argument('--verify', action='store_true'); ap.add_argument('--write-manifest', action='store_true')
    a = ap.parse_args()
    for key, release in RELEASES.items():
        src = getattr(a, key)
        if not src:
            continue
        top = os.path.join(SDK, release)
        if os.path.exists(top):
            shutil.rmtree(top)
        n = 0
        for rel, data in files_from(src):
            full = os.path.join(top, rel)
            os.makedirs(os.path.dirname(full), exist_ok=True)
            open(full, 'wb').write(data); n += 1
        print('%s: %d files -> %s' % (release, n, os.path.normpath(top)))
    if a.write_manifest:
        rows = sorted((rel, sha1(full)) for r in RELEASES.values() for rel, full in installed(r))
        with open(MANIFEST, 'w') as f:
            f.write('# sha1 of every file src/tools/sdk_setup.py installs under src/sdk/ (CD-relative paths).  Checksums only: no SDK content.\n')
            for rel, d in rows:
                f.write('%s  %s\n' % (d, rel))
        print('wrote %s (%d files)' % (os.path.normpath(MANIFEST), len(rows)))
    elif a.psyq40 or a.psyq41 or a.verify:
        sys.exit(0 if verify() else 1)
    else:
        ap.print_help()


if __name__ == '__main__':
    main()
