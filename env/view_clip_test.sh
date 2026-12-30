#!/bin/bash
# What is seen of a Direct3D view while other windows of its top-level window are shown,
# hidden, moved, resized, restacked and reparented (probes/view_clip_probe.c). The view is
# drawn once, so everything depends on the driver being told about each change: this is
# the test for patch 57, which stopped telling it about changes that cannot concern a view.
#   env/view_clip_test.sh
#   WINE_UPDATE_ALL_CLIENT_SURFACES=1 env/view_clip_test.sh      the way it was before
# Runs the probe in a throwaway environment (ALTIUM_LAUNCHER_HOME etc. from the caller, or
# the build folder's probe-home) and photographs the probe's window alone, by its number.
# Needs Screen Recording permission for the terminal and an unlocked screen; the pictures
# are temporary. Prints one line per case with the colour of the areas L, R and B (see the
# probe) and PASS or FAIL.
set -uo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; proj="$here/.."
B="${ALTIUM_LAUNCHER_BUILD:-/Users/Shared/altium-launcher-build}"
export ALTIUM_LAUNCHER_HOME="${ALTIUM_LAUNCHER_HOME:-$B/probe-home}" ALTIUM_LAUNCHER_LOGS="${ALTIUM_LAUNCHER_LOGS:-$B/probe-home/logs}"
E="${E:-$B/app/Altium Launcher.app/Contents/Resources/support/engine.sh}"
P="$ALTIUM_LAUNCHER_HOME/prefix/drive_c/probes"; mkdir -p "$P"; cp "$proj/probes/view_clip_probe.exe" "$P/"
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
( cd "$P" && "$E" run 'C:\probes\view_clip_probe.exe' > "$tmp/log" 2>&1 & )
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
    sleep 0.3; shot "$tmp/$(printf '%02d' "$n")-$name.png" || echo "SCREEN $name: no picture (is the screen locked?)"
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
  name=$(basename "$f" .png); name=${name#*-}
  /usr/bin/python3 -I - "$tmp/raw" $size "$name" <<'PY' || fails=$((fails + 1))
import sys
data = open(sys.argv[1], 'rb').read(); W, H, name = int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
def px(x, y): i = (y * W + x) * 3; return data[i], data[i + 1], data[i + 2]
def colour(r, g, b):
    if r > 200 and g < 70 and b > 200: return 'magenta'
    if r > 200 and g > 200 and b < 90: return 'yellow'
    if g > 150 and r < 80 and b < 80: return 'green'
    if r > 150 and g < 80 and b < 80: return 'red'
    if b > 150 and r < 80 and g < 80: return 'blue'
    if r < 25 and g < 25 and b < 25: return 'black'
    return 'other'
# the probe's client area is where its magenta shows
xs = []; ys = []
for y in range(0, H, 2):
    for x in range(0, W, 2):
        if colour(*px(x, y)) == 'magenta': xs.append(x); ys.append(y)
if not xs: print('SCREEN %s: the probe window was not found' % name); sys.exit(1)
x0, x1, y0, y1 = min(xs), max(xs), min(ys), max(ys); s = (x1 - x0 + 2) / 1000.0
def area(ax0, ax1):
    c = {}; n = 0
    for y in range(60 + 8, 460 - 8, 6):
        for x in range(ax0 + 8, ax1 - 8, 6):
            k = colour(*px(min(W - 1, int(x0 + x * s)), min(H - 1, int(y0 + y * s)))); c[k] = c.get(k, 0) + 1; n += 1
    return c, n
want = dict(base='red red yellow', cover='red green yellow', uncover='red red yellow', slide='red green', slideback='red red',
            grow='red green', shrink='red red', under='red red yellow', raise_='red green yellow', lower='red red yellow',
            hidemove='red green yellow', hidden='yellow yellow yellow', shown='red red yellow', moved='magenta magenta red',
            movedback='red red yellow', reparent='yellow yellow red', reparentback='red red yellow')
want = want.get('raise_' if name == 'raise' else name, 'red red').split()
ok = True; out = []
for label, (ax0, ax1), w in zip('LRB', ((100, 300), (300, 500), (500, 900)), want + [None] * (3 - len(want))):
    c, n = area(ax0, ax1)
    out.append('%s %s' % (label, ' '.join('%s=%d%%' % (k, v * 100 // n) for k, v in sorted(c.items(), key=lambda i: -i[1]))))
    if w and c.get(w, 0) * 100 < n * 97: ok = False
print('SCREEN %-12s %-58s %s' % (name, '  '.join(out), 'PASS' if ok else 'FAIL (want %s)' % ' '.join(want)))
sys.exit(0 if ok else 1)
PY
done
[ "$seen" -gt 0 ] || { echo "the probe did not run:"; head -5 "$tmp/log"; exit 1; }
exit $fails
