# MAPINFO: the maps

`LEVEL1/MAPS/MAPINFO`: 13 records of 40 bytes (`MapPicture`). Each says how a level's map lies on the level.
The map is two pictures side by side, `MAP<n>A.TIM` and `MAP<n>B.TIM`, where n is the level's number + 1. Together they have 384 by 192 pixels. A level without them shows `NOMAP0A.TIM` and `NOMAP0B.TIM`
(`NOMAP1A.TIM` and `NOMAP1B.TIM` are never chosen).

| Offset | Member | Meaning |
|---|---|---|
| 0x00 | `unused_mark` | 666 |
| 0x04 | `level` | the level's number |
| 0x08 | `scale_x` | 4,096 is 1.0; below 0 the map is mirrored |
| 0x0C | `offset_x` | |
| 0x10 | `scale_z` | |
| 0x14 | `offset_z` | |
| 0x18 | `flags` | how many quarters the picture is turned, -1 to 2. When odd, x and z change places |
| 0x1C | | 12 bytes, 0 |

A point of the picture, counted in pixels from its upper left corner, is this place in the level: `place = (point * scale >> 12) + offset`.

Read by `map_screen` in [`weapons.c`](../../src/blasto/weapons.c). The same file covers the parts the player has not seen and marks the bonus maps.
