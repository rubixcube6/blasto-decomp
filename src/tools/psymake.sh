#!/usr/bin/env bash
# Starts PsyQ's make (PSSN/BIN/PSYMAKE.EXE, a DOS program) on one program's makefile, src/<program>/makefile.mak.
#
# usage: psymake.sh PROGRAM [TARGET]     PROGRAM = bootup | scus | init2 | frontend | blasto; TARGET: one of the makefile's (default: its first)
#
# Host plumbing only; what is built, and how, stands in the makefile and in config/SN.INI:
# - PSYMAKE and CPE2X run under MS-DOS Player (sdk/msdos/msdos.exe), which starts the Win32 tools (CCPSX, ASMPSX) through Wine.
# - It runs in the output folder, build/<program>, so that the source folders stay clean; /b builds everything, whatever the dates say.
# - Drive P: of the Wine prefix is the SDK folder (src/sdk).  So SN.INI and the makefiles hold the same short paths on every machine.
# - The prefix is build/wine_dos, a 32-bit one (tools/wine32.sh).  MS-DOS Player looks at every drive letter and dies on one that has no root,
#   such as the disks Wine finds through the system bus: the bus is hidden, and the letters of a new prefix are cleared.
# PSYMAKE ends with 1 when a command fails, and so does this script.
#   PSYMAKEFILE     another makefile, by its DOS path from the output folder
set -e
SRC="$(cd "$(dirname "$0")/.." && pwd)"
PFX="$SRC/build/wine_dos"
export WINEDEBUG=-all DBUS_SYSTEM_BUS_ADDRESS=unix:path=/nonexistent
unset DISPLAY WAYLAND_DISPLAY
# what a recursive make exports breaks the tools' #includes; the paths come from SN.INI alone
unset FILE MAKEFLAGS MFLAGS MAKELEVEL MAKEOVERRIDES
unset COMPILER_PATH ASSEMBLER_PATH LINKER_PATH LIBRARY_PATH C_INCLUDE_PATH PSYQ_PATH
. "$SRC/tools/wine32.sh"
fresh=1; [ -d "$PFX/drive_c" ] && grep -q '^#arch=win32' "$PFX/system.reg" 2> /dev/null && fresh=
wine32_prefix "$PFX"
if [ -n "$fresh" ]; then
  for l in "$PFX"/dosdevices/*; do case "$(basename "$l")" in c:|z:|com*|lpt*) ;; *) rm -f "$l" ;; esac; done
fi
ln -sfn "$SRC/sdk" "$PFX/dosdevices/p:"
export SN_PATH='..\..\config' WINEPATH='P:\psyq-4.1\GNU;P:\psyq-4.1\PSSN\BIN;P:\psyq-4.1\PSX\BIN'
mkdir -p "$SRC/build/$1"
cd "$SRC/build/$1"
exec wine32 'P:\msdos\msdos.exe' 'P:\psyq-4.1\PSSN\BIN\PSYMAKE.EXE' /b /f "${PSYMAKEFILE:-..\\..\\$1\\makefile.mak}" ${2:+"$2"} < /dev/null
