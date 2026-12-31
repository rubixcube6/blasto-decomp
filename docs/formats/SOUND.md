# Sound banks and music

`LEVEL1/AUDIO/`. A bank is two files: `.VH`, the head, and `.VHB`, the samples. Music is a `.MMD` or `.MDI`. Which banks and which music a level has stands in a table in
[`sound.c`](../../src/engine/sound.c) (records of the type `LevelBanks`).

Read by [`sound.c`](../../src/engine/sound.c) and [`audio.c`](../../src/engine/audio.c) (`vh_load_bank`, `music_sequence_open`), played by Sony's `libsnd`.

## .VH

A head of Sony's VAB format in which the game keeps four words of its own. Before it is given to `libsnd` they are replaced by what belongs there, and put back afterwards.

| Offset | Meaning |
|---|---|
| 0x00 | the bank's name, four letters |
| 0x04 | where the list of sounds starts: 0x220 or 0x420 |
| 0x08 | the number of the bank, -1: any free one from 8 to 15 |
| 0x0C | how many sounds |
| 0x10 | from here on Sony's: programs, tones and samples at 0x12, 0x14 and 0x16, the volume, the table of programs at 0x20 |
| | the list of sounds, 24 bytes each |
| 0x820 | Sony's table of tones: 16 for each program, 32 bytes each |
| | the last 512 bytes: how long each sample is, a short each, in units of 8 bytes |

A sound (`SoundDescriptor` in `audio.c`) starts with its type:

| Type | |
|---|---|
| 0 | an effect that is started and forgotten |
| 1 | an effect that can be changed and stopped |
| 2 | a piece of music |
| 9 | a sound of another bank, with the way it is played there |
| 10 | a sound of another bank, played in its own way |
| 11 | a group: the first of the sounds behind it that is not playing |
| 13 | an empty place; the game does nothing with it |

The game also knows 3, 7 and 8, which no file has. A bank for music has only sounds of type 2.

| Offset in a sound | Meaning |
|---|---|
| 0x00 | short: the type |
| 0x02 | 9, 10: the number of the sound in the other bank |
| 0x04 | 2: which piece of the music |
| 0x05 | 0, 1: the program. 11: how many sounds belong to the group |
| 0x06 | the first note |
| 0x07 | the note it is played with |
| 0x08 | fine tuning |
| 0x09, 0x0C | the volume, and the same again as the usual one |
| 0x0A, 0x0E | shorts: left or right, and the usual one |
| 0x12 | the group of sounds whose volume counts |
| 0x14 | 2: the name of the music. 9, 10: the number of the other bank |

## .VHB

The samples, one behind the other, in Sony's 4-bit format: blocks of 16 bytes, the first two bytes the filter and the switches. There is no head and no list; how
long each sample is stands at the end of the `.VH`.

## .MMD and .MDI

| Offset | Meaning |
|---|---|
| 0x00 | the name, four letters |
| 0x04 | short: 0 for one piece of music (SEQ), 1 for several (SEP) |
| 0x06 | short: how many pieces |
| 0x08 | the name of the bank it is played with |
| 0x10 | the data in Sony's format; starts with `pQES` |

All 14 `.MMD` hold several pieces, 2 to 16; which one is played is chosen by number. The only `.MDI`, `DISCO.MDI`, holds one. It names the bank of the city, but nothing loads it: the game opens only
`.MMD` files.
