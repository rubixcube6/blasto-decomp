# Functions that are not plain C

Eleven functions of `BLASTO.EXE` and `BABES.EXE` were not left as the compiler made them. Three of them are in `FRONTEND.EXE` too.

| Function | File | What it is, as far as can be seen | C version |
|---|---|---|---|
| `mesh_emit_g3`, `mesh_emit_gt3`, `draw_env_mapped` | `mesh.c` | draw models; compiled from C, then made faster by hand | yes |
| `memory_fill` | `pad_remap.c` | the same | yes |
| `blf_emit_g3_far` | `mesh.c` | draws a level's far faces; written in assembler | yes |
| `blf_emit_gt3_far`, `blf_emit_g3_near`, `blf_emit_gt3_near` | `level_faces.c` | draw a level's faces; written in assembler | yes |
| `sky_dome_emit` | `sky.c` | draws the sky; written in assembler. Two words of data stand in front of it | yes |
| `save_global_pointer`, `restore_global_pointer` | `global_pointer.c` | keep the register `$gp`, which C cannot name | not possible |

How sure is it? The last two are certain. The others are likely, not proven: they use registers, waiting times and traps in ways that this compiler never does.

## Two versions in the source

```c
#if !TUNE
void mesh_emit_g3(PlayerEntity *entity, int count)
{ ... plain C ... }
#else
#include "tuned/mesh_emit_g3.h"	/* as it was shipped */
#endif
```

`TUNE` in [`engine.h`](../src/engine/engine.h) is 1: the build that is compared with the disc uses the shipped text. With `-DTUNE=0` the C is compiled. The program then works the same but is no longer
byte-identical.

The C versions are ours, not the developers'. They were run beside the shipped functions in a simulator, on made-up cases and on all of the game's own levels and models, and left
the same results in memory. The game has also been played with them.

**When you change something:** the shipped texts were written for one place in memory. Addresses in them are written with labels, so that they stay right when the code moves.
