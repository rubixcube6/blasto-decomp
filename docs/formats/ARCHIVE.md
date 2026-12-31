# The data archive: BLASTO.DAT and BLASTO.LFS

`BLASTO.DAT` holds 505 files, one behind the other, without any header. `BLASTO.LFS` is its directory.

Read by [`lfs.c`](../../src/engine/lfs.c) (names) and [`cd.c`](../../src/engine/cd.c) (data). [`repack_dat.py`](../../src/tools/repack_dat.py) makes both
files again from the single ones.

## BLASTO.LFS

540 records of 24 bytes (`LfsEntry`).

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[16] | the name, in capitals, filled up with 0 |
| 0x10 | int | a file: its offset in `BLASTO.DAT`. A directory: minus the number of its first child |
| 0x14 | int | the size; 0 for a directory |

- The children of a directory follow each other. The list ends at a record with offset 24 and size 1, whose name is garbage. 505 files, 16
  directories below the root and 17 such ends.
- Record 0, `OVERRUN`, is the root; its children start at record 2. Record 1 is not used and holds old pointers of the tool that wrote the file.
- A path is looked up part by part, separated by `\`. Capitals and small letters are the same.
- A name that does not exist is not caught: the search looks for a record with offset and size 0, and there is none.

```
OVERRUN
├─ LEVEL1    ANIMDAT.STE and the folders AUDIO BLF BLO BOF KEYDEMOS LEVELLNK MAPS NMC PRELOAD TIM
│            (TIM has three more: BGROUNDS ENV FRONTEND)
├─ MODULES   *.GP
└─ XA        *.XH
```

## BLASTO.DAT

- The files stand in the order in which one meets them when each folder is entered at its place in the list. Each starts at a multiple of 4.
- In 15 places 1 to 3 bytes are left between two files. They hold garbage, such as pieces of words. To make the file again byte for byte they are
  recorded in [`dat_manifest.json`](../../src/repack/dat_manifest.json).
- The movies and the archive itself are opened as files of the disc; everything else comes from the archive (`cd_file_open`). The `.XA` files are played from their place on the disc
  (`xa_header_register`).
- The CD is read in sectors of 2,048 bytes. A file's first and last piece go through a buffer (`one_sector_data`), the sectors between straight to where they belong
  (`cd_queue_read_step`).
- A path is nearly always `LEVEL1\<type>\<name>.<type>` (`file_lookup`).

## FILELIST

`LEVEL1/PRELOAD/FILELIST` is a text file: the word `filelist`, 25 file names, `END`. The names are the other files of the folder. No program
reads it: the game loads the whole folder by its directory (`preload_assets` in [`main.c`](../../src/blasto/main.c)) and skips what is not a
`.TIM`, `.BLO`, `.BOF` or `.BLH`. It was most likely what the build packed the folder from.
