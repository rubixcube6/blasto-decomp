# Blasto (SCUS-94412) Matching Decompilation

<img src="docs/images/cover.jpg" alt="The cover of Blasto for the PlayStation" width="40%" align="left">

**Status: complete.** All six programs, the data archive and the disc image rebuild 100% byte-identical. In the main game, 1,722 of 1,733 functions are C; the other 11 are kept
as assembly, and nine of those also have a C version.

A decompilation of the PlayStation game *Blasto* (US) into C source that rebuilds the six retail executables and the
disc image byte for byte, using the developers' own toolchain (PsyQ). The game code is readable C, except for a few
functions that the developers wrote or tuned in assembly; most of those stand beside a plain C version
([progress](docs/PROGRESS.md), [the functions](docs/HAND_TUNED.md)).

This repository holds no part of the game's data and none of Sony's SDK. You need your own copies of both.

<br clear="left">

| Folder | What |
|---|---|
| `src/engine/` | the files that the game and the menus share |
| `src/blasto/` | the game, `BLASTO.EXE`, and its second build, `BABES.EXE` |
| `src/frontend/` | the menus, movies and memory card screens, `FRONTEND.EXE` |
| `src/init2/` | a memory card tool that the disc carries but never starts, `INIT2.EXE`; the developers adapted it from a sample program of the SDK |
| `src/scus/`, `src/bootup/` | the two loaders, `SCUS_944.12` and `BOOTUP.EXE` |
| `src/tools/` | setup, and the checks of the build |
| `third_party/` | MS-DOS Player, a tool the build needs, by Takeda Toshiya |
| `docs/` | file formats, the disc, what was never used |

## Building

The repository does not carry the game or the PsyQ SDKs. You supply them, from your own copies. The one tool it does carry is MS-DOS Player
([`third_party/`](third_party/README.md)), which runs the SDK's DOS programs, `PSYMAKE` and `CPE2X`.

### What you supply

| What | Which one |
|---|---|
| Your own dump of the *Blasto* disc | US release, SCUS-94412, one MODE2/2352 track (`.cue` + `.bin`), redump crc32 `9bd04ccf` |
| Your own PsyQ 4.0 CD | "Programmer Tools - Run-time Library 4.0", US, Release 2.0 (supplies the compiler and ASPSX) |
| Your own PsyQ 4.1 CD | "Programmer Tools Runtime Library 4.1", US, Release 2.1, DTL-S2002, December 1997 (libraries, headers, driver, linker) |

Each PsyQ CD may be given as a `.zip` or `.rar` of the disc image, as the image of its data track (`.iso`, or a raw
`.bin`), or as a directory holding the CD's files.

Setup checks every file it takes against a recorded checksum. MS-DOS Player comes from `third_party/msdos.7z`; another copy can be given with
`--msdos <msdos.7z or folder>`, in one of the versions that [`src/msdos_manifest.sha1`](src/msdos_manifest.sha1) lists.

### Host tools

Linux with:

- Wine with its 32-bit loader, `wine32` (tested: Wine 10.0; Debian/Ubuntu: `wine32:i386`)
- Python 3.8 or newer (standard library only)
- GNU make, bash and the usual core utilities (`grep`, `cmp`, `ln`, ...)
- `7z`, to unpack MS-DOS Player (Debian/Ubuntu: `p7zip-full`)
- libarchive, only to read a PsyQ CD given as `.rar` (Debian/Ubuntu: `libarchive13`)

Setup names any of these that is missing. Allow about 3 GB of disk space, plus about 700 MB in the system temp
directory while an archive is unpacked.

### Set up, once

From the repository root:

```sh
python3 src/tools/setup.py --disc "path/to/Blasto.cue" \
    --psyq40 "path/to/PsyQ 4.0 CD" --psyq41 "path/to/PsyQ 4.1 CD"
```

It writes the game files and the tools into ignored folders of the repository (`Blasto.bin`/`.cue`,
`Blasto Retail Game/`, `exe_staging/`, `extracted/`, `exe_assets/`, `src/sdk/`). It never overwrites or deletes a file.
`python3 src/tools/setup.py --verify` checks the machine and everything installed; `--help` lists the options.

### Build and check

Run setup once (above). Each program is then built by PsyQ's own make, `PSYMAKE`, from the makefile in its source folder
(`src/blasto/makefile.mak`, ...; the tools' paths are in [`src/config/SN.INI`](src/config/SN.INI)). The Linux `Makefile` starts it and compares the result with
your copy:

```sh
cd src
make verify-all
```

This builds all six executables, repacks the game's data archive, rebuilds the disc image and compares each with your
copy. It ends with `verify-all: all six EXEs + DAT/LFS + disc image byte-identical`; the results are in `src/build/`
(`rebuilt.bin` is the disc image). `make blasto`, `bootup`, `scus`, `init2`, `babes` or `frontend` builds one
executable. Do not run the build in parallel (`make -j`, or two builds at once): the SDK's tools share temporary files
under Wine.

The build does not check your machine or the setup. If it fails for a missing file, or a tool does not run, check with
`python3 src/tools/setup.py --verify` (from the repository root): it names missing host tools, checks every installed
file against its checksum and runs PsyQ's compilers and `PSYMAKE` under Wine.

## Documentation

- [`docs/PROGRESS.md`](docs/PROGRESS.md): how much is C
- [`docs/HAND_TUNED.md`](docs/HAND_TUNED.md): the eleven functions that are not plain C
- [`docs/DISC.md`](docs/DISC.md): the disc's layout and the tools it was made with
- [`docs/formats/`](docs/formats/README.md): every file type of the game
- [`docs/UNUSED.md`](docs/UNUSED.md): what is on the disc and never used

## Licence

What this project wrote (the C source as we worded it, the tools and the documentation) is given to the public domain under [CC0 1.0](LICENSE): use it for anything,
without asking.

That covers only what we wrote. The game *Blasto*, its code, data, text, pictures and sound, its cover shown above, and Sony's PsyQ SDK and its sample programs belong to their owners, and nothing here gives any
rights to them. MS-DOS Player in `third_party/` is Takeda Toshiya's, under the GNU General Public License, version 2. `src/init2/` follows a sample program of the SDK closely, because the game's own program does.

This is an independent, unofficial project. It is not affiliated with, authorised or endorsed by Sony or anyone else who holds rights to the game.
