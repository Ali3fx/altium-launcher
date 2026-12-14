#!/bin/bash
# Builds every probe (small Windows test programs) into probes/*.exe with mingw-w64.
#   probes/build.sh [name ...]      (default: all)
set -uo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; cd "$here"
CC=x86_64-w64-mingw32-gcc
LIBS="-luser32 -lgdi32 -lole32 -loleaut32 -luuid -ladvapi32 -lshell32 -ld3d11 -ldxgi -ldxguid -ld2d1 -ldwrite \
-ld3d9 -lbcrypt -lwininet -liphlpapi -lws2_32 -lwinmm -lpsapi"
fails=0
[ $# -gt 0 ] || set -- *.c
for c in "$@"; do
  c="${c%.c}.c"; exe="${c%.c}.exe"
  flags="-O2 -Wall -Wno-unused"
  grep -q "wmain" "$c" && flags="$flags -municode"
  if ! $CC $flags -o "$exe" "$c" $LIBS 2>"/tmp/probe-build-$$.log"; then
    echo "FAILED $c"; sed 's/^/    /' "/tmp/probe-build-$$.log" | head -8; fails=$((fails + 1))
  fi
done
rm -f "/tmp/probe-build-$$.log"
echo "$(ls *.exe 2>/dev/null | wc -l | tr -d ' ') probes built, $fails failed"
exit "$fails"
