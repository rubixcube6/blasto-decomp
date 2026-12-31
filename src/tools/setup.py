#!/usr/bin/env python3
"""One-time setup of a fresh machine from your own discs: everything the build reads that the repository does not carry.

From your Blasto (SCUS-94412) disc image it writes, under the repository root:

    Blasto.bin, Blasto.cue          the disc image (the image step's compare target and licence-sector donor)
    Blasto Retail Game/             every file of the disc; the interleaved CD-XA streams (.XA, most .STR) as RIFF CDXA
                                    files holding their raw 2352-byte sectors, the others as their 2048-byte sector data
    exe_staging/                    the six EXEs (what each build is compared with)
    extracted/                      the files inside BLASTO.DAT, by the directory tree in BLASTO.LFS
    exe_assets/init2/dongle.tim     the TIM that INIT2's datafile.asm includes (cut from INIT2.EXE)

and then installs the PsyQ SDKs (tools/sdk_setup.py, from your two PsyQ CDs) under src/sdk/ and MS-DOS Player
(tools/msdos_setup.py, from third_party/msdos.7z) under src/sdk/msdos/.  Every file is checked against a recorded
checksum (src/game_manifest.sha1, src/sdk_manifest.sha1, src/msdos_manifest.sha1).  Nothing existing is overwritten or
deleted: a file that is already there must match, otherwise setup stops and names it.  The game and SDK files belong to
their owners and are never committed.

usage (from the repository root):
  python3 src/tools/setup.py --disc Blasto.cue --psyq40 SRC --psyq41 SRC
  python3 src/tools/setup.py --verify                 check the machine: the host tools, every installed file against its
                                                      checksum, and that Wine runs PsyQ's compilers (the build checks
                                                      none of this)
  --disc PATH            your disc image: the .cue, or the raw .bin (2352-byte sectors) it names
  --psyq40/--psyq41 SRC  PsyQ 4.0 / 4.1 CD: its downloaded archive (.zip or .rar), the image of its data track (.iso or
                         raw .bin) or a directory holding the CD's files.  Needed only while that SDK is not installed.
  --msdos SRC            install MS-DOS Player from SRC, a local msdos.7z or a folder laid out like src/sdk/msdos,
                         instead of the repository's own copy (third_party/msdos.7z)
  --root DIR             write the same layout under DIR instead of the repository root (checksums stay the tracked ones)
  --write-manifest       (maintainers) record the checksums of the installed game files in src/game_manifest.sha1
Needs: Python 3.8 or newer (standard library only); `7z` to unpack MS-DOS Player's archive; the system's libarchive
for a .rar.  Setup also reports any tool the build will miss (tools/host_check.py).
A .zip or .rar is unpacked into the system temp directory (TMPDIR), about 700 MB for the 4.1 CD.
"""
import argparse, hashlib, os, struct, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import cd_archive, host_check, msdos_setup, sdk_setup

SRC = os.path.normpath(os.path.join(HERE, '..'))
REPO = os.path.normpath(os.path.join(SRC, '..'))
MANIFEST = os.path.join(SRC, 'game_manifest.sha1')

IMAGE = 'Blasto.bin'
CUE = 'Blasto.cue'
CUE_TEXT = b'FILE "Blasto.bin" BINARY\r\n  TRACK 01 MODE2/2352\r\n    INDEX 01 00:00:00\r\n'
GAME = 'Blasto Retail Game'
STAGING = 'exe_staging'
EXTRACTED = 'extracted'
EXES = ('BABES.EXE', 'BLASTO.EXE', 'BOOTUP.EXE', 'FRONTEND.EXE', 'INIT2.EXE', 'SCUS_944.12')
TIM = 'exe_assets/init2/dongle.tim'
TIM_OFFSET, TIM_SIZE = 2048, 131092
GAME_TOPS = (GAME, STAGING, EXTRACTED, 'exe_assets')

RAW = 2352
XA_FORM2_OR_INTERLEAVED = 0x1000 | 0x2000          # attribute bits of a directory record's CD-XA system-use field


