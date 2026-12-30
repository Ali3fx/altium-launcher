#!/bin/bash
# What is on screen in a window that Direct3D drew to once and GDI draws to afterwards
# (probes/d3d9_dead_view_probe.c): WPF does this to Altium Designer's Properties panel.
#   env/dead_view_test.sh [case ...]
# Runs the probe in a throwaway environment (ALTIUM_LAUNCHER_HOME etc. from the caller, or
# the build folder's probe-home) and photographs the probe's window alone, by its number.
# Needs Screen Recording permission for the terminal and an unlocked screen; the pictures
# are temporary. Prints one line per case, the panel's area by colour, and PASS or FAIL:
#   gdi, dead, resized, moved   green (GDI's picture)
#   shared                      green (the device lives on for another window)
#   alive                       red   (the device lives: its frame stays)
#   again, late, redrawn        blue  (a new frame shows, or stays)
set -uo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; proj="$here/.."
B="${ALTIUM_LAUNCHER_BUILD:-/Users/Shared/altium-launcher-build}"
export ALTIUM_LAUNCHER_HOME="${ALTIUM_LAUNCHER_HOME:-$B/probe-home}" ALTIUM_LAUNCHER_LOGS="${ALTIUM_LAUNCHER_LOGS:-$B/probe-home/logs}"
E="${E:-$B/app/Altium Launcher.app/Contents/Resources/support/engine.sh}"
P="$ALTIUM_LAUNCHER_HOME/prefix/drive_c/probes"; mkdir -p "$P"; cp "$proj/probes/d3d9_dead_view_probe.exe" "$P/"
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
( cd "$P" && "$E" run 'C:\probes\d3d9_dead_view_probe.exe' "$@" > "$tmp/log" 2>&1 & )
swiftc -O "$proj/env/winid.swift" -o "$tmp/winid" 2>/dev/null || true
shot() {
  local id; id=$("$tmp/winid" 1000 600 2>/dev/null) || id=
  [ -n "$id" ] && screencapture -x -o -l"$id" -t png "$1" 2>/dev/null
}
seen=0
for i in $(seq 1 900); do
  n=$(grep -c '^SHOT ' "$tmp/log" 2>/dev/null); n=${n:-0}
  if [ "$n" -gt "$seen" ]; then
    seen=$n; name=$(grep '^SHOT ' "$tmp/log" | sed -n "${n}p" | cut -d' ' -f2 | tr -d '\r')
    sleep 0.3; shot "$tmp/$name.png" || echo "SCREEN $name: no picture (is the screen locked?)"
  fi
  grep -q '^done' "$tmp/log" 2>/dev/null && break
  sleep 0.1
done
grep -E 'FAILED' "$tmp/log"
fails=0
for f in "$tmp"/*.png; do
  [ -f "$f" ] || continue
  ffmpeg -hide_banner -loglevel error -y -i "$f" -f rawvideo -pix_fmt rgb24 "$tmp/raw" || continue
  size=$(sips -g pixelWidth -g pixelHeight "$f" | awk '/pixel/{printf "%s ", $2}')
  /usr/bin/python3 -I - "$tmp/raw" $size "$(basename "$f" .png)" <<'PY' || fails=$((fails + 1))
import sys
data = open(sys.argv[1], 'rb').read(); W, H, name = int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
def px(x, y): i = (y * W + x) * 3; return data[i], data[i + 1], data[i + 2]
# the probe's client area is where its magenta shows
xs = []; ys = []
for y in range(0, H, 2):
    for x in range(0, W, 2):
        r, g, b = px(x, y)
        if r > 220 and g < 60 and b > 220: xs.append(x); ys.append(y)
if not xs: print('SCREEN %s: the probe window was not found' % name); sys.exit(1)
x0, x1, y0, y1 = min(xs), max(xs), min(ys), max(ys); s = (x1 - x0 + 2) / 1000.0
c = dict(green=0, red=0, blue=0, black=0, magenta=0, other=0); n = 0
for y in range(60 + 6, 460 - 6, 6):
    for x in range(100 + 6, 500 - 6, 6):
        r, g, b = px(min(W - 1, int(x0 + x * s)), min(H - 1, int(y0 + y * s))); n += 1
        if g > 150 and r < 80 and b < 80: c['green'] += 1
        elif r > 150 and g < 80 and b < 80: c['red'] += 1
        elif b > 150 and r < 80 and g < 80: c['blue'] += 1
        elif r < 25 and g < 25 and b < 25: c['black'] += 1
        elif r > 220 and g < 60 and b > 220: c['magenta'] += 1
        else: c['other'] += 1
want = dict(alive='red', again='blue', late='blue', redrawn='blue').get(name, 'green')
ok = c[want] * 100 >= n * 98
print('SCREEN %-8s %s  %s' % (name, ' '.join('%s=%d%%' % (k, v * 100 // n) for k, v in c.items() if v), 'PASS' if ok else 'FAIL (want %s)' % want))
sys.exit(0 if ok else 1)
PY
done
[ "$seen" -gt 0 ] || { echo "the probe did not run:"; head -5 "$tmp/log"; exit 1; }
exit $fails
