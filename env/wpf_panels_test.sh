#!/bin/bash
# Runs probes/wpf/wpfpanels (two WPF panels in one tab container, as Altium Designer's side
# panels are) in a throwaway environment and looks at the screen after each step: the panel
# has to show the page in front (green), never the hidden one (red) and no black.
#   wpf_panels_test.sh [b-first] [b-software] [settle <ms>] [step ...]
# Waits 5 s after each step before it looks (settle 5000) unless told otherwise: the switch-*
# steps need 1.8 s for their own sequence, and with the probe's 1.5 s they are judged before
# they are done and fail with "magenta=23%".
# Needs C:\wpftest in the environment (the .NET runtime copy and wpfpanels.exe/.dll, see
# probes/wpf/wpftest.cs). A good line reads "ok": green with the white box, nothing else.
set -uo pipefail
proj="$(cd "$(dirname "$0")/.." && pwd)"
B="${ALTIUM_LAUNCHER_BUILD:-/Users/Shared/altium-launcher-build}"
export ALTIUM_LAUNCHER_HOME="${ALTIUM_LAUNCHER_HOME:-$B/probe2}" ALTIUM_LAUNCHER_LOGS="${ALTIUM_LAUNCHER_LOGS:-$B/probe2/logs}"
E="${E:-$B/app/Altium Launcher.app/Contents/Resources/support/engine.sh}"
W="$ALTIUM_LAUNCHER_HOME/prefix/drive_c/wpftest"
[ -f "$W/wpfpanels.dll" ] || { echo "no wpfpanels.dll in $W" >&2; exit 2; }
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
case " $* " in *" settle "*) ;; *) set -- settle 5000 "$@" ;; esac
( cd "$W" && "$E" run 'C:\wpftest\wpfpanels.exe' "$@" > "$tmp/log" 2>&1 & )
# A picture of the test window alone, by its window number: nothing else on the desktop is
# in it, and another program's window in front of it does not matter. Falls back to the
# screen area the window sits in.
swiftc -O "$proj/env/winid.swift" -o "$tmp/winid" 2>/dev/null || true
shot() {
  # 1000 points wide on a plain display, 500 on a Retina one in the environment's sharp mode
  local id; id=$("$tmp/winid" 1000 600 2>/dev/null) || id=$("$tmp/winid" 500 300 2>/dev/null) || id=
  if [ -n "$id" ]; then screencapture -x -o -l"$id" -t png "$1" 2>/dev/null
  else screencapture -x -R 30,30,500,300 -t png "$1" 2>/dev/null; fi
}
seen=0
for i in $(seq 1 4500); do   # up to 7.5 min: 26 steps of 8 s each with settle 5000
  n=$(grep -a -c '^SHOT ' "$tmp/log" 2>/dev/null); n=${n:-0}
  if [ "$n" -gt "$seen" ]; then
    seen=$n; name=$(grep -a '^SHOT ' "$tmp/log" | tr -d '\r' | sed -n "${n}p" | cut -d' ' -f2)
    sleep 0.25; shot "$tmp/$name.png"
  fi
  grep -a -q '^done' "$tmp/log" 2>/dev/null && break
  sleep 0.1
done
tr -d '\r' < "$tmp/log" > "$tmp/log.txt"; mv "$tmp/log.txt" "$tmp/log"      # the program writes Windows line ends
grep -a -E '^(ready|unknown|UNDER)' "$tmp/log"
[ -n "${KEEP:-}" ] && mkdir -p "$KEEP" && cp "$tmp"/*.png "$tmp/log" "$KEEP/" 2>/dev/null   # KEEP=<folder>: keep the pictures
for name in $(grep -a '^SHOT ' "$tmp/log" | cut -d' ' -f2); do
  f="$tmp/$name.png"; [ -f "$f" ] || continue
  state=$(grep -a "^STATE $name " "$tmp/log" | tail -1)
  width=$(printf '%s\n' "$state" | sed -E 's/.* properties [a-z]+ ([0-9]+),.*/\1/')
  ffmpeg -hide_banner -loglevel error -y -i "$f" -f rawvideo -pix_fmt rgb24 "$tmp/raw" || continue
  size=$(sips -g pixelWidth -g pixelHeight "$f" | awk '/pixel/{printf "%s ", $2}')
  /usr/bin/python3 -I - "$tmp/raw" $size "$name" "${width:-496}" "$state" <<'PY'
import sys
data = open(sys.argv[1], 'rb').read(); W, H, name, width, state = int(sys.argv[2]), int(sys.argv[3]), sys.argv[4], int(sys.argv[5]), sys.argv[6]
def px(x, y): i = (y * W + x) * 3; return data[i], data[i + 1], data[i + 2]
xs = []; ys = []
for y in range(0, H, 2):
    for x in range(0, W // 2, 2):          # the left half of the form is always its magenta
        r, g, b = px(x, y)
        if r > 220 and g < 60 and b > 220: xs.append(x); ys.append(y)
if not xs: print('SCREEN %s: the probe window was not found' % name); sys.exit()
x0, y0, y1 = min(xs), min(ys), max(ys); s = (y1 - y0 + 2) / 600.0
c = dict(green=0, red=0, black=0, white=0, magenta=0, other=0); n = 0; stale = 0
for y in range(6, 594, 6):
    for x in range(500 + 4, 996 - 4, 6):
        # left of the panel the form's magenta has to show, in the panel its page
        if x < 996 - width - 4:
            r, g, b = px(min(W - 1, int(x0 + x * s)), min(H - 1, int(y0 + y * s)))
            if not (r > 220 and g < 60 and b > 220): stale += 1
            continue
        if x < 996 - width + 4: continue
        r, g, b = px(min(W - 1, int(x0 + x * s)), min(H - 1, int(y0 + y * s))); n += 1
        if g > 150 and r < 90 and b < 90: c['green'] += 1
        elif r > 180 and g < 80 and b < 80: c['red'] += 1
        elif r < 25 and g < 25 and b < 25: c['black'] += 1
        elif r > 225 and g > 225 and b > 225: c['white'] += 1
        elif r > 220 and g < 60 and b > 220: c['magenta'] += 1
        else: c['other'] += 1
ok = c['green'] * 100 // n >= 93 and not c['red'] and not c['black'] and not c['magenta'] and not stale
print('SCREEN %-24s %s  %s%s' % (name, 'ok  ' if ok else 'FAIL', ' '.join('%s=%d%%' % (k, v * 100 // n) for k, v in c.items() if v),
                                 '  left of the panel: %d stale points' % stale if stale else ''))
PY
done
