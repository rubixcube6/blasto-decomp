#!/usr/bin/env python3
"""Check the machine: the host tools that setup and the build use, each missing one named with what it is for, and
that Wine runs the 32-bit PsyQ programs.  The build itself checks nothing.

    python3 tools/host_check.py             the build's host tools only
tools/setup.py calls check() with the extras its arguments need (7z, libarchive); `setup.py --verify` also calls
check_compilers(), which runs each installed release's CC1PSX.EXE.  Wine's version is reported, not enforced.
"""
import ctypes.util, os, re, shutil, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))

PYTHON_MIN = (3, 8)
KNOWN_GOOD = 'known good: Wine 9.0 (wine), Wine 10.0 (wine32), GNU Make 4.3, Python 3.12'

WINE = "runs the developers' PsyQ tools and MS-DOS Player"
SHELL = 'used by the Makefile recipes and the scripts in src/tools'
# Wine 10: the tools run under the 32-bit loader `wine32` in 32-bit prefixes the build owns (tools/wine32.sh);
# `wine` itself (the 64-bit loader's wow64 mode) crashes ASPSX.  wineserver may live only in Wine's library
# directories (the Debian/Ubuntu packages put none on PATH).
BUILD_TOOLS = [('wine32', WINE), ('wineboot', 'creates the 32-bit Wine prefixes the build runs in'),
               ('make', 'runs the build (src/Makefile)'), ('bash', 'runs psymake.sh and ccpsx.sh')]
BUILD_TOOLS += [(t, SHELL) for t in ('basename', 'cat', 'cmp', 'cp', 'dirname', 'grep', 'id', 'ln', 'mkdir', 'mv', 'rm')]


WINESERVER_DIRS = ('/usr/lib/i386-linux-gnu/wine', '/usr/lib/wine', '/usr/lib32/wine', '/usr/lib/x86_64-linux-gnu/wine')


def wineserver():
    """the path of a wineserver: the 32-bit loader's own first (tools/wine32.sh uses it), then PATH, then the rest"""
    first = os.path.join(WINESERVER_DIRS[0], 'wineserver')
    if os.access(first, os.X_OK):
        return first
    found = shutil.which('wineserver')
    if found:
        return found
    for d in WINESERVER_DIRS[1:]:
        p = os.path.join(d, 'wineserver')
        if os.access(p, os.X_OK):
            return p
    return None


def version(tool):
    try:
        out = subprocess.run([tool, '--version'], capture_output=True, text=True, timeout=60, stdin=subprocess.DEVNULL)
    except (OSError, subprocess.TimeoutExpired):
        return None
    lines = out.stdout.strip().splitlines()
    return lines[0] if out.returncode == 0 and lines else None


def check(need_7z=False, need_libarchive=False):
    """print one line per problem and a summary; True when nothing needed is missing"""
    problems = []
    if sys.version_info < PYTHON_MIN:
        problems.append('python3 %d.%d or newer (this is %s): setup and the build\'s checks'
                        % (PYTHON_MIN + (sys.version.split()[0],)))
    tools = list(BUILD_TOOLS)
    if need_7z:
        tools.append(('7z', "unpacks MS-DOS Player's msdos.7z (Debian/Ubuntu package p7zip-full)"))
    problems += ['%s: %s' % (tool, why) for tool, why in tools if not shutil.which(tool)]
    if not wineserver():
        problems.append('wineserver: %s (looked on PATH and in %s)' % (WINE, ', '.join(WINESERVER_DIRS)))
    if need_libarchive and not ctypes.util.find_library('archive'):
        problems.append('libarchive (shared library): reads a PsyQ CD .rar download (Debian/Ubuntu package '
                        'libarchive13); or unpack the .rar yourself and pass the data track')
    versions = []
    for tool in ('wine32', 'make'):
        if shutil.which(tool):
            v = version(tool)
            if v:
                versions.append(v)
            else:
                problems.append('%s: found, but `%s --version` fails; run it by hand to see why' % (tool, tool))
    for p in problems:
        print('MISSING  ' + p)
    versions.append('Python ' + sys.version.split()[0])
    print('host: %s (%s; %s)' % ('%d missing' % len(problems) if problems else 'ok', ', '.join(versions), KNOWN_GOOD))
    return not problems


def compiler_version(sdk, release):
    """(the version CC1PSX.EXE of RELEASE under SDK prints when run through ccpsx.sh, or None; its output)"""
    env = dict(os.environ, PSYQ_SDK_ROOT=sdk, PSYQ_COMPILER=release)
    # into a file, not a pipe: Wine's services, started by a first call, hold a pipe open long after the compiler ends
    with tempfile.TemporaryFile() as log:
        try:
            subprocess.run(['bash', os.path.join(HERE, 'ccpsx.sh'), 'CC1PSX.EXE', '-v'], env=env,
                           stdin=subprocess.DEVNULL, stdout=log, stderr=log, timeout=600)
        except (OSError, subprocess.TimeoutExpired) as e:
            log.write(str(e).encode())
        log.seek(0)
        out = log.read().decode('latin-1')
    found = re.search(r'SN32\.[0-9.]*', out)
    return (found.group(0) if found else None), out


def check_compilers(sdk):
    """run both releases' CC1PSX.EXE from the installed SDKs (SDK = the directory holding psyq-4.0 and psyq-4.1);
    True when Wine ran both"""
    ok = True
    for release in ('4.0', '4.1'):
        version, out = compiler_version(sdk, release)
        if version:
            print('cc1psx: PsyQ %s: %s' % (release, version))
        else:
            ok = False
            print(out.rstrip())
            print("cc1psx: PsyQ %s: Wine did not run CC1PSX.EXE (a 32-bit Windows program); its output is above" % release)
    return ok


def check_psymake():
    """run PSYMAKE.EXE, a DOS program, the way the build does (tools/psymake.sh: MS-DOS Player under Wine, drive P:, config/SN.INI), on a makefile
    that asks CCPSX for its version; True when both programs answer"""
    folder = os.path.join(HERE, '..', 'build', 'verify')
    os.makedirs(folder, exist_ok=True)
    try:
        with open(os.path.join(folder, 'verify.mak'), 'w') as f:
            f.write('verify.obj:\n\tccpsx -v\n')
        with tempfile.TemporaryFile() as log:
            try:
                subprocess.run(['bash', os.path.join(HERE, 'psymake.sh'), 'verify'], env=dict(os.environ, PSYMAKEFILE='verify.mak'),
                               stdin=subprocess.DEVNULL, stdout=log, stderr=log, timeout=600)
            except (OSError, subprocess.TimeoutExpired) as e:
                log.write(str(e).encode())
            log.seek(0)
            out = log.read().decode('latin-1')
    finally:
        shutil.rmtree(folder)
    make, driver = re.search(r'PsyMake version ([0-9.]+)', out), re.search(r'(?:CCPSX|SDevTC\)) v?([0-9.]+)', out)
    if make and driver:
        print('psymake: %s, starts CCPSX %s' % (make.group(1), driver.group(1)))
        return True
    print(out.rstrip())
    print('psymake: PSYMAKE.EXE under MS-DOS Player did not run or did not find CCPSX (src/tools/psymake.sh); its output is above')
    return False


if __name__ == '__main__':
    sys.exit(0 if check() else 1)
