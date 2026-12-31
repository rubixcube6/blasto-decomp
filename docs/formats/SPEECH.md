# .XA and .XH: speech

Speech is played straight from the disc. Fifteen lines are recorded side by side, and the CD drive picks one.

Played by [`audio.c`](../../src/engine/audio.c) (`xa_play_line`) and [`xa.c`](../../src/engine/xa.c).

| File | Sectors | What |
|---|---|---|
| `XA/MAINDIAG.XA` | 17,344 | 23 groups of 15 lines; the last one has 12, so 342 |
| `XA/CANNED.XA` | 13,280 | one group, 10 lines used |
| `XA/ENDCAP.XA`, `ENDCAP2.XA`, `ENDCAP3.XA` | 640 each | one line each; nothing plays them |

**Copying them:** a normal copy of the disc's files does not hold the sound, since a file system reads 2,048 bytes of a sector and these have more. Use the disc image.

## .XA

`RIFF` with the type `CDXA`, then raw sectors of 2,352 bytes, in rows of 32:

| Sector of a row | What |
|---|---|
| 0 to 14 | the channels 0 to 14, one line each |
| 15 | channel 16, empty |
| 16 to 30 | the channels 0 to 14 again |
| 31 | empty; in the first row of a group it holds a halfword for each channel: how many sectors its line lasts, those of the other channels included |

The sound is Sony's XA format, mono, 18.9 kHz.

## .XH

One for each `.XA` that has lines (`XaTable`).

| Offset | Meaning |
|---|---|
| 0x00 | the name, four letters turned round: `gldm` for `mdlg`, `dnac` for `cand` |
| 0x04 | the path of the `.XA` on the disc |
| 0x84 | 0; the game writes the file's first sector here |
| 0x88 | a word for each group: how many sectors into the file it starts |

Line n is in group n / 15, on channel n % 15. The first word is not read: group 0 starts where the file does.