def sha1(data):
    return hashlib.sha1(data).hexdigest()


def file_sha1(path):
    h = hashlib.sha1()
    with open(path, 'rb') as f:
        while chunk := f.read(1 << 20):
            h.update(chunk)
    return h.hexdigest()


def manifest():
    if not os.path.exists(MANIFEST):
        raise SystemExit('missing %s' % MANIFEST)
    out = {}
    for line in open(MANIFEST, encoding='utf-8'):
        if line.strip() and not line.startswith('#'):
            digest, rel = line.rstrip('\n').split(None, 1)
            out[rel] = digest
    return out


# --- the disc image ---

def image_path(path):
    """the raw .bin behind PATH (a .cue names it, relative to itself)"""
    if not os.path.isfile(path):
        raise SystemExit('setup: no disc image at %s' % path)
    if not path.lower().endswith('.cue'):
        return path
    for line in open(path, encoding='latin-1'):
        words = line.strip()
        if words.upper().startswith('FILE '):
            name = words[5:].rsplit(None, 1)[0].strip().strip('"')
            full = os.path.join(os.path.dirname(os.path.abspath(path)), name)
            if not os.path.isfile(full):
                raise SystemExit('setup: %s names %s, which is not beside it' % (path, name))
            return full
    raise SystemExit('setup: %s has no FILE line' % path)


