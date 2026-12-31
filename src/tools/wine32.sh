#!/usr/bin/env bash
# Runs a 32-bit Windows program (a PsyQ tool, or MS-DOS Player for PSYMAKE and CPE2X) under Wine's 32-bit loader `wine32`, in a
# 32-bit prefix the build owns under src/build/.  Host plumbing only: the programs,
# their arguments and their output are the same as under any other Wine.
#
# usage: wine32.sh PROGRAM args...
#   WINE32_PREFIX   the prefix directory (default: src/build/wine32, for CCPSX, CPPPSX, CC1PSX, ASPSX and PSYLINK;
#                   psymake.sh uses src/build/wine_dos).  Created on first use with `WINEARCH=win32 wineboot -i`.
#
# Why: Wine 10's `wine` always starts the 64-bit loader, which runs 32-bit programs in its own "experimental wow64
# mode", where ASPSX dies with a stack overflow.  `wine32` in a win32 prefix runs them natively.  The
# user's ~/.wine and the system's alternatives are not touched.  A prefix left by an older build (win64) is moved
# aside once, to <prefix>.win64-old, and made again.
#
# Source it to get only `wine32_prefix DIR` (creates DIR if needed and exports WINEPREFIX, WINEARCH, WINESERVER).
WINE32_SRC="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
# the wineserver that belongs to the 32-bit loader (warm-up `-p` and `-w` must use the same one, with WINEPREFIX set)
WINE32_SERVER=/usr/lib/i386-linux-gnu/wine/wineserver
[ -x "$WINE32_SERVER" ] || WINE32_SERVER=wineserver

wine32_prefix() {
  local pfx="$1"
  export WINEPREFIX="$pfx" WINEARCH=win32 WINESERVER="$WINE32_SERVER"
  if [ -f "$pfx/system.reg" ] && ! grep -q '^#arch=win32' "$pfx/system.reg"; then
    rm -rf "$pfx.win64-old"
    mv "$pfx" "$pfx.win64-old"
  fi
  if [ ! -d "$pfx/drive_c" ]; then
    mkdir -p "$pfx"
    wine32 wineboot -i < /dev/null > /dev/null 2>&1 || true
    "$WINE32_SERVER" -w 2> /dev/null || true
  fi
}

if [ "${BASH_SOURCE[0]}" = "$0" ]; then
  export WINEDEBUG="${WINEDEBUG:-fixme-all}"
  unset DISPLAY WAYLAND_DISPLAY
  wine32_prefix "${WINE32_PREFIX:-$WINE32_SRC/build/wine32}"
  exec wine32 "$@"
fi
