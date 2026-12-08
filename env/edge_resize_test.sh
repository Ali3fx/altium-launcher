#!/bin/bash
# Shows a title-bar-less popup with a sizing frame (probes/floater_test.exe) and
# drags its left edge and its bottom right corner with scripted mouse events
# (winemac's WINE_MAC_TEST_MOUSE aid: the real pointer is not touched).
#   edge_resize_test.sh <prefix>      prints the test window's log
set -uo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; . "$here/common.sh"
use_prefix "${1:?prefix}"
tmp="$(mktemp -d)"; P="$WINEPREFIX/drive_c/probes"; mkdir -p "$P"
cp "$here/../probes/floater_test.exe" "$P/"; rm -f "$P/ft.log"
( WINE_MAC_TEST_MOUSE="$tmp/mouse.txt" WINE_MAC_TEST_MOUSE_LOG=1 WINEDEBUG="${WINEDEBUG:--all}" \
    "$WINE" 'C:\probes\floater_test.exe' 'C:\probes\ft.log' 16 > "$tmp/wine.log" 2>&1 & )
for _ in $(seq 1 60); do sleep 0.5; grep -q start "$P/ft.log" 2>/dev/null && break; done
sleep 1.5
/usr/bin/python3 - "$P/ft.log" "$tmp/mouse.txt" "$(grep -a -c '"RetinaMode"="y"' "$WINEPREFIX/user.reg")" <<'PY'
import re, os, sys
t = open(sys.argv[1]).read(); scale = 2.0 if sys.argv[3] != "0" else 1.0
m = re.search(r'start.*window (-?\d+),(-?\d+)-(-?\d+),(-?\d+) client (\d+)x(\d+)', t)
l, tp, r, b, cw, ch = map(int, m.groups()); f = ((r - l) - cw) // 2
vl, vt, vr, vb = l + f, tp + f, r - f, b - f
pt = lambda x, y: "%.1f %.1f" % (x / scale, y / scale)
my = (vt + vb) // 2; mx = (vl + vr) // 2; s = []
s.append("300 move " + pt(mx, my))                       # middle: client
s.append("300 move " + pt(vl + 2, my))                   # inside the left band
s.append("300 down " + pt(vl + 2, my))
for i in range(1, 9): s.append("60 drag " + pt(vl + 2 - 20 * i, my))
s.append("200 up " + pt(vl + 2 - 160, my))
s.append("600 move " + pt(mx, my))
s.append("300 move " + pt(vr - 2, vb - 2))               # bottom right corner
s.append("300 down " + pt(vr - 2, vb - 2))
for i in range(1, 9): s.append("60 drag " + pt(vr - 2 + 25 * i, vb - 2 + 15 * i))
s.append("200 up " + pt(vr - 2 + 200, vb - 2 + 120))
s.append("600 move " + pt(mx + 10, my))                  # a click in the middle stays a client click
s.append("200 down " + pt(mx + 10, my))
s.append("150 up " + pt(mx + 10, my))
s.append("300 move " + pt(vl - 160 + 12, my))            # next to the band, after the resize: client
open(sys.argv[2] + ".tmp", "w").write("\n".join(s) + "\n"); os.rename(sys.argv[2] + ".tmp", sys.argv[2])
PY
sleep 9
cat "$P/ft.log"; grep -a "test mouse\|hidden sizing" "$tmp/wine.log" | head -${LINES_SHOWN:-12}
rm -rf "$tmp"
