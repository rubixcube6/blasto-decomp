# What is on the disc and never used

Each line was checked against the files of the disc and the source: the game never uses it.

## Programs, movies and sound

| What | |
|---|---|
| `INIT2.EXE` | a memory card tool ([Programs](formats/PROGRAMS.md#init2exe)) |
| `RATDOGG.GRR` | a movie of 113 seconds ([Movies](formats/MOVIES.md#ratdogggrr)) |
| `ENDCAP*.STR` | six times the same filler |
| `ENDCAP*.XA` | three sound files |
| `DISCO.MDI` | a piece of music; the game opens only `.MMD` files ([Sound](formats/SOUND.md#mmd-and-mdi)) |
| `ENDSCR1.TIM` to `ENDSCR4.TIM` | a picture in four parts from a demo version: Blasto says that this was only a sample and the whole game comes in the fall |
| `NOMAP1A.TIM`, `NOMAP1B.TIM` | a second picture for a level without a map ([Maps](formats/MAPINFO.md)) |
| `BCCHAIR`, `BLAST`, `BLASTOKF`, `FRED`, `GUN1`, `MINE` (`.BOF`) | models in older layouts, which the game refuses ([Models](formats/BOF.md)) |
| `KEYSAVE.KEY` | a second copy of one demo ([KEY](formats/KEY.md)) |
| `FILELIST` | a list for the build ([Archive](formats/ARCHIVE.md#filelist)) |

## A swamp

The swamp itself is not on the disc. What is left is its swimming section and the ways between its parts, and the game cannot reach them: they have no level number, or no passage leads there.

| Level | |
|---|---|
| `SWAMPSWM` | only the swimming section of the swamp, as `DESRTSWM` is the desert's. It has no number in `level_names` and nothing is placed in it |
| `SWP2SWM1`, `SWP2SWM2` | two ways that join the swimming section at its two links; no number either. By their names they come from the swamp itself, as `DES2SWM1` comes from the desert. The numbers of those ends, 40 and 39, are used by other passages today |
| `SWP2DES1`, `SWPTOEND` | they have a number, but no passage in `LEVELS.LK` |

Around it: a background, `SWAMP.TIM`, that no level asks for; the music `SWAMP`, which belongs to a level `SWAMP_A` that is not on the disc, most likely the swamp itself; and an entry for `SWAMPSWM` itself in the
table of the levels' sounds ([`sound.c`](../src/engine/sound.c)).

## Other levels

- `FRT7TO1` has a number, but no passage.
- `CITY2` stands in three passages of `LEVELS.LK`, but there is no such file and no such number. So the ways `CIT2JET` and `JET2CIT` lead nowhere.
- `TEST1` and `TEST2` have numbers, but no files.

## Scripts

`PATHS.GP` holds two sections that no script loads: `SPIDERM`, a spider that has young ones around it, and `PLANTM`, a plant that strikes at what comes near.
