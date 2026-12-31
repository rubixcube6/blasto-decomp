# .BLF: the geometry of a level

35 files, `LEVEL1/BLF/*.BLF`, 64 KB to 8.3 MB. A level is a grid of cells. The game reads the head once and each cell when the player comes near.

Read and drawn by [`drawblf.c`](../../src/blasto/drawblf.c), [`level_faces.c`](../../src/blasto/level_faces.c) and [`mesh.c`](../../src/blasto/mesh.c).

## Head

108 bytes (`BlfHeader`), then the tables, one behind the other in this order in all 35 files:

| Table | Where | Size |
|---|---|---|
| the cells | 0x6C | 96 bytes for each cell |
| names of the scripts of tagged faces | `names_offset` | 64 names of 8 bytes |
| names of textures | `texture_names_offset` | 8 bytes each |
| markers: places that scripts know by number | `markers_offset` | 16 bytes each: x, y, z, 0 |
| links: where other levels join | `links_offset` | 16 bytes each |
| the level's own objects | `objects_offset` | 184 bytes each |
| the data of the cells | | |
| the models of the objects | `file_offset` of each object | to the end of the file |

| Offset | Member |
|---|---|
| 0x00 | `cells_x`, `cells_y`, `cells_z`: how many cells; `cells_y` is always 1 |
| 0x0C | `origin_x`, `origin_y`, `origin_z`: the level's corner |
| 0x18 | `cell_size_x`, `cell_size_y`, `cell_size_z`: x and z always 4096, y the height of the level |
| 0x24 | `file_size` |
| 0x28 | `cells_end`: where the cells' table ends |
| 0x2C | `names_offset`: the same value |
| 0x30 | `objects_offset`, `object_count` |
| 0x38 | `markers_offset`, `marker_count` |
| 0x40 | `texture_count` |
| 0x44 | `links_offset`, `link_count` |
| 0x4C | `version`: always 5 |
| 0x50 | `texture_names_offset` |
| 0x54 | six words, always 0 |

An offset means nothing when its count is 0.

## Cell

96 bytes (`BlfCell`), in the table and once more in front of the cell's data.

| Offset | Member |
|---|---|
| 0x00 | `data_offset` |
| 0x04 | `face_counts`: 20 shorts, one for each type of face |
| 0x2C | `drawn_counts`: 20 shorts. The rest of each type is only collided with |
| 0x54 | `texture_count` |
| 0x56 | nothing reads it |
| 0x58 | `textures_offset`: in the table, where the faces end and the list of textures starts; in front of the data, where the pictures are |
| 0x5C | `texture_data_size`: in the table, of the list; in front of the data, of the pictures. Nothing reads the second one |

A cell without faces has no more than 96 bytes. The faces follow the head, type by type, first the drawn ones, then the hidden ones. Levels use three of the 20
types: 1 (three colours), 3 (textured) and 17 (textured, seen from both sides).

The list of textures: 12 bytes each, width, height, bits of a pixel (4 or 8), the number in the level's texture names, and where the picture starts, counted from the `textures_offset` in front of the data.
A picture is its pixels and then its colours, 16 for 4 bits a pixel and 64 for 8. Up to four cells share one row of pictures; the list of each is its beginning.

## Face

`LevelFace`. A hidden face is only the first 32 bytes, type 1 has 44, types 3 and 17 have 56.

| Offset | Member |
|---|---|
| 0x00 | `normal_x`, `normal_y`, `normal_z`: 32,767 is 1.0 |
| 0x06 | `plane_distance`; the game puts into the lowest two bits how the face lies when it loads it |
| 0x08 | first corner x, y, z, then `ground`: the kind of ground (4 bits), switches, and in the upper 6 bits the script's name, from 1 |
| 0x10 | second corner, then `tag`: the upper byte is the number scripts know the face by. The lower byte is a group: faces with the same script and the same group share one running script |
| 0x18 | third corner, then `farther_back`: how much farther back it is sorted, 0 to 15 |
| 0x20 | three colours |
| 0x2C | textured faces: three corners in the texture, and the texture's number in the last halfword |

The kinds of ground and the switches are listed behind `LevelFace` in [`engine.h`](../../src/engine/engine.h) (`GROUND_DEADLY`, `FACE_TEXTURE_MOVES`, ...).

## Link

x, y, z and a number. Passage n of [`LEVELS.LK`](LK.md) has two links in each of its levels: n is the point where the two levels meet, and n + 100 the point from which
the player's distance is measured. A second level is moved when it is loaded, so that its link n lies on link n of the first.

## Object

15 levels have objects of their own, 450 in all: doors, lifts, moving rocks. None of these models exists as a file; each stands at the end of the level's file.

An object's record is a copy of its model's head. The model is a whole [`.BLO`](BLO.md) with these additions (`BlfObject`):

| Offset | Member |
|---|---|
| 0x80 | `x`, `y`, `z`: where it stands |
| 0x90 | 1: its textures are the level's; a face's texture number is that of the level's texture names |
| 0x91 | the first of its markers among the level's |
| 0x92 | how many markers it has |
| 0x94 | its name |
| 0x9C | `file_offset`: where the model is in this file; its size is at 0x18 |
| 0xA0 | the name of its script |

## BLFHEAD.BLH

`LEVEL1/PRELOAD/BLFHEAD.BLH`: 64 words, one for each level number (`level_names` in [`main.c`](../../src/blasto/main.c)). Each is the offset of the first cell's data,
less 108. So the game can read a level's head and tables in one go, without looking up their size first. 0: no such file.