def disc_files(iso, record, prefix=''):
    """yield (path, lba, size, XA system-use field) for every file below a directory record"""
    for s in range((record['len'] + 2047) // 2048):
        sector = iso.sector(record['lba'] + s)
        i = 0
        while i < 2048 and sector[i]:
            r = sector[i:i + sector[i]]
            i += sector[i]
            name_len = r[32]
            if name_len == 1 and r[33] in (0, 1):                   # "." and ".."
                continue
            entry = sdk_setup.Iso.record(r)
            if entry['dir']:
                yield from disc_files(iso, entry, prefix + entry['name'] + '/')
            else:
                su = r[33 + name_len + (name_len % 2 == 0):]
                yield prefix + entry['name'], entry['lba'], entry['len'], su


def read_disc_file(iso, lba, size, su):
    sectors = (size + 2047) // 2048
    attributes = struct.unpack_from('>H', su, 4)[0] if len(su) >= 14 else 0
    if not attributes & XA_FORM2_OR_INTERLEAVED:
        return b''.join(iso.sector(lba + s) for s in range(sectors))[:size]
    iso.f.seek(lba * RAW)
    body = iso.f.read(sectors * RAW)
    fmt = su[:14] + b'\0\0'
    chunks = b'CDXA' + b'fmt ' + struct.pack('<I', len(fmt)) + fmt + b'data' + struct.pack('<I', len(body)) + body
    return b'RIFF' + struct.pack('<I', len(chunks)) + chunks


def dat_files(lfs, dat):
    """yield (path, bytes) for every file in BLASTO.DAT: BLASTO.LFS is 24-byte records (name[16], s32 offset, u32 size),
    each directory's child list ending in (24, 1); a negative offset is minus the index of a subdirectory's first record"""
    records = [(lfs[i:i + 16].split(b'\0')[0].decode('latin-1'), *struct.unpack_from('<iI', lfs, i + 16))
               for i in range(0, len(lfs), 24)]

    def walk(i, prefix):
        while i < len(records):
            name, offset, size = records[i]
            if (offset, size) == (24, 1):
                return
            if offset < 0:
                yield from walk(-offset, prefix + name + '/')
            else:
                yield prefix + name, dat[offset:offset + size]
            i += 1

    yield from walk(-records[0][1], '')


def produce(image):
    """yield (root-relative path, bytes) for every game file, from the verified disc image"""
    iso = sdk_setup.Iso(image)
    disc = {}
    for path, lba, size, su in disc_files(iso, iso.root):
        data = read_disc_file(iso, lba, size, su)
        yield GAME + '/' + path, data
        if path in EXES or path in ('BLASTO.DAT', 'BLASTO.LFS'):
            disc[path] = data
    for name in EXES:
        yield STAGING + '/' + name, disc[name]
    for path, data in dat_files(disc['BLASTO.LFS'], disc['BLASTO.DAT']):
        yield EXTRACTED + '/' + path, data
    yield TIM, disc['INIT2.EXE'][TIM_OFFSET:TIM_OFFSET + TIM_SIZE]
    yield CUE, CUE_TEXT
    with open(image, 'rb') as f:
        yield IMAGE, f.read()


def write_new(full, data):
    """create a file that does not exist yet; an interrupted run leaves no half-written file under the final name"""
    os.makedirs(os.path.dirname(full), exist_ok=True)
    part = full + '.setup-part'
    with open(part, 'wb') as f:
        f.write(data)
    if os.path.lexists(full):
        raise SystemExit('setup: %s appeared while writing it; nothing overwritten (the new copy is %s)' % (full, part))
    os.rename(part, full)


def check_game(root, want):
    """(missing, differing) root-relative paths"""
    missing, differing = [], []
    for rel, digest in sorted(want.items()):
        full = os.path.join(root, rel)
        if not os.path.exists(full):
            missing.append(rel)
        elif not os.path.isfile(full) or file_sha1(full) != digest:
            differing.append(rel)
    return missing, differing


def setup_game(root, disc):
    want = manifest()
    missing, differing = check_game(root, want)
    if differing:
        for rel in differing:
            print('DIFFERS  ' + os.path.join(root, rel))
        raise SystemExit('setup: the files above differ from the recorded checksums; nothing was written.  Setup never '
                         'overwrites: move them away yourself and run it again.')
    if not missing:
        print('game: %d files already in place and correct' % len(want))
        return True
    if not disc:
        print('game: %d of %d files missing (first: %s); pass --disc <your Blasto .cue or .bin>'
              % (len(missing), len(want), missing[0]))
        return False
    image = image_path(disc)
    if file_sha1(image) != want[IMAGE]:
        raise SystemExit('setup: %s is not the expected dump (sha1 %s, redump crc32 9bd04ccf, one MODE2/2352 track)'
                         % (image, want[IMAGE]))
    todo, written, seen = set(missing), 0, set()
    for rel, data in produce(image):
        if want.get(rel) != sha1(data):
            raise SystemExit('setup: extracted %s does not match src/game_manifest.sha1' % rel)
        seen.add(rel)
        if rel in todo:
            write_new(os.path.join(root, rel), data)
            written += 1
    if seen != set(want):
        raise SystemExit('setup: the disc did not yield: %s' % ', '.join(sorted(set(want) - seen)))
    print('game: %d files written, %d already in place -> %s' % (written, len(want) - written, root))
    return True


# --- the SDKs and MS-DOS Player, by their own scripts ---

def sdk_manifest():
    """{path under src/sdk: sha1}"""
    rows = (l.split(None, 1) for l in open(sdk_setup.MANIFEST).read().splitlines() if l and not l.startswith('#'))
    return {rel: digest for digest, rel in rows}


def cd_files(source):
    """[(CD-relative path, bytes)] of the wanted trees, from a CD's download archive, data track or directory"""
    if not os.path.exists(source):
        raise SystemExit('setup: no PsyQ CD at %s' % source)
    if os.path.isfile(source) and source.lower().endswith(cd_archive.ARCHIVES):
        print('sdk: unpacking the data track of %s' % source)
        with tempfile.TemporaryDirectory(prefix='psyq_cd_') as tmp:
            return list(sdk_setup.files_from(cd_archive.data_track(source, tmp)))
    return list(sdk_setup.files_from(source))


def setup_sdk(sources):
    """Install the missing files of each release from sources[key] (not sdk_setup.py's own install, which replaces a
    release folder).  A source is used only if every file it offers is the recorded one."""
    want = sdk_manifest()
    ok = True
    for key, release in sdk_setup.RELEASES.items():
        todo = {rel for rel in want if rel.startswith(release + '/')
                and not os.path.exists(os.path.join(sdk_setup.SDK, rel))}
        if not todo:
            continue
        if not sources[key]:
            print('sdk: %s: %d files missing; pass --%s SRC (your %s CD)' % (release, len(todo), key, release))
            ok = False
            continue
        files = {release + '/' + rel: data for rel, data in cd_files(sources[key])}
        wrong = sorted(rel for rel, data in files.items() if want.get(rel) != sha1(data))
        wrong += sorted(todo - set(files))
        if wrong:
            raise SystemExit('setup: %s is not the recorded %s CD (%d files wrong or absent, first: %s); no SDK file '
                             'written' % (sources[key], release, len(wrong), wrong[0]))
        for rel in sorted(todo):
            write_new(os.path.join(sdk_setup.SDK, rel), files[rel])
        print('%s: %d files written -> %s' % (release, len(todo), os.path.join(sdk_setup.SDK, release)))
    return ok and sdk_setup.verify()


def setup_msdos(source):
    """source: a msdos.7z or a folder laid out like src/sdk/msdos, or None for the repository's copy (or a download).  Either way only the files of a
    known-good version (src/msdos_manifest.sha1) are installed, and nothing existing is overwritten."""
    try:
        return msdos_setup.install(source)
    except (SystemExit, OSError, subprocess.CalledProcessError) as e:
        print(e)
        return False


def verify(root):
    want = manifest()
    missing, differing = check_game(root, want)
    for rel in missing:
        print('MISSING  ' + rel)
    for rel in differing:
        print('DIFFERS  ' + rel)
    extra = 0
    for top in GAME_TOPS:
        for base, _, names in os.walk(os.path.join(root, top)):
            for n in names:
                rel = os.path.relpath(os.path.join(base, n), root).replace(os.sep, '/')
                if rel not in want:
                    print('EXTRA    ' + rel)
                    extra += 1
    print('game: %d files checked, %d wrong, %d not in the manifest' % (len(want), len(missing) + len(differing), extra))
    ok = not (missing or differing or extra)
    ok = host_check.check() and ok
    ok = sdk_setup.verify() and ok
    ok = msdos_setup.verify() and ok
    ok = host_check.check_compilers(sdk_setup.SDK) and ok
    ok = host_check.check_psymake() and ok
    print('verify: ok' if ok else 'verify: FAILED (see above)')
    return ok


def write_manifest(root):
    rels = [IMAGE, CUE]
    for top in GAME_TOPS:
        for base, _, names in os.walk(os.path.join(root, top)):
            rels += [os.path.relpath(os.path.join(base, n), root).replace(os.sep, '/') for n in names]
    header = [l for l in open(MANIFEST, encoding='utf-8') if l.startswith('#')]
    with open(MANIFEST, 'w', encoding='utf-8') as f:
        f.writelines(header)
        for rel in sorted(rels):
            f.write('%s  %s\n' % (file_sha1(os.path.join(root, rel)), rel))
    print('wrote %s (%d files)' % (MANIFEST, len(rels)))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--disc'); ap.add_argument('--psyq40'); ap.add_argument('--psyq41'); ap.add_argument('--msdos')
    ap.add_argument('--root', default=REPO)
    ap.add_argument('--verify', action='store_true'); ap.add_argument('--write-manifest', action='store_true')
    a = ap.parse_args()
    root = os.path.abspath(a.root)
    sdk_setup.SDK = os.path.join(root, 'src', 'sdk')
    msdos_setup.DEST = os.path.join(root, 'src', 'sdk', 'msdos')
    if a.write_manifest:
        write_manifest(root)
        return
    if a.verify:
        sys.exit(0 if verify(root) else 1)
    rar = any(s and s.lower().endswith('.rar') for s in (a.psyq40, a.psyq41))
    unpack = not msdos_setup.installed() and not (a.msdos and os.path.isdir(a.msdos))
    ok = host_check.check(need_7z=unpack, need_libarchive=rar)
    ok = setup_game(root, a.disc) and ok
    ok = setup_sdk({'psyq40': a.psyq40, 'psyq41': a.psyq41}) and ok
    ok = setup_msdos(a.msdos) and ok
    print('setup: complete' if ok else 'setup: INCOMPLETE (see above)')
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
