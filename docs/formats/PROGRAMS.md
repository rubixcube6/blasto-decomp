# The programs: PS-X EXE and SYSTEM.CNF

## SYSTEM.CNF

Plain text, lines end in CR LF. The console's kernel reads it from the root of the disc.

| Key | Value | Meaning |
|---|---|---|
| `BOOT` | `cdrom:\SCUS_944.12;1` | the program to start |
| `TCB` | `4` | threads the kernel makes room for |
| `EVENT` | `10` | events, in hex: 16 |
| `TACK` | `801fff00` | the stack of the first program. The key should be `STACK`: the first letter is missing |

## PS-X EXE

A header of 2,048 bytes, then the program as it lies in memory. The file is 2,048 bytes plus the size at 0x1C long. Nothing is relocated.

| Offset | What | In the six programs |
|---|---|---|
| 0x00 | `PS-X EXE` | |
| 0x10 | where it starts to run | see below |
| 0x14 | the first `$gp` | 0: the start-up code sets it |
| 0x18 | where it is loaded | 0x80014000 (the two loaders), 0x80034800 (the others) |
| 0x1C | size of the program | |
| 0x30 | the stack | 0x801FFFF0 |
| 0x4C | the region, as text | North America, but `BLASTO.EXE` says Japan. Nothing checks it |

| File | Starts at | Size at 0x1C | Source |
|---|---|---|---|
| `SCUS_944.12` | 0x8001D934 | 0xB800 | [`src/scus/`](../../src/scus/) |
| `BOOTUP.EXE` | 0x8001D830 | 0xB800 | [`src/bootup/`](../../src/bootup/) |
| `FRONTEND.EXE` | 0x8006A7D4 | 0x4F800 | [`src/frontend/`](../../src/frontend/), [`src/engine/`](../../src/engine/) |
| `INIT2.EXE` | 0x80066770 | 0x35000 | [`src/init2/`](../../src/init2/) |
| `BLASTO.EXE` | 0x800A6840 | 0x99800 | [`src/blasto/`](../../src/blasto/), [`src/engine/`](../../src/engine/) |
| `BABES.EXE` | 0x800A6758 | 0x99800 | the same files; `main.c` with `-DBABES` |

## How they start each other

1. The console starts `SCUS_944.12`. It clears the first 192 bytes of the block at 0x80010000, writes the first sound settings and button bindings there, names `FRONTEND` as the next program and starts it.
2. `FRONTEND.EXE` shows the menus and movies. When the player starts a game it names `BLASTO`, or `BABES` for a finished game (`ending` below is not 0).
3. From then on each program starts the next one through `BOOTUP.EXE` (`exec_program`): it writes the name into the block, loads `BOOTUP.EXE` and runs it.
   `BOOTUP.EXE` reads the name and loads that program.
4. `BLASTO.EXE` and `BABES.EXE` go back to `FRONTEND` in the same way.

`BABES.EXE` differs from `BLASTO.EXE` in a few lines of `main.c`: it begins with the level `BABES`, starts the script `BABVIEW`, a gallery, in place of the player, and leaves when start is pressed.

**The block at 0x80010000** lies below every program, so it survives when the next one is loaded. It is `struct boot_mailbox` in
[`engine.h`](../../src/engine/engine.h). The parts that decide what happens next:

| Offset | Member | Meaning |
|---|---|---|
| 0x08 | `attract_mode` | a demo runs |
| 0x0C | (`next_program` in the loaders) | the name of the next program |
| 0x18 | `group1_volume` ... `audio_mode` | the sound settings |
| 0x30 | `table` | the button bindings |
| 0x60 | `save_loaded` | a saved game was loaded: no intro |
| 0xA8 | `boot_once` | the first movie has been shown |
| 0xB0 | `ending` | not 0: `BABES.EXE` is started |
| 0xB4 | `ending_earned` | which ending movie is shown |

## INIT2.EXE

A tool to look at memory cards and to make a "dongle", a memory card that proves who owns it. No file on the disc holds the name `INIT2`, so nothing
starts it. It reads `DONGLE.NFO` from the hard disk of a developer's PC, through the development kit; the file is not on the disc. It is an adapted sample program of the PsyQ SDK.

The dongle is a saved game named `BESCES-00000DONGLE`. The word `DONGLE` stands as plain text at byte 100 of its first block, and the title,
company, person and date from `DONGLE.NFO` at 200, 300, 400 and 500. The functions are called `EncryptDongleInfo` and `DecryptDongleInfo`, but nothing is encrypted.
