# .BLO: models without joints

73 files, `LEVEL1/BLO/*.BLO` and `LEVEL1/PRELOAD/*.BLO`: doors, crates, weapons, pickups. The 450 models inside the [levels](BLF.md#object) have the same form.

Read by [`solid_model.c`](../../src/blasto/solid_model.c) (`blo_instantiate`), drawn by the same functions as the levels.

## Head

184 bytes (`BloHeader`).

| Offset | Member |
|---|---|
| 0x00 | `size_x`, `size_y`, `size_z`: half the size |
| 0x0C | `centre_x`, `centre_y`, `centre_z` |
| 0x18 | `file_size` |
| 0x1C | `face_counts`: 20 words, one for each type of face |
| 0x6C | `texture_count` |
| 0x70 | `textures_offset`: always 184. In spite of its name it leads to the names of scripts, below |
| 0x74 | `faces_offset`: always 312 |
| 0x78 | `file_end`: where the faces end and the textures start |
| 0x7C | `textures_size`: from there to the end of the file |
| 0x80 | three words: a place. Nothing reads it in these files |
| 0x8C | the rest is 0. In the models inside a [`.BLF`](BLF.md#object) it says more |

Then:

1. **16 names of 8 bytes**: the scripts of the model's tagged faces, as in a [`.BLF`](BLF.md). The game's own names stand here (`BEACON`, `SURF`, `NOPRESS`, ...).
2. **The faces**, type by type. The files use type 1 (44 bytes) and 3 (56 bytes); the layout is that of a [level's face](BLF.md#face).
3. **The textures**, as in a [`.BOF`](BOF.md#textures), but with 16 colours for 4 bits a pixel and 64 for 8. 49 of the files have none.
