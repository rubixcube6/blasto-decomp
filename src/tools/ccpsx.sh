#!/usr/bin/env bash
# Thin Wine wrapper for one PsyQ tool, to run one by hand or in a check (setup.py --verify): the build itself goes through tools/psymake.sh and config/SN.INI.
#   The SDKs sit untouched under src/sdk/psyq-<release>/ in the CD's own layout
# (tools/sdk_setup.py):   GNU/ = compiler (CCPSX, CPPPSX, CC1PSX),  PSSN/BIN/ = ASPSX, PSYLINK, PSYLIB, SN.INI,
#                         PSX/BIN/ = CPE2X,  PSX/LIB/, PSX/INCLUDE/.
# usage: ccpsx.sh TOOL.EXE args...
#   PSYQ_SDK_ROOT   directory that holds psyq-4.0/ and psyq-4.1/ (default: ../sdk).  Linking needs a path without spaces
#                   (CCPSX's library list breaks on one): point this at a symlink.
#   PSYQ_COMPILER   which release's GNU/ directory supplies CPPPSX/CC1PSX: 4.1 (default) or 4.0, or a directory path.  Driver, linker, libraries and headers always come from 4.1.
#   PSYQ_ASSEMBLER  which release's PSSN/BIN supplies ASPSX: 4.1 (this script's default, ASPSX 2.67) or 4.0 (ASPSX
#                   2.56, the build's).
#   PSYQ_LINKER     which release's PSSN/BIN supplies PSYLINK: 4.1 (default, PSYLINK 2.60) or 4.0 (2.52).
#   PSYQ_DRIVER     which release's GNU/CCPSX.EXE is the driver: 4.1 (default) or 4.0.
#   PSYQ_LIBPATCH   a subdirectory of PSX/LIB/PATCHES put ahead of PSX/LIB on the library search path (e.g. 410: the
#                   4.1.0 LIBPRESS the SDK keeps for backwards compatibility).  Default: none.  The SDK tree stays untouched.
# - Every tool runs under `wine32` in the 32-bit prefix src/build/wine32 (tools/wine32.sh).
# - CC1PSX requires a Windows-style temp dir or it fails with
#   "\/cta00032: No such file or directory".
# - CCPSX (the driver) locates cpppsx/cc1psx/aspsx via *_PATH env vars;
#   paths must be Windows-style (Z: maps to /).
ROOT="${PSYQ_SDK_ROOT:-$(cd "$(dirname "$0")/../sdk" && pwd)}"
SDK="$ROOT/psyq-4.1"
case "${PSYQ_COMPILER:-4.1}" in
  4.0|4.1) GNU="$ROOT/psyq-${PSYQ_COMPILER:-4.1}/GNU" ;;
  *)       GNU="$PSYQ_COMPILER" ;;
esac
# Temp directory.  CC1PSX wants a Windows-style TMPDIR/TMP/TEMP (without one it fails with "\/cta00032: No such
# file or directory"), so the three are set, to ONE fixed directory (/tmp/ccpsx, created once, empty in practice).
# This does NOT isolate concurrent runs: Wine ignores them for CCPSX's own intermediate files (PQnn), which always go
# to C:\users\<user>\Temp, shared by every run -- so parallel builds collide there.
# Builds stay serial.
# CCPSX_TMPNAME may still name another directory under /tmp.
RUN_TMP="/tmp/ccpsx${CCPSX_TMPNAME:+_$CCPSX_TMPNAME}"
mkdir -p "$RUN_TMP"
export TMPDIR="Z:\\tmp\\${RUN_TMP#/tmp/}" \
       TMP="Z:\\tmp\\${RUN_TMP#/tmp/}" \
       TEMP="Z:\\tmp\\${RUN_TMP#/tmp/}"
# The developers' default library list (stdlib=) comes from the project's INI, src/config/SN.INI.  Its tool paths do not: they are the
# build's (tools/psymake.sh), and CCPSX prefers an INI's path to the environment's, so with them PSYQ_COMPILER and the other
# choices above would do nothing.  So CCPSX gets an INI with the list alone, in a folder without a space (SN_PATH).
CFG="/tmp/psyq_ini_$(id -u)"
mkdir -p "$CFG"
INI="$(printf '[ccpsx]\n'; grep '^stdlib=' "$(dirname "$0")/../config/SN.INI")"
if [ "$INI" != "$(cat "$CFG/SN.INI" 2> /dev/null)" ]; then printf '%s\n' "$INI" > "$CFG/SN.INI.$$"; mv "$CFG/SN.INI.$$" "$CFG/SN.INI"; fi
export SN_PATH="Z:$CFG"
export COMPILER_PATH="Z:$GNU"
export ASSEMBLER_PATH="Z:$ROOT/psyq-${PSYQ_ASSEMBLER:-4.1}\\PSSN\\BIN"
export LINKER_PATH="Z:$ROOT/psyq-${PSYQ_LINKER:-4.1}\\PSSN\\BIN"
export LIBRARY_PATH="${PSYQ_LIBPATCH:+Z:$SDK\\PSX\\LIB\\PATCHES\\$PSYQ_LIBPATCH;}Z:$SDK\\PSX\\LIB"
export C_INCLUDE_PATH="Z:$SDK\\PSX\\INCLUDE"
# All PsyQ tools are console programs; run headless so a crashed tool can't
# pop a Wine "do you wish to debug" / winedbg window (no display driver).
unset DISPLAY WAYLAND_DISPLAY
# A recursive make exports FILE and MAKEFLAGS (" -- FILE=..."); together they make
# the PsyQ tools fail every #include with "Invalid argument" (seen on INIT2's
# -I<sdk include> TUs).  The tools need none of them.
unset FILE MAKEFLAGS MFLAGS MAKELEVEL MAKEOVERRIDES
case "$1" in
  CC1PSX.EXE|CC1PLPSX.EXE|CPPPSX.EXE|CPLUSPSX.EXE) TOOL="$GNU/$1" ;;
  CCPSX.EXE)                                       TOOL="$ROOT/psyq-${PSYQ_DRIVER:-4.1}/GNU/$1" ;;
  *)                                               TOOL="$SDK/PSSN/BIN/$1" ;;
esac
# Wine: the 32-bit loader in the build's own 32-bit prefix, src/build/wine32 (tools/wine32.sh).
exec "$(dirname "$0")/wine32.sh" "$TOOL" "${@:2}"
