# .BOF: jointed models

92 files, `LEVEL1/BOF/*.BOF`: the player, the enemies, the babes.

Read by [`models.c`](../../src/blasto/models.c) (`bof_load`), posed by [`anims.c`](../../src/blasto/anims.c), drawn by [`mesh.c`](../../src/blasto/mesh.c).

## Head

160 bytes (`BofHeader`).

| Offset | Member |
|---|---|
| 0x00 | `magic`: 0x0BADCAFE |
| 0x04 | `joint_count` |
| 0x08 | `frame_count`: frames of all animations |
| 0x0C | `version`: 0x103 in 86 files. Four have 0x102 (`BCCHAIR`, `BLASTOKF`, `GUN1`, `MINE`) and two 0x101 (`BLAST`, `FRED`): older layouts, which this page does not describe. The game refuses them |
| 0x10 | `frame_size`: bytes of one frame |
| 0x14 | `file_size` |
| 0x18 | `face_counts`: 20 words, one for each type of face |
| 0x68 | `texture_count` |
| 0x6C | `textures_offset` |
| 0x70 | `textures_end`: in the files, how many bytes the textures take |
| 0x90 | `faces_offset`: 160 |
| 0x94 | `vertices_offset` |
| 0x98 | `frames_offset` |
| 0x9C | `joints_offset` |

The parts stand in the order head, faces, joints, frames, vertices, textures.

## Faces

| Type | Size | What |
|---|---|---|
| 1 | 36 | one colour, shaded by the light |
| 3 | 56 | textured |
| 16 | 36 | shows its surroundings: the texture is `TIM/ENV/ENVIRO.TIM`, and where it lies on the face comes from the normals |

A face starts with the numbers of its three vertices, as shorts, and one unused short. The three normals follow at 0x08, 8 bytes each, and the colour at 0x20. A textured face has its three corners in
the texture at 0x24 and the texture's number at 0x2A (`ShadedFace` and `TexturedFace` in `blasto.h`).

## Joints

28 bytes each (`BofJoint`), in the order of a walk through the tree.

| Offset | Member |
|---|---|
| 0x00 | `frame_offset`: where its values are in a frame |
| 0x02 | `vertices_offset`: its vertices, behind the head's |
| 0x04 | `first_child`: the number of the first joint that hangs on it, 0: none |
| 0x06 | `last`: 255 for the last one on its parent |
| 0x07 | `flags`: 1: its place never changes |
| 0x08 | `number`: in the files four letters, such as `t393`. The code can ask for a joint by it, or by its place in the walk |
| 0x0C | `place_x`, `place_y`, `place_z`: on its parent |

Each vertex belongs to one joint. A joint's vertices are a word with their count, then 12 bytes each: x, y, z, an unused short, the vertex's number and
another unused short. The faces name their vertices by that number.

## Frames

Each frame holds for every joint 4 bytes with its turns and, for joints without the flag, 4 more with its place. The first three bytes b0 to b2 are signed, the fourth, b3, holds the rest
(`joint_turn_x_decode` and its neighbours in `models.c`):

| | Turn; a full circle is 4,096 | Place |
|---|---|---|
| x | `b0 * 16 + (b3 & 7) * 2` | `b0 << ((b3 & 3) + 3)` |
| y | `b1 * 16 + (b3 >> 3 & 7) * 2` | `b1 << ((b3 >> 2 & 7) + 3)` |
| z | `b2 * 16 + (b3 >> 6) * 4` | `b2 << ((b3 >> 5) + 3)` |

Between two frames the game goes over smoothly. Which frames make up which animation stands in the script `CHARDEF.GP`.

## Textures

A list of 12 bytes for each: width, height, bits of a pixel (4 or 8), its number, and where its data starts, counted from this record. The data is the pixels and
then 256 colours, also when a pixel has 4 bits. Colour 0 is transparent.

## ANIMDAT.STE

The player's animations are spread over several `.BOF` files of the same skeleton (`BLASTO`, `BLASTKF`, `BLASTJP`, ...), and only those needed are in memory.
`LEVEL1/ANIMDAT.STE` is 14 words, one for each set: a copy of that file's `frames_offset`, so that the file need not be opened to find it.

| Set | File | Set | File |
|---|---|---|---|
| 0 | `BLASTO` | 4 | `BLASTS0` |
| 1 | `BLASTKF` | 10 | `BLASTE` |
| 2 | `BLASTJP` | 11 | `BLASTID` |
| 3 | `BLASTSW` | 13 | `BLASTED` |

The others are 0. Read by `animation_sets_load` in `anims.c`.
