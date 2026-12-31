# File formats

Every type of file on the disc, and in the game's data archive. The pages describe what is in the files; the code that reads them is
named on each page. The records are also written down as C structures, with a comment for each member, in
[`src/engine/engine.h`](../../src/engine/engine.h) and [`src/blasto/blasto.h`](../../src/blasto/blasto.h).

All numbers are little-endian. Offsets are in hex, sizes and counts in decimal.

## On the disc

| File | Size | What it is | Page |
|---|---|---|---|
| `SYSTEM.CNF` | 59 | tells the console what to start | [Programs](PROGRAMS.md) |
| `SCUS_944.12` | 49,152 | the boot program | [Programs](PROGRAMS.md) |
| `BOOTUP.EXE` | 49,152 | loads the next program | [Programs](PROGRAMS.md) |
| `FRONTEND.EXE` | 327,680 | menus, movies, memory card | [Programs](PROGRAMS.md) |
| `BLASTO.EXE` | 630,784 | the game | [Programs](PROGRAMS.md) |
| `BABES.EXE` | 630,784 | the game's second build | [Programs](PROGRAMS.md) |
| `INIT2.EXE` | 219,136 | a memory card tool that nothing starts | [Programs](PROGRAMS.md) |
| `BLASTO.DAT`, `BLASTO.LFS` | 61,746,224 and 12,960 | the data archive and its directory | [Archive](ARCHIVE.md) |
| `LEVEL1/MOVIES/*.STR` | 12 files | movies | [Movies](MOVIES.md) |
| `RATDOGG.GRR` | 39,637,248 | a movie that nothing plays | [Movies](MOVIES.md) |
| `XA/*.XA`, `XA/*.XH` | 5 and 2 files | speech, and where each line starts | [Speech](SPEECH.md) |

## In the archive

| Type | Files | What it is | Page |
|---|---|---|---|
| `.TIM` | 203 | pictures | [TIM](TIM.md) |
| `.BOF` | 92 | jointed models with their animations | [BOF](BOF.md) |
| `.STE` | 1 | where the animations start in the player's models | [BOF](BOF.md#animdatste) |
| `.BLO` | 73 | models without joints | [BLO](BLO.md) |
| `.BLF` | 35 | the levels' geometry | [BLF](BLF.md) |
| `.BLH` | 1 | how long the head of each `.BLF` is | [BLF](BLF.md#blfheadblh) |
| `.NMC` | 15 | what is placed in a level | [NMC](NMC.md) |
| `.LK` | 1 | which levels are joined | [LK](LK.md) |
| `MAPINFO` | 1 | how the map pictures lie on the levels | [MAPINFO](MAPINFO.md) |
| `.GP` | 8 | the scripts | [GP](GP.md) |
| `.VH`, `.VHB` | 26 and 26 | sound banks | [Sound](SOUND.md) |
| `.MMD`, `.MDI` | 14 and 1 | music | [Sound](SOUND.md) |
| `.XH` | 2 | the same files as on the disc | [Speech](SPEECH.md) |
| `.KEY` | 5 | recorded buttons for the demos | [KEY](KEY.md) |
| `FILELIST` | 1 | a list the build used | [Archive](ARCHIVE.md#filelist) |
