# .STR and RATDOGG.GRR: movies

Sony's standard movie format: 320 by 240, 15 pictures a second, stereo sound at 37.8 kHz in every eighth sector. Played by
[`movie.c`](../../src/frontend/movie.c) with Sony's libraries; only `FRONTEND.EXE` can play movies.

| File, `LEVEL1/MOVIES/` | Pictures | Seconds | When |
|---|---|---|---|
| `INT.STR` | 468 | 31 | when the console is switched on |
| `EXIT.STR` | 129 | 9 | when a new game is started |
| `BOSCINT.STR`, `BLASTINT.STR` | 1,980 and 1,152 | 132 and 77 | behind it, unless the one before was skipped |
| `ENDING.STR`, `ENDINGN.STR` | 1,740 each | 116 | after the game, by which ending was earned |
| `ENDCAP.STR`, `ENDCAP2.STR` to `ENDCAP6.STR` | 1 | | nothing plays them: six times the same filler, one picture 30 times, without sound |

## .STR

The six `ENDCAP` files are plain sectors of 2,048 bytes, each beginning with the 32 bytes below. The others: `RIFF` with the type `CDXA`, then raw sectors of 2,352 bytes: 16 bytes of the disc's own, 8 bytes that say what the sector holds, and the data. Sectors with a picture start with 32 bytes:

| Offset | Meaning |
|---|---|
| 0x00 | 0x80010160 |
| 0x04 | short: which part of the picture; short: how many parts it has |
| 0x08 | the number of the picture, from 1 |
| 0x0C | how many bytes the picture has |
| 0x10 | short: width, short: height |
| 0x14 | a copy of the picture's first words |

## RATDOGG.GRR

A movie of 113 seconds that no program names: 1,695 pictures, scenes with Blasto in his ship. The name is the nickname of one of the game's programmers: the credits
(`LEVEL1/TIM/FINAL4.TIM`) list Ratdogg "Dave" Williams.

It is a `.STR` without the first 16 bytes of each sector and without the head: 16,968 records of 2,336 bytes. To play it with ffmpeg:

1. put 16 bytes in front of each record: `00`, ten times `FF`, `00`, the time as minute, second and frame in BCD, `02`;
2. put the first 44 bytes of `INT.STR` in front, with the two sizes corrected.
