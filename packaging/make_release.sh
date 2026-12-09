#!/bin/bash
# One command from sources to the finished app.
#
#   make_release.sh [--rebuild] [--no-test] [make_app.sh options]
#
#   --rebuild   build Wine again even if a release build exists
#   --no-test   skip selftest.sh
#   the rest goes to make_app.sh:  --install  --dmg <file>  --dxmt <dir>
#
# Steps:
# 1. Wine and its libraries, relocatable, from pristine sources plus patches/, in
#    /Users/Shared/altium-launcher-build (a neutral folder, so that no personal folder
#    name ends up in the binaries). About six minutes on an M5 Pro.
# 2. The SpaceMouse pieces (spacemouse/build.sh) and the test probes (probes/build.sh).
# 3. The app (make_app.sh): Wine + DXMT + launcher + set-up window.
# 4. selftest.sh on the result.
# DXMT: DXMT's own CI builds expire, so the pinned one is kept as an asset of this
# project's "deps" release; fetch_dxmt.sh downloads and hash-checks it when no local
# copy exists (~/altium-wine/downloads/dxmt-0060b56d, or DXMT_DIR).
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; proj="$(cd "$here/.." && pwd)"
BUILDROOT=/Users/Shared/altium-launcher-build
rebuild=0; test=1; pass=()
while [ $# -gt 0 ]; do
  case "$1" in
    --rebuild) rebuild=1; shift ;;
    --no-test) test=0; shift ;;
    --dmg|--dxmt|--wine) pass+=("$1" "$2"); shift 2 ;;
    *) pass+=("$1"); shift ;;
  esac
done
mkdir -p "$BUILDROOT/downloads"
# Reuse downloads already made for the development build (they are hash-checked again).
for f in "$HOME"/altium-wine/downloads/*.tar*; do
  [ -f "$f" ] || continue
  [ -e "$BUILDROOT/downloads/$(basename "$f")" ] || ln "$f" "$BUILDROOT/downloads/" 2>/dev/null || cp "$f" "$BUILDROOT/downloads/"
done
if [ "$rebuild" = 1 ]; then
  for d in src build deps dist stage; do   # src too: patches apply to pristine sources
    [ -d "$BUILDROOT/$d" ] && /bin/rm -rf "/Users/Shared/altium-launcher-build/$d"
  done
fi
if [ ! -x "$BUILDROOT/dist/bin/wine" ] || [ ! -f "$BUILDROOT/dist/lib/libfreetype.6.dylib" ]; then
  ALTIUM_WINE_WORK="$BUILDROOT" RELOCATABLE=1 "$proj/build/build_wine.sh" all
fi
# DXMT: a kept copy, else the pinned build from this project's "deps" release.
[ -n "${DXMT_DIR:-}" ] || [ -d "$HOME/altium-wine/downloads/dxmt-0060b56d" ] || "$here/fetch_dxmt.sh"
"$proj/spacemouse/build.sh" >/dev/null
"$proj/probes/build.sh" >/dev/null || echo "note: some probes did not build; their self-test checks will fail"
"$here/make_app.sh" ${pass[@]+"${pass[@]}"}
if [ "$test" = 1 ]; then "$here/selftest.sh"; fi
