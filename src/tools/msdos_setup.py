#!/usr/bin/env python3
"""Install or verify MS-DOS Player (Takeda Toshiya) under src/sdk/msdos/, the emulator that runs PSYMAKE.EXE and CPE2X.EXE (tools/psymake.sh).

    python3 tools/msdos_setup.py --install [SOURCE]   install the missing files, untouched: msdos.exe (the archive's
                                                      binary/i286_x86/msdos.exe), readme.txt and license/
    python3 tools/msdos_setup.py --verify             check the installed files against the manifest
SOURCE is a local msdos.7z, or a folder laid out like src/sdk/msdos.  Without it the repository's own copy is taken,
third_party/msdos.7z, or, where there is none, the one on the author's site, where each new version replaces the last.
(It is free software, GPL version 2; the archive holds its source.)  src/msdos_manifest.sha1 records the known-good
versions; only files that are all of one of them are installed, and nothing existing is overwritten.  Reading an archive
needs `7z`.
"""
import hashlib, os, shutil, subprocess, sys, tempfile, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.normpath(os.path.join(HERE, '..'))
DEST = os.path.join(SRC, 'sdk', 'msdos')
MANIFEST = os.path.join(SRC, 'msdos_manifest.sha1')
BUNDLED = os.path.normpath(os.path.join(SRC, '..', 'third_party', 'msdos.7z'))
URL = 'https://takeda-toshiya.my.coocan.jp/msdos/msdos.7z'
SUPPLY = ('supply a known-good version yourself: --msdos <its msdos.7z>, or --msdos <a folder holding msdos.exe, '
          'readme.txt and license/>; the accepted checksums are in src/msdos_manifest.sha1')


def sha1(data):
    return hashlib.sha1(data).hexdigest()


def read(path):
    if not os.path.isfile(path):
        return None
    with open(path, 'rb') as f:
        return f.read()


def versions():
    """[{'name', 'archive' (sha1 of msdos.7z), 'files' {rel: sha1}}], in manifest order"""
    out = []
    for line in open(MANIFEST, encoding='utf-8'):
        if not line.strip() or line.startswith('#'):
            continue
        words = line.rstrip('\n').split(None, 2)
        if words[0] == 'version':
            out.append({'name': words[1], 'archive': words[2], 'files': {}})
        else:
            digest, rel = line.rstrip('\n').split(None, 1)
            out[-1]['files'][rel] = digest
    return out


def wrong_files(version, directory):
    """the files of VERSION that are absent from DIRECTORY or differ"""
    found = {rel: read(os.path.join(directory, rel)) for rel in version['files']}
    return sorted(rel for rel, d in version['files'].items() if found[rel] is None or sha1(found[rel]) != d)


def installed():
    """the known-good version that is completely installed, or None"""
    return next((v for v in versions() if not wrong_files(v, DEST)), None)


def verify():
    good = installed()
    if good:
        print('msdos: %d files checked, 0 wrong (version %s)' % (len(good['files']), good['name']))
        return True
    closest = min(versions(), key=lambda v: len(wrong_files(v, DEST)))
    wrong = wrong_files(closest, DEST)
    for rel in wrong:
        print('%s  %s' % ('DIFFERS' if os.path.exists(os.path.join(DEST, rel)) else 'MISSING', rel))
    print('msdos: %d files checked, %d wrong (against version %s, the closest)' % (len(closest['files']), len(wrong),
                                                                               closest['name']))
    return False


def from_folder(directory):
    """(version, {rel: bytes}) from a folder laid out like src/sdk/msdos"""
    for v in versions():
        if not wrong_files(v, directory):
            return v, {rel: read(os.path.join(directory, rel)) for rel in v['files']}
    raise SystemExit('msdos: %s does not hold a known-good version; %s' % (directory, SUPPLY))


def from_archive(archive, tmp):
    """(version, {rel: bytes}) from a msdos.7z, unpacked below the empty directory TMP"""
    digest = sha1(read(archive))
    v = next((v for v in versions() if v['archive'] == digest), None)
    if not v:
        raise SystemExit('msdos: %s has sha1 %s, which is not a known-good version; %s' % (archive, digest, SUPPLY))
    if not shutil.which('7z'):
        raise SystemExit('msdos: `7z` is not installed (needed to unpack msdos.7z)')
    out = os.path.join(tmp, 'x')
    subprocess.check_call(['7z', 'x', '-y', '-o' + out, os.path.abspath(archive)], stdout=subprocess.DEVNULL)
    top = os.path.join(out, 'msdos')
    files = {rel: read(os.path.join(top, 'binary', 'i286_x86', rel) if rel == 'msdos.exe' else os.path.join(top, rel))
             for rel in v['files']}
    bad = sorted(rel for rel, d in v['files'].items() if files[rel] is None or sha1(files[rel]) != d)
    if bad:
        raise SystemExit('msdos: %s: not the recorded files: %s' % (archive, ', '.join(bad)))
    return v, files


def obtain(source=None):
    """(version, {rel: bytes}) from SOURCE (folder or msdos.7z) or, without one, from the repository's copy or a download"""
    if not source and os.path.isfile(BUNDLED):
        source = BUNDLED
    if source and os.path.isdir(source):
        return from_folder(source)
    if source and not os.path.isfile(source):
        raise SystemExit('msdos: no such file or folder: %s' % source)
    with tempfile.TemporaryDirectory(prefix='msdos_dl_') as tmp:
        if not source:
            source = os.path.join(tmp, 'msdos.7z')
            try:
                urllib.request.urlretrieve(URL, source)
            except OSError as e:
                raise SystemExit('msdos: download of %s failed (%s); %s' % (URL, e, SUPPLY))
        return from_archive(source, tmp)


def install(source=None):
    """write the files that are missing; the ones already there must belong to the same version"""
    if installed():
        return verify()
    version, files = obtain(source)
    clash = [rel for rel in files
             if os.path.lexists(os.path.join(DEST, rel)) and read(os.path.join(DEST, rel)) != files[rel]]
    if clash:
        raise SystemExit('msdos: nothing written; these installed files differ from version %s and are never '
                         'overwritten: %s (in %s): move them away yourself' % (version['name'], ', '.join(clash), DEST))
    for rel, data in files.items():
        full = os.path.join(DEST, rel)
        if not os.path.lexists(full):
            os.makedirs(os.path.dirname(full), exist_ok=True)
            with open(full, 'xb') as f:
                f.write(data)
    return verify()


if __name__ == '__main__':
    if '--install' in sys.argv:
        rest = sys.argv[sys.argv.index('--install') + 1:]
        ok = install(rest[0] if rest else None)
    else:
        ok = verify()
    sys.exit(0 if ok else 1)
