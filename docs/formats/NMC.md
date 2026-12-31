# .NMC: what is placed in a level

15 files, `LEVEL1/NMC/*.NMC`: the background, the sky, the way points, where the player starts, and every enemy, babe and pickup.

Read by `nmc_parse` in [`levgrid.c`](../../src/blasto/levgrid.c).

## Tags

The file is a row of tags. Each is a word with its number, a word with its length and its values. The length is counted in words, these two included; the game does not read it, since it knows how
many values each tag has. The names are those in `levgrid.c`. All 15 files have the same tags in the same order: 1, 2, 9, 4, 10, 12 to 22, 5, 255.

| Tag | Name | Values |
|---|---|---|
| 1 | `NMC_VERSION` | 1 word; 18 in every file |
| 2 | `NMC_BACKGROUND` | 8 letters: the picture behind the level |
| 3 | `NMC_EMPTY` | none. In no file |
| 4 | `NMC_BOUNDS` | 11 words, not used |
| 5 | `NMC_SPAWNS` | the state of the level and everything placed in it, below. The game stops reading behind it |
| 7 | `NMC_START` | 13 words: where the player starts, before version 18. In no file |
| 8 | `NMC_UNUSED_8` | 4 words. In no file |
| 9 | `NMC_BACKGROUND_COLOUR` | 3 words: red, green, blue |
| 10 | `NMC_FLAGS` | 64 shorts: the numbers of the flags that are set from the start |
| 12 | `NMC_SKY` | 1 word: 0: no sky dome |
| 13 | `NMC_SKY_COLOUR` | 1 word: three bytes, the colour at the top of the sky |
| 14 | `NMC_SKY_TRANSPARENT` | 1 word: 1: the sky is half transparent |
| 15 | `NMC_SKY_BLEND` | 1 word: how it is blended |
| 16 | `NMC_SKY_SCROLL` | 1 word: how slowly its texture moves |
| 17 | `NMC_SKY_DOME` | 1 word: 1: the dome is shown |
| 18 | `NMC_COVER_COLOUR` | 1 word: three bytes, the colour that lies over the picture under water |
| 19 | `NMC_COVER_BLEND` | 1 word: how it is blended |
| 20, 21 | | 1 word each, not used |
| 22 | `NMC_DISTANCE` | 1 word: how far one sees, 0: 3500 |
| 255 | `NMC_END` | the end |

## The state of the level

4,528 bytes (`NmcLevel`); a saved game keeps the same record.

| Offset | Member |
|---|---|
| 0x0000 | `spawn_count`: how many records follow |
| 0x0004 | an old pointer |
| 0x0008 | not used |
| 0x000C | `waypoints`: 256 of 16 bytes, x, y, z and flags |
| 0x100C | 256 bytes, not used |
| 0x110C | `timing_patterns`: 50 patterns of 16 bits. Scripts step through one in time and are on or off by its bit |
| 0x1174 | `starts`: three places where the player enters |
| 0x11A4 | `start_headings`: and the way the player faces there |

## What is placed

One record for each, 24 bytes and then its attributes.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[8] | the model |
| 0x08 | char[8] | the script |
| 0x10 | 5 bytes | which of 36 attributes it has, one bit each |
| 0x15 | 3 bytes | not used |
| 0x18 | words | those attributes, in order. The bits 23 to 30 take no word |

The attributes the game's code asks for (`AT_...` in [`engine.h`](../../src/engine/engine.h)); the others are for the script:

| Bit | Meaning |
|---|---|
| 0, 1, 2 | x, y, z |
| 3 | the direction it faces |
| 6 | a babe: which one |
| 11 | the group it belongs to |
| 16 | a cage: which babe is in it |
| 20, 21 | the flags that are set when it arrives and when it dies |
| 22 | how urgently its model is read |
| 31 | how near the player must be, 0: by its size |

A record whose model's name does not start with a capital letter, or whose model is not known, is skipped. Two things are skipped by name: `BABE16` in
`FORT7`, and what stands at five places in `DESRTANT`.

Then come the objects of the level's [`.BLF`](BLF.md#object). When a record has an object's name, the object's place and script are used for it.

Behind the tag 255 the file ends with the word 26, the sign that ended a text file under MS-DOS.
