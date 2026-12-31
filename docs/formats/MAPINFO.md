# MAPINFO: the maps

`LEVEL1/MAPS/MAPINFO`: 13 records of 40 bytes (`MapPicture`). Each says how the picture `MAP<n>.TIM` lies on its level.

| Offset | Member | Meaning |
|---|---|---|
| 0x00 | `unused_mark` | 666 |
| 0x04 | `level` | the level's number |
| 0x08 | `scale_x` | 4,096 is 1.0; below 0 the map is mirrored |
| 0x0C | `offset_x` | |
| 0x10 | `scale_z` | |
| 0x14 | `offset_z` | |
| 0x18 | `flags` | how many quarters the picture is turned. When odd, x and z change places |
| 0x1C | | 12 bytes, 0 |

A point of the picture is this place in the level: `place = (point * scale >> 12) + offset`.

Read by `map_screen` in [`weapons.c`](../../src/blasto/weapons.c). The same file covers the parts the player has not seen and marks the bonus maps.
