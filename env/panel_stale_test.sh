#!/bin/bash
# What a docked side panel shows after the rearrangements in probes/panel_stale_probe.c: the
# probe reports the window's own pixels, this script adds what is on screen (a Direct3D view
# or a kept picture can cover them).
#   env/panel_stale_test.sh [case ...]
# Runs the probe in a throwaway environment (ALTIUM_LAUNCHER_HOME etc. from the caller, or the
# build folder's probe-home). The probe's window stays on top without taking the keyboard.
# Needs Screen Recording permission for the terminal; the pictures are temporary.
# A good line reads green=100% twice.
set -uo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; proj="$here/.."
B="${ALTIUM_LAUNCHER_BUILD:-/Users/Shared/altium-launcher-build}"
export ALTIUM_LAUNCHER_HOME="${ALTIUM_LAUNCHER_HOME:-$B/probe-home}" ALTIUM_LAUNCHER_LOGS="${ALTIUM_LAUNCHER_LOGS:-$B/probe-home/logs}"
E="${E:-$B/app/Altium Launcher.app/Contents/Resources/support/engine.sh}"
P="$ALTIUM_LAUNCHER_HOME/prefix/drive_c/probes"; mkdir -p "$P"; cp "$proj/probes/panel_stale_probe.exe" "$P/"
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
( cd "$P" && PROBE_SHOTS=1 "$E" run 'C:\probes\panel_stale_probe.exe' "$@" > "$tmp/log" 2>&1 & )
# A picture of the test window alone, by its window number: nothing else on the desktop is
# in it, and another program's window in front of it does not matter. Falls back to the
# screen area the window sits in.
swiftc -O "$proj/env/winid.swift" -o "$tmp/winid" 2>/dev/null || true
shot() {
  local id; id=$("$tmp/winid" 1000 600 2>/dev/null) || id=
  if [ -n "$id" ]; then screencapture -x -o -l"$id" -t png "$1" 2>/dev/null
  else screencapture -x -R 30,30,1120,720 -t png "$1" 2>/dev/null; fi
}
seen=0
for i in $(seq 1 600); do
  n=$(grep -c '^SHOT ' "$tmp/log" 2>/dev/null); n=${n:-0}
  if [ "$n" -gt "$seen" ]; then
    seen=$n; name=$(grep '^SHOT ' "$tmp/log" | sed -n "${n}p" | cut -d' ' -f2)
    sleep 0.25; shot "$tmp/$name.png"
  fi
  grep -q '^done' "$tmp/log" 2>/dev/null && break
  sleep 0.1
done
grep -E '^(ready|RESULT|NOTE|PANELS)' "$tmp/log"
for f in "$tmp"/*.png; do
  [ -f "$f" ] || continue
  ffmpeg -hide_banner -loglevel error -y -i "$f" -f rawvideo -pix_fmt rgb24 "$tmp/raw" || continue
  size=$(sips -g pixelWidth -g pixelHeight "$f" | awk '/pixel/{printf "%s ", $2}')
  /usr/bin/python3 -I - "$tmp/raw" $size "$(basename "$f" .png)" <<'PY'
import sys
data = open(sys.argv[1], 'rb').read(); W, H, name = int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
def px(x, y): i = (y * W + x) * 3; return data[i], data[i + 1], data[i + 2]
# the probe's client area is where its magenta shows
xs = []; ys = []
for y in range(0, H, 2):
    for x in range(0, W, 2):
        r, g, b = px(x, y)
        if r > 220 and g < 60 and b > 220: xs.append(x); ys.append(y)
if not xs: print('SCREEN %s: the probe window was not found' % name); sys.exit()
x0, x1, y0, y1 = min(xs), max(xs), min(ys), max(ys); s = (x1 - x0 + 2) / 1000.0
c = dict(green=0, black=0, blue=0, yellow=0, white=0, other=0); n = 0
for y in range(4, 592, 6):
    for x in range(450 + 4, 796 - 4, 6):
        r, g, b = px(min(W - 1, int(x0 + (200 + x) * s)), min(H - 1, int(y0 + y * s))); n += 1
        if g > 150 and r < 80 and b < 80: c['green'] += 1
        elif r < 25 and g < 25 and b < 25: c['black'] += 1
        elif b > 180 and r < 80 and g < 80: c['blue'] += 1
        elif r > 200 and g > 200 and b < 90: c['yellow'] += 1
        elif r > 235 and g > 235 and b > 235: c['white'] += 1
        else: c['other'] += 1
print('SCREEN %s ' % name + ' '.join('%s=%d%%' % (k, v * 100 // n) for k, v in c.items()))
PY
done
