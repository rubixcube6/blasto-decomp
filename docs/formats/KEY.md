# .KEY: recorded buttons

`LEVEL1/KEYDEMOS/KEY<level>_1.KEY`, played when the title screen is left alone. One halfword for each frame, without a head: the buttons of the first pad, 1 for pressed.

| Bit | Button | Bit | Button | Bit | Button | Bit | Button |
|---|---|---|---|---|---|---|---|
| 0 | L2 | 4 | triangle | 8 | select | 12 | up |
| 1 | R2 | 5 | circle | 9 | L3 | 13 | right |
| 2 | L1 | 6 | cross | 10 | R3 | 14 | down |
| 3 | R1 | 7 | square | 11 | start | 15 | left |

- Levels 1, 8, 15 and 17 have one, 2,497 to 3,471 frames long.
- `KEYSAVE.KEY` is a copy of `KEY17_1.KEY`; nothing reads it. It was most likely what the recorder wrote. The recorder is an empty function in the shipped game
  (`demo_record_input`).
- A demo is a normal game: it ends when fewer than 11 frames are left, when a life is lost or when someone presses a button.

Read by `demo_load_key` in [`pad.c`](../../src/blasto/pad.c).
