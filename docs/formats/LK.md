# LEVELS.LK: how the levels are joined

`LEVEL1/LEVELLNK/LEVELS.LK`, a text file. One passage a line, and `End`:

```
<number> <from> <to> <direction> <distance>
```

| Column | Meaning |
|---|---|
| number | of the passage, below 50. Its links in the two [levels](BLF.md#link) say where it is |
| from, to | the two levels |
| direction | 1: it opens only in `from`, 2: only in `to`, 3: in both |
| distance | the other level is loaded when the player is this near to link `number + 100`. At most 32,000 |

Example: `5 SPORT3 SP3TOSWP 1 6000`

Between two large levels lies a small one (`SP3TOSWP`, `DES2ANT1`, ...), so that the next large one can be read from the disc while the player walks through it. When the
player stands on the ground, farther than the distance and 1,024 more from that link in both levels, the level whose link is farther away is let go.

Read by `levels_lk_parse` in [`levgrid.c`](../../src/blasto/levgrid.c), used by `level_link_check` in [`main.c`](../../src/blasto/main.c).
