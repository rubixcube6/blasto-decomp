# .GP: the scripts

Most of what happens in a level, the enemies' behaviour included, is not in C but in scripts of the developers' own language. A `.GP` file holds compiled scripts. The compiler is
not on the disc and is not part of this project, so the files are taken as they are.

Run by [`pathkern.c`](../../src/blasto/pathkern.c) (`gp_thread_run`). The records are at the head of [`engine.h`](../../src/engine/engine.h), "the scripts".

| File in `MODULES/` | Size | Sections | What |
|---|---|---|---|
| `PATHS.GP` | 82,272 | 16 | enemies and bosses |
| `MATT.GP` | 121,588 | 16 | the player, weapons, the levels' objects |
| `DYLAN.GP` | 27,152 | 4 | more objects, the babes' gallery |
| `BUZZ.GP` | 9,376 | 3 | more objects |
| `CHARDEF.GP` | 31,680 | 1 | every kind of character: model, animations, sizes |
| `LEVELS.GP` | 1,984 | 1 | what each level needs at its start |
| `MENU.GP` | 508 | 1 | the menu |
| `DAVE.GP` | 60 | 1 | nothing |

Four carry the first names of programmers. The game's credits (`LEVEL1/TIM/FINAL4.TIM`) list Dylan Cuthbert, Matt Duncan, Buzz Burrowes and Ratdogg "Dave" Williams.

## The file

| Offset | Meaning |
|---|---|
| 0x00 | 0xDEAFCABB |
| 0x04 | the size of the file |
| 0x08 | 1 |
| 0x0C | how many sections |
| 0x20 | the sections, 28 bytes each |

| Offset in a section's record | Meaning |
|---|---|
| 0x00 | where it is in the file |
| 0x04 | its size |
| 0x08 | its name, 8 letters. Each file has one named `COMMON`, which is always in memory; the others are read when a script asks for them |
| 0x10 | the size of its exports |
| 0x14 | the size of its code |
| 0x18 | how many exports |

A section is its exports and then its code. An export is a script that can be started by name, 20 bytes:

| Offset | Meaning |
|---|---|
| 0x00 | its name, 8 letters |
| 0x08 | its kind, 8 letters: `OBJ`, `TAGGED` (for faces of the level), `LEVEL`, `GLOBAL`, `COMMON` |
| 0x10 | short: where it starts in the code, in words. Short: how many words it has |

## The code

An instruction is a word that names one of the 705 functions in `script_natives` (`pathkern.c`), and its arguments. The scripts on the disc use 426 of them.

| Bits | Short form | Long form |
|---|---|---|
| 0 to 12 | the number of the function | the same |
| 13 | 1 | 0 |
| 14 | 2 bits: the kind of the one argument, less 1 | 8 bits: the kinds of the first two arguments |
| 16 | the argument | |
| 22 | | 5 bits: how many arguments |
| 27 | | 5 bits: how many values it takes off the stack when it is done |

In the long form the kinds of further arguments follow, eight to a word, and then the arguments.

| Kind | The argument is |
|---|---|
| 1, 6 | a number |
| 2, 3 | a variable, a short or an int. Below 0: on the thread's stack, counted from the top. Else in the record the script drives; when the upper half is not 0, in the record that a pointer there leads to |
| 4 | a place in the script: the upper half of the argument, counted from the argument's own position |
| 5 | a name of 8 letters |
| 7 | a text of 16 letters |
| 8 | a place in the section `COMMON` |

What the function returns says how it goes on: 1: again in the next frame; 2: with the next instruction; 3: with the next instruction, but in the next frame; 0 or less: at this
position, negated. A function leaves its result in `gp_thread->result`.

| Number | Function | |
|---|---|---|
| 417 | `gp_load` | a value becomes the result |
| 276 | `gp_assign` | the result goes into a variable |
| 421 | `gp_result_save` | the result goes on a stack |
| 675 | `gp_jump_if_zero` | |
| 688 | `gp_jump` | |
| 679 | `gp_call` | |
| 683 | `gp_return` | |
| 687 | `gp_sleep` | wait some frames |
| 684 | `gp_on` | start a script when something happens |
| 668 | `gp_thread_start` | start a script beside this one |

Each of these functions has a comment that says what it does with its arguments.
