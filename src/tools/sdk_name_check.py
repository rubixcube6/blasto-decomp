#!/usr/bin/env python3
"""Hard rule: game-own C functions must not reuse a PsyQ SDK name.

Scans every function *definition* in the source folders (engine/ and the six
programs' folders, FOLDERS) against every
export of every sdk/psyq-4.1/PSX/LIB/*.LIB member.  An own-code function named
after an SDK export claims to be that SDK function; unless it is,
it collides with the SDK header (BOOTUP's coined 4-arg CdReadFile
blocked <libcd.h>) and misleads readers.

Lists (sdk_name_check.txt, one `name  reason` per line):
  allow    <name>  — the name is forced (compiler/linker-required)
  pending  <name>  — known legacy violation, queued for rename;
                     must only ever shrink.
Exit 1 on any collision in neither list, or a stale list entry.
Usage: tools/sdk_name_check.py [-v]
"""
import glob, os, re, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import psylib

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
# every folder with our own code (BABES builds blasto/'s files)
FOLDERS = ('engine', 'blasto', 'frontend', 'init2', 'scus', 'bootup')
LIST = os.path.join(ROOT, 'tools', 'sdk_name_check.txt')
DEF = re.compile(r'^(?!static\b|typedef\b|extern\b|return\b|else\b)'
                 r'[A-Za-z_][\w \t\*]*?\b([A-Za-z_]\w*)\s*\([^;{]*\)\s*(?:\{|$)',
                 re.M)
KEYWORDS = {'if', 'while', 'for', 'switch', 'return', 'sizeof'}


def sdk_exports():
    # part of the comparison, not of the build: without the SDK's libraries there are no export names to compare with, and
    # the check would pass vacuously, so it fails instead
    probe = os.path.join(ROOT, 'sdk/psyq-4.1/PSX/LIB/LIBAPI.LIB')
    if not os.path.isfile(probe):
        raise SystemExit('sdk_name_check: missing %s: no SDK export names to check against '
                         '(python3 src/tools/setup.py --verify)' % os.path.normpath(probe))
    out = {}
    for lib in sorted(glob.glob(os.path.join(ROOT, 'sdk/psyq-4.1/PSX/LIB/*.LIB'))):
        for member, syms, _ in psylib.members(lib):
            for s in syms:
                out.setdefault(s, '%s:%s' % (os.path.basename(lib), member))
    return out


def own_defs():
    out = {}
    files = []
    for folder in FOLDERS:
        if not os.path.isdir(os.path.join(ROOT, folder)):       # a folder that is not there would pass unread
            raise SystemExit('sdk_name_check: missing folder %s' % folder)
        files += glob.glob(os.path.join(ROOT, folder, '**/*.c'), recursive=True)
    for f in sorted(files):
        src = re.sub(r'/\*.*?\*/', '', open(f, errors='ignore').read(),
                     flags=re.S)
        for m in DEF.finditer(src):
            if m.group(1) not in KEYWORDS:
                out.setdefault(m.group(1), set()).add(
                    os.path.relpath(f, ROOT))
    return out


def load_list():
    allow, pending = {}, {}
    for line in open(LIST):
        line = line.split('#', 1)[0].strip()
        if line:
            kind, name, *why = line.split(None, 2)
            (allow if kind == 'allow' else pending)[name] = \
                why[0] if why else ''
    return allow, pending


def main():
    sdk, defs, (allow, pending) = sdk_exports(), own_defs(), load_list()
    hits = {n: fs for n, fs in defs.items() if n in sdk}
    bad = 0
    for n, fs in sorted(hits.items()):
        tag = 'allow' if n in allow else 'pending' if n in pending else None
        if tag is None:
            bad += 1
            print('SDK-NAME COLLISION: %s (%s) defined in %s'
                  % (n, sdk[n], ' '.join(sorted(fs))))
        elif '-v' in sys.argv:
            print('%-8s %-14s %-22s %s' % (tag, n, sdk[n],
                                           ' '.join(sorted(fs))))
    for n in sorted(set(allow) | set(pending)):
        if n not in hits:
            bad += 1
            print('STALE list entry (no longer collides): %s' % n)
    if bad:
        print('sdk_name_check: %d problem(s) — rename the own-code '
              'function (it is not that SDK function)' % bad)
        sys.exit(1)
    print('sdk_name_check: ok (%d allowed, %d pending rename)'
          % (len(allow), len(pending)))


if __name__ == '__main__':
    main()
