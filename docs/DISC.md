# The disc and the tools it was made with

## Layout

One track of MODE2/2352 sectors. [`build_image.py`](../src/tools/build_image.py) makes it again from the files and [`image_layout.json`](../src/repack/image_layout.json), which holds the
places, the dates and the volume's description.

| File | First sector | Date, Japanese time |
|---|---|---|
| `SYSTEM.CNF` | 23 | 1997-12-14 23:26:04 |
| `BOOTUP.EXE` | 24 | 1998-03-11 17:48:30 |
| `FRONTEND.EXE` | 48 | 1998-03-11 17:48:26 |
| `BLASTO.EXE` | 208 | 1998-03-11 18:06:58 |
| `BLASTO.LFS` | 516 | 1998-03-11 18:06:54 |
| `BLASTO.DAT` | 523 | 1998-03-11 18:06:54 |
| `XA/` | 30,673 | |
| `LEVEL1/` | 63,220 | |
| `SCUS_944.12` | 137,177 | 1998-03-11 17:48:34 |
| `BABES.EXE` | 137,201 | 1998-03-11 17:48:58 |
| `INIT2.EXE` | 137,509 | 1998-03-11 17:49:02 |
| `RATDOGG.GRR` | 137,616 | 1998-02-13 14:10:06 |

The volume was made on 1998-03-11 at 18:35. Five programs were written within 36 seconds, the game itself 18 minutes later.

## Tools

The programs do not say what they were built with. It was found by building with each candidate and comparing.

| Piece | Version | How we know |
|---|---|---|
| C compiler | PsyQ 4.0, `CC1PSX 2.7.2.SN32.3.7.0002` | the source gives the shipped bytes with it. PsyQ 4.1's compiler makes other code: it lays out the stack in another way and leaves out loads that the shipped code has |
| assembler | `ASPSX` 2.56, of PsyQ 4.0 | `INIT2.EXE`'s variables lie where this version puts them. For the two loaders newer versions give the same file |
| libraries, headers | PsyQ 4.1 | every library function the programs contain has the form it has there. In 4.0 and 3.6 more than two thirds of those compared are different, in 4.2 thirteen are |
| `libpress` | 4.1.0, kept on the same CD under `PATCHES/410` | `FRONTEND.EXE` holds this version, not the newer one that is the CD's default |
| linker | `PSYLINK` 2.60, of PsyQ 4.1 | all six programs come out byte for byte |

So the team used the compiler of one release with the libraries of the next. PsyQ 4.3 and later came out after the disc was made.

The project builds with these tools, unchanged, and with PsyQ's own make. The paths are in [`SN.INI`](../src/config/SN.INI), the options in each program's `makefile.mak`, and the order of
the files in its `.lnk`.
