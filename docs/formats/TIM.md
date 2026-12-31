# .TIM: pictures

Sony's standard picture format. 203 files.

| Folder | Files | What for |
|---|---|---|
| `LEVEL1/TIM/` | 116 | sprites, weapons, the display |
| `LEVEL1/TIM/FRONTEND/` | 25 | the menus |
| `LEVEL1/TIM/BGROUNDS/` | 9 | what is behind a level |
| `LEVEL1/TIM/ENV/` | 5 | surroundings that shiny models show |
| `LEVEL1/MAPS/` | 30 | the maps |
| `LEVEL1/PRELOAD/` | 18 | always in memory |

| Offset | What |
|---|---|
| 0x00 | 0x10 |
| 0x04 | bits 0 to 2: 0 for 4 bits a pixel, 1 for 8, 2 for 16. Bit 3: it has a table of colours |
| 0x08 | with bit 3: the size of the block, x, y, width and height in video memory, the colours |
| | the picture: the same, then the pixels |

133 files have 8 bits a pixel, 25 have 4 and 45 have 16. A table of colours is always one row of 16 or 256.

**The game's own rule:** a picture whose place is x 0, y 0 has none, and the game finds one for it. That is so in 117 files with 4 or 8 bits a pixel. Fifteen more, with 16 bits, also have 0, 0: they are
whole screens, such as the credits, `FINAL1.TIM` to `FINAL9.TIM`, and not textures. The others go where the file says.

## In video memory

[`draw.c`](../../src/engine/draw.c) hands out the room. Textures are rounded up to 32, 64 or 128 lines, and to 32, 64 or 128 bytes across, and placed in a tree of squares (`vram_allocate`). A row of colours holds
one table of 256 or four of up to 64 (`clut_allocate_256_colours`, `clut_allocate_16_colours`). Textures are kept by name, counted, and read from the disc when something asks for
one that is not there (`texture_request`). The textures inside levels and models go through the same functions, but have a list of their own with 190 places
(`global_texture_list`).
