#!/bin/bash
# What Direct3D 9 costs after a window it drew to is gone (probes/d3d9_lost_window_probe.c):
# WPF closes windows and their swap chains while its device keeps drawing into textures.
#   env/d3d9_lost_window_test.sh [draws]
# Runs the probe's three cases in a throwaway environment (ALTIUM_LAUNCHER_HOME etc. from the
# caller, or the build folder's probe-home) and counts how often wined3d moves its OpenGL
# context to the spare window. A good run prints three "ok" lines and LOST WINDOW OK: the right pixel, at most
# three moves, and the two cases with a destroyed window no slower than three times the
# case without. Before patch 53 both moved once per draw and took over ten times as long.
set -uo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; proj="$here/.."
B="${ALTIUM_LAUNCHER_BUILD:-/Users/Shared/altium-launcher-build}"
export ALTIUM_LAUNCHER_HOME="${ALTIUM_LAUNCHER_HOME:-$B/probe-home}" ALTIUM_LAUNCHER_LOGS="${ALTIUM_LAUNCHER_LOGS:-$B/probe-home/logs}"
E="${E:-$B/app/Altium Launcher.app/Contents/Resources/support/engine.sh}"
P="$ALTIUM_LAUNCHER_HOME/prefix/drive_c/probes"; mkdir -p "$P"; cp "$proj/probes/d3d9_lost_window_probe.exe" "$P/"
draws="${1:-2000}"; tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
fail=0; base=
for mode in none extra devwin; do
  ALTIUM_WINEDEBUG="fixme-all,err+all,warn+d3d" "$E" run 'C:\probes\d3d9_lost_window_probe.exe' "$mode" "$draws" > "$tmp/$mode" 2>&1
  line=$(grep -a '^LOST' "$tmp/$mode" | tr -d '\r')
  moves=$(grep -a -c 'Trying fallback to the backup window' "$tmp/$mode")
  us=$(printf '%s\n' "$line" | sed -n 's/.* \([0-9.]*\) us per draw.*/\1/p')
  [ "$mode" = none ] && base="$us"
  verdict=ok
  case "$line" in *"(right)"*) ;; *) verdict=FAIL ;; esac
  [ "$moves" -le 3 ] || verdict=FAIL
  if [ -n "$us" ] && [ -n "$base" ]; then
    awk -v a="$us" -v b="$base" 'BEGIN { exit !(a <= 3 * b) }' || verdict=FAIL
  else verdict=FAIL; fi
  [ "$verdict" = ok ] || fail=1
  echo "$verdict  ${line:-no result}  moves to the spare window: $moves"
done
[ "$fail" = 0 ] && echo "LOST WINDOW OK"
exit "$fail"
