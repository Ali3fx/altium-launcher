#!/bin/bash
# What the screen shows while probes/tab_flash_probe.exe switches its "tabs".
#   env/tab_flash_test.sh [<ms before a Direct3D page draws> [recreate]]
#   PROBE=panel_pause_probe env/tab_flash_test.sh [<ms per block>]   (a paused panel dock)
# Runs the probe in a throwaway environment (ALTIUM_LAUNCHER_HOME etc. from the caller, or the
# build folder's probe-home), records only the probe window's interior (needs Screen Recording
# permission for the terminal; nothing else of the screen is kept) and prints, in order, what the
# page area showed and for how long: red/blue (Direct3D pages), green (GDI page), BLACK, or mixed.
# The probe window sits at 60,60 Windows pixels; the crop assumes display scaling 2.
set -uo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; proj="$here/.."
B="${ALTIUM_LAUNCHER_BUILD:-/Users/Shared/altium-launcher-build}"
export ALTIUM_LAUNCHER_HOME="${ALTIUM_LAUNCHER_HOME:-$B/probe-home}" ALTIUM_LAUNCHER_LOGS="${ALTIUM_LAUNCHER_LOGS:-$B/probe-home/logs}"
E="${E:-$B/app/Altium Launcher.app/Contents/Resources/support/engine.sh}"
PROBE="${PROBE:-tab_flash_probe}"
P="$ALTIUM_LAUNCHER_HOME/prefix/drive_c/probes"; mkdir -p "$P"; cp "$proj/probes/$PROBE.exe" "$P/"
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
# env/winrec.swift records the probe's window alone; without it (no Swift compiler, no such
# window) the screen is recorded and cropped to where the window sits
swiftc -O "$proj/env/winrec.swift" -o "$tmp/winrec" 2>/dev/null || true
( cd "$P" && "$E" run "C:\\probes\\$PROBE.exe" ${1:-} ${2:-} > "$tmp/log" 2>&1 & )
for i in $(seq 1 60); do grep -q ready "$tmp/log" 2>/dev/null && break; sleep 0.25; done
if [ -x "$tmp/winrec" ] && "$tmp/winrec" 12.5 100 64 "$tmp/rgb"; then :
else
  rm -f "$tmp/rgb"
  # avfoundation screen 0; -fps_mode passthrough and -fs keep the raw output bounded
  timeout 16 ffmpeg -hide_banner -loglevel error -f avfoundation -pixel_format bgr0 -capture_cursor 0 -framerate 60 \
  -i "$(ffmpeg -hide_banner -f avfoundation -list_devices true -i '' 2>&1 | sed -n 's/.*\[\([0-9]*\)\] Capture screen 0.*/\1/p'):none" \
  -t 12.5 -fs 200M -fps_mode passthrough -vf "crop=1000:640:200:240,scale=100:64" -f rawvideo -pix_fmt rgb24 "$tmp/rgb" 2>&1 | grep -v NSKVO
fi
/usr/bin/python3 -I - "$tmp/rgb" <<'PY'
import sys
data = open(sys.argv[1], 'rb').read(); W, H = 100, 64; n = len(data) // (W * H * 3)
def cls(r, g, b):
    if r < 40 and g < 40 and b < 40: return 'K'
    if r > 180 and g < 80 and b < 80: return 'R'
    if b > 180 and r < 80 and g < 80: return 'B'
    if g > 150 and r < 80 and b < 80: return 'G'
rows = []
for f in range(n):
    fr = data[f * W * H * 3:(f + 1) * W * H * 3]; c = dict(K=0, R=0, B=0, G=0)
    for i in range(0, len(fr), 3):
        k = cls(fr[i], fr[i + 1], fr[i + 2])
        if k: c[k] += 1
    rows.append(c)
area = max([max(r['R'], r['B'], r['G']) for r in rows] + [1])
def label(c):
    best = max('RBG', key=lambda k: c[k])
    if c[best] > 0.8 * area: return dict(R='red', B='blue', G='green')[best]
    if c['K'] > 0.5 * area: return 'BLACK'
    return 'mixed'
seq = []
for c in rows:
    l = label(c)
    if seq and seq[-1][0] == l: seq[-1][1] += 1
    else: seq.append([l, 1])
print(' '.join('%s:%dms' % (l, k * 1000 // 60) for l, k in seq))
PY
grep -E 'STEP|drawn|resumed' "$tmp/log" | tr '\n' ' '; echo
