#!/bin/bash
# What the screen shows while probes/ui_churn_probe.exe rebuilds parts of its window the way
# Altium Designer does (see the probe for the three cases).
#   env/glitch_test.sh panel|panel-early|doc|startup
# Runs the probe in a throwaway environment (ALTIUM_LAUNCHER_HOME etc. from the caller, or the
# build folder's probe-home), records only the probe's window (needs Screen Recording
# permission for the terminal; the recording is a small temporary file, deleted at the end) and
# prints, for each part of the window, what it showed and for how long:
#   red green blue yellow (the probe's own drawing), BLACK, WHITE, other (anything else, such
#   as a start-up curtain), mixed.
# A good result has no BLACK or WHITE between two colours. The crop assumes display scaling 2.
set -uo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; proj="$here/.."
B="${ALTIUM_LAUNCHER_BUILD:-/Users/Shared/altium-launcher-build}"
export ALTIUM_LAUNCHER_HOME="${ALTIUM_LAUNCHER_HOME:-$B/probe-home}" ALTIUM_LAUNCHER_LOGS="${ALTIUM_LAUNCHER_LOGS:-$B/probe-home/logs}"
E="${E:-$B/app/Altium Launcher.app/Contents/Resources/support/engine.sh}"
mode="${1:-panel}"
case "$mode" in
  panel|panel-early) crop="1400:940:100:120"; size="350:235"; secs=13;   zones="panel:.05:.95:.05:.95" ;;
  doc)     crop="1400:940:100:120"; size="350:235"; secs=13.5; zones="page:.05:.95:.25:.95 bar:.38:.62:.035:.065" ;;
  startup) crop="iw:ih-160:0:150";  size="288:152"; secs=11;   zones="left:.03:.17:.1:.9 doc:.25:.75:.1:.9 home:.27:.36:.14:.24 right:.83:.97:.1:.9"
           # the start-up curtain is something the launcher asks for, for Altium only
           export WINE_MAC_STARTUP_CURTAIN_MS="${WINE_MAC_STARTUP_CURTAIN_MS-12000}" ;;
  *) echo "usage: $0 panel|panel-early|doc|startup" >&2; exit 2 ;;
esac
P="$ALTIUM_LAUNCHER_HOME/prefix/drive_c/probes"; mkdir -p "$P"; cp "$proj/probes/ui_churn_probe.exe" "$P/"
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
# env/winrec.swift records the probe's window alone; without it (no Swift compiler, no such
# window) the screen is recorded and cropped to where the window sits
swiftc -O "$proj/env/winrec.swift" -o "$tmp/winrec" 2>/dev/null || true
( cd "$P" && "$E" run 'C:\probes\ui_churn_probe.exe' "$mode" > "$tmp/log" 2>&1 & )
for i in $(seq 1 80); do grep -q ready "$tmp/log" 2>/dev/null && break; sleep 0.25; done
W="${size%:*}"; H="${size#*:}"
if [ "$mode" != startup ] && [ -x "$tmp/winrec" ] && "$tmp/winrec" "$secs" "$W" "$H" "$tmp/rgb"; then :
else
  rm -f "$tmp/rgb"
  # avfoundation screen 0; -fps_mode passthrough and -fs keep the raw output bounded
  timeout $(( ${secs%.*} + 5 )) ffmpeg -hide_banner -loglevel error -f avfoundation -pixel_format bgr0 -capture_cursor 0 -framerate 60 \
  -i "$(ffmpeg -hide_banner -f avfoundation -list_devices true -i '' 2>&1 | sed -n 's/.*\[\([0-9]*\)\] Capture screen 0.*/\1/p'):none" \
  -t "$secs" -fs 300M -fps_mode passthrough -vf "crop=$crop,scale=$size" -f rawvideo -pix_fmt rgb24 "$tmp/rgb" 2>&1 | grep -v NSKVO
fi
/usr/bin/python3 -I - "$tmp/rgb" "$W" "$H" $zones <<'PY'
import sys
data = open(sys.argv[1], 'rb').read(); W, H = int(sys.argv[2]), int(sys.argv[3]); n = len(data) // (W * H * 3)
zones = [(z.split(':')[0],) + tuple(float(v) for v in z.split(':')[1:]) for z in sys.argv[4:]]
def cls(r, g, b):
    if r < 12 and g < 12 and b < 12: return 'K'
    if r > 243 and g > 243 and b > 243: return 'W'
    if r > 180 and g > 180 and b < 90: return 'Y'
    if r > 180 and g < 80 and b < 80: return 'R'
    if b > 180 and r < 80 and g < 80: return 'B'
    if g > 150 and r < 80 and b < 80: return 'G'
    return 'O'
names = dict(K='BLACK', W='WHITE', Y='yellow', R='red', B='blue', G='green', O='other')
frames = [data[f * W * H * 3:(f + 1) * W * H * 3] for f in range(n)]
# the probe's window is where it ever drew one of its own colours
x0 = y0 = 10 ** 9; x1 = y1 = -1
for fr in frames[::6]:
    for y in range(0, H, 2):
        row = fr[y * W * 3:(y + 1) * W * 3]
        for x in range(0, W, 2):
            if cls(row[x * 3], row[x * 3 + 1], row[x * 3 + 2]) in 'RGB':
                if x < x0: x0 = x
                if x > x1: x1 = x
                if y < y0: y0 = y
                if y > y1: y1 = y
if x1 < 0: print('the probe window was not found in the recording (%d frames)' % n); sys.exit(1)
bw, bh = x1 - x0 + 1, y1 - y0 + 1
for name, fx0, fx1, fy0, fy1 in zones:
    seq = []
    for fr in frames:
        c = {}
        for y in range(y0 + int(fy0 * bh), y0 + int(fy1 * bh) + 1):
            for x in range(x0 + int(fx0 * bw), x0 + int(fx1 * bw) + 1):
                i = (y * W + x) * 3; k = cls(fr[i], fr[i + 1], fr[i + 2]); c[k] = c.get(k, 0) + 1
        total = sum(c.values()); best = max(c, key=c.get)
        l = names[best] if c[best] > 0.85 * total else 'mixed'
        if seq and seq[-1][0] == l: seq[-1][1] += 1
        else: seq.append([l, 1])
    print('%-6s %s' % (name, ' '.join('%s:%dms' % (l, k * 1000 // 60) for l, k in seq)))
PY
# the probe outlives the recording by a moment: do not leave its window to the next test
for i in $(seq 1 60); do grep -q '^t=[0-9]* done' "$tmp/log" && break; sleep 0.25; done; sleep 1
grep -E 'STEP|drawn|done|hold:' "$tmp/log" | tr '\n' ' '; echo
