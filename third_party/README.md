# MS-DOS Player

`msdos.7z` is [MS-DOS Player](https://takeda-toshiya.my.coocan.jp/msdos/) by Takeda Toshiya, the version of 29 November 2026, exactly as its author published it. It runs MS-DOS programs in a
console window. This project uses it to run two of the PsyQ SDK's tools, `PSYMAKE.EXE` and `CPE2X.EXE`.

It is a separate program and not covered by this repository's CC0. Its licence is the GNU General Public License, version 2 (`license/COPYING.txt` in the archive); some of its parts
have licences of their own, in the same folder. The archive holds the program's full source, in `source/`.

It is kept here because its author's site has only the newest version, and this one is known to give the right result. `src/tools/setup.py` checks its SHA-1 and installs it into `src/sdk/msdos/`.
