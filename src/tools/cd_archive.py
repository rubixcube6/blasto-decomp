#!/usr/bin/env python3
"""The data track of a CD image still inside its download archive (.zip, or .rar read by the system's libarchive).

data_track(archive, directory) writes the one member that is the data track to a file in DIRECTORY and returns its path:
the first FILE of the archive's .cue, or without a .cue its only .iso/.bin.  Member names never become file names.
A .rar whose member arrives complete but fails its checksum is reported and used: tools/setup.py then checks every file
it takes from the image against the recorded checksums.
"""
import contextlib, ctypes, ctypes.util, os, shutil, zipfile

ARCHIVES = ('.zip', '.rar')
CHUNK = 1 << 20


def choose(names, read_cue):
    """the data track's member name among NAMES; read_cue(name) returns a .cue member's bytes"""
    cues = [n for n in names if n.lower().endswith('.cue')]
    if len(cues) == 1:
        for line in read_cue(cues[0]).decode('latin-1').splitlines():
            words = line.strip()
            if words.upper().startswith('FILE '):
                track = words[5:].rsplit(None, 1)[0].strip().strip('"')
                here = cues[0].rpartition('/')[0]
                full = here + '/' + track if here else track
                if full in names:
                    return full
                raise SystemExit('setup: the .cue in the archive names %s, which is not in it' % track)
    images = [n for n in names if n.lower().endswith(('.iso', '.bin'))]
    if len(images) == 1:
        return images[0]
    raise SystemExit('setup: cannot tell which file in the archive is the data track (no single .cue, %d images); '
                     'unpack it and pass the data track' % len(images))


class Rar:
    """just enough of libarchive's read API"""

    def __init__(self):
        name = ctypes.util.find_library('archive')
        if not name:
            raise SystemExit('setup: libarchive is not installed; unpack the .rar yourself and pass the data track')
        self.lib = ctypes.CDLL(name)
        ptr, size = ctypes.c_void_p, ctypes.c_size_t
        for function, result, arguments in (
                ('archive_read_new', ptr, []),
                ('archive_read_support_format_all', ctypes.c_int, [ptr]),
                ('archive_read_support_filter_all', ctypes.c_int, [ptr]),
                ('archive_read_open_filename', ctypes.c_int, [ptr, ctypes.c_char_p, size]),
                ('archive_read_next_header', ctypes.c_int, [ptr, ctypes.POINTER(ptr)]),
                ('archive_read_data', ctypes.c_ssize_t, [ptr, ctypes.c_char_p, size]),
                ('archive_read_data_block', ctypes.c_int,
                 [ptr, ctypes.POINTER(ptr), ctypes.POINTER(size), ctypes.POINTER(ctypes.c_int64)]),
                ('archive_read_free', ctypes.c_int, [ptr]),
                ('archive_error_string', ctypes.c_char_p, [ptr]),
                ('archive_entry_pathname', ctypes.c_char_p, [ptr]),
                ('archive_entry_size', ctypes.c_int64, [ptr])):
            f = getattr(self.lib, function)
            f.restype, f.argtypes = result, arguments

    def error(self, a):
        return (self.lib.archive_error_string(a) or b'unknown error').decode('utf-8', 'replace')

    @contextlib.contextmanager
    def opened(self, path):
        a = self.lib.archive_read_new()
        try:
            self.lib.archive_read_support_format_all(a)
            self.lib.archive_read_support_filter_all(a)
            if self.lib.archive_read_open_filename(a, os.fsencode(path), CHUNK) != 0:
                raise SystemExit('setup: cannot open %s: %s' % (path, self.error(a)))
            yield a
        finally:
            self.lib.archive_read_free(a)

    def members(self, a):
        """yield (name, size); the caller may read the current member's data before asking for the next"""
        entry = ctypes.c_void_p()
        while True:
            r = self.lib.archive_read_next_header(a, ctypes.byref(entry))
            if r == 1:                                                  # ARCHIVE_EOF
                return
            if r < -20:                                                 # below ARCHIVE_WARN
                raise SystemExit('setup: damaged archive: %s' % self.error(a))
            yield (self.lib.archive_entry_pathname(entry).decode('utf-8', 'replace'),
                   self.lib.archive_entry_size(entry))

    def copy(self, a, name, size, out):
        """block by block: archive_read_data would drop the last buffer it filled when the checksum error follows it"""
        block, length, offset = ctypes.c_void_p(), ctypes.c_size_t(), ctypes.c_int64()
        done = 0
        while True:
            r = self.lib.archive_read_data_block(a, ctypes.byref(block), ctypes.byref(length), ctypes.byref(offset))
            if r == 1:                                                  # ARCHIVE_EOF
                break
            if r < -20:                                                 # below ARCHIVE_WARN
                if done != size:
                    raise SystemExit('setup: %s: only %d of %d bytes readable: %s' % (name, done, size, self.error(a)))
                print('note: %s: complete, but the archive reports "%s"; the files taken from it are checked one by one'
                      % (name, self.error(a)))
                return
            if length.value:
                if offset.value != done:
                    raise SystemExit('setup: %s: hole in the archive member at byte %d' % (name, done))
                out.write(ctypes.string_at(block, length.value))
                done += length.value
        if done != size:
            raise SystemExit('setup: %s: %d of %d bytes' % (name, done, size))


def data_track(archive, directory):
    target = os.path.join(directory, 'data_track.bin')
    if archive.lower().endswith('.zip'):
        with zipfile.ZipFile(archive) as z:
            name = choose(z.namelist(), z.read)
            with z.open(name) as src, open(target, 'xb') as out:
                shutil.copyfileobj(src, out, CHUNK)
        return target
    rar = Rar()
    names, cues = [], {}
    with rar.opened(archive) as a:
        for name, size in rar.members(a):
            names.append(name)
            if name.lower().endswith('.cue') and size < CHUNK:
                buf = ctypes.create_string_buffer(CHUNK)
                n = rar.lib.archive_read_data(a, buf, CHUNK)
                cues[name] = buf.raw[:max(n, 0)]
    wanted = choose(names, lambda n: cues.get(n, b''))
    with rar.opened(archive) as a:
        for name, size in rar.members(a):
            if name == wanted:
                with open(target, 'xb') as out:
                    rar.copy(a, name, size, out)
                return target
    raise SystemExit('setup: %s vanished from %s' % (wanted, archive))
