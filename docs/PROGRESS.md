# Progress

The decompilation is finished. All six programs, the data archive and the disc image come out byte for byte.

| Date | |
|---|---|
| 7 October 2026 | the project starts |
| 29 November 2026 | the two loaders are finished |
| 1 December 2026 | `INIT2.EXE` |
| 23 December 2026 | `FRONTEND.EXE` |
| 30 December 2026 | `BLASTO.EXE` and `BABES.EXE`, and with them the project, after twelve weeks |

| Program | Game functions | as C | as assembly | Source |
|---|---|---|---|---|
| `BLASTO.EXE` and `BABES.EXE` | 1,733 | 1,722 | 11, nine of them also as C | `src/blasto/`, `src/engine/` |
| `FRONTEND.EXE` | 607 | 604 | 3, one of them also as C | `src/frontend/`, `src/engine/` |
| `INIT2.EXE` | 87 | all | | `src/init2/` |
| `BOOTUP.EXE`, `SCUS_944.12` | 6 each | all | | `src/bootup/`, `src/scus/` |

- The assembly functions: [`HAND_TUNED.md`](HAND_TUNED.md).
- Sony's library functions are not in this repository. They are linked from your own copy of the SDK.
- The scripts (`.GP`) are data files of the game and are not decompiled to source ([`GP.md`](formats/GP.md)).
- Names of functions, variables and files are ours, except where the game's own texts give them. The comments are ours.
