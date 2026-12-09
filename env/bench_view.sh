#!/bin/bash
# Repeatable speed test of a document view. Starts Altium from the app, opens a document,
# then zooms and pans it with synthetic input and reports frames per second, second by
# second, from the Mac driver's frame counter (WINE_MAC_FRAME_STATS). With "3d" it also
# switches a PCB to 3D and compares mouse orbiting with simulated SpaceMouse motion.
# Altium must not be running; it is closed again at the end.
#   bench_view.sh <label> <windows path of document> [3d] [NAME=value ...]   (extra environment)
set -uo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; . "$here/common.sh"; use_prefix clean
label="${1:?label}"; doc="${2:?document}"; shift 2
three_d=""; [ "${1:-}" = "3d" ] && { three_d=1; shift; }
pgrep -f '^C:.Program Files.Altium.AD26.X2.exe' >/dev/null && { echo "Altium is running - close it first"; exit 1; }
probe() { WINEDEBUG=-all "$WINE" "C:\\probes\\$1" "${@:2}" 2>/dev/null; }
cp "$here"/../probes/*.exe "$WINEPREFIX/drive_c/probes/" 2>/dev/null
{ echo "WINE_MAC_FRAME_STATS=1"; for kv in "$@"; do echo "$kv"; done; } > "$WORK/launch.env"
open "/Applications/Altium Launcher.app"
for _ in $(seq 1 40); do sleep 3; probe windows_all.exe | grep -a -q TDocumentForm && break; done
sleep 25
log="$(ls -t "$HOME/Library/Logs/Altium Launcher"/altium-*.log | head -1)"
lines() { wc -l < "$log" | tr -d ' '; }
fps() {  # from-line: frames per burst for the busiest layer
  tail -n +"$1" "$log" | grep -a 'frame stats:' | python3 -I -c '
import re,sys,collections
rows=collections.defaultdict(list)
for l in sys.stdin:
    m=re.search(r"layer (\S+) (\d+x\d+): (\d+) frames in ([0-9.]+) s, longest gap (\d+) ms, avg wait for drawable ([0-9.]+)",l)
    if m: rows[(m[1],m[2])].append((int(m[3]),float(m[4]),int(m[5]),float(m[6])))
if not rows: print("   (no frames)"); raise SystemExit
k=max(rows,key=lambda k:sum(r[0] for r in rows[k])); r=rows[k]
print("   view %s: fps per second: %s" % (k[1]," ".join("%d" % round(f/max(d,0.5)) for f,d,_,_ in r)))
print("   longest gap per second (ms): %s" % " ".join(str(g) for _,_,g,_ in r))
print("   avg wait for a drawable (ms): %.1f" % (sum(w*f for f,_,_,w in r)/max(1,sum(f for f,_,_,_ in r))))'
}
d2d() {  # from-line: medians of the Direct2D per-frame statistics (needs WINE_D2D_STATS=1)
  tail -n +"$1" "$log" | grep -a 'd2d frame:' | python3 -I -c '
import re,sys,statistics as st
rows=[]
for l in sys.stdin:
    m=re.search(r"d2d frame: (\d+) draws, (\d+) glyph runs, ([0-9.]+) ms drawing, ([0-9.]+) ms since previous frame, ([0-9.]+) ms inside d2d1 \((.*)\)",l)
    if m: rows.append((int(m[1]),int(m[2]),float(m[3]),float(m[4]),float(m[5]),m[6]))
if len(rows)<3: raise SystemExit
med=lambda i: st.median(r[i] for r in rows)
print("   Direct2D per frame (median of %d): %d draws, %d glyph runs, %.1f ms drawing of which %.1f ms inside d2d1; %.1f ms between frames" % (len(rows),med(0),med(1),med(2),med(4),med(3)))
parts={}
for r in rows:
    for name,calls,ms in re.findall(r"(\w+) (\d+)/([0-9.]+)",r[5]): parts.setdefault(name,[]).append((int(calls),float(ms)))
print("   inside d2d1 (calls / ms): "+", ".join("%s %d / %.1f" % (k,st.median(c for c,_ in v),st.median(m for _,m in v)) for k,v in parts.items()))'
}
echo "== $label: $(echo "$doc" | sed 's/.*\\//')  ${*:-default settings}"
t0=$(date +%s); probe open_in_altium.exe "$doc" >/dev/null; sleep 8
n=$(lines); probe drive_view.exe zoom 12 >/dev/null; sleep 1
echo " zoom, starting 8 s after the open request:"; fps "$n"; d2d "$n"
n=$(lines); probe drive_view.exe pan 8 >/dev/null; sleep 1
echo " pan:"; fps "$n"; d2d "$n"
n=$(lines); probe drive_view.exe zoom 6 >/dev/null; sleep 1
echo " zoom again (warm):"; fps "$n"; d2d "$n"
if [ -n "$three_d" ]; then
  probe drive_view.exe key 3 >/dev/null; sleep 6
  n=$(lines); probe drive_view.exe orbit 8 >/dev/null; sleep 1
  echo " 3D orbit with the mouse:"; fps "$n"
  n=$(lines); sm="$WINEPREFIX/drive_c/ProgramData/WineSpaceMouse"
  python3 -I - "$sm/state.bin" <<'PY'
import mmap,struct,sys,time
f=open(sys.argv[1],'r+b'); m=mmap.mmap(f.fileno(),68)
def pub(axis):
    seq=struct.unpack_from('<I',m,4)[0]; struct.pack_into('<I',m,4,seq+1)
    struct.pack_into('<6h',m,8,*axis); struct.pack_into('<I',m,4,seq+2)
t=time.time(); i=0
while time.time()-t<8: pub((0,0,0,0,120+i%2,60)); i+=1; time.sleep(0.012)
pub((0,0,0,0,0,0))
PY
  sleep 1; echo " 3D rotation with simulated SpaceMouse motion (80 events/s offered):"; fps "$n"
  grep -a 'sensor events' "$sm/tdxinput.log" | tail -4 | sed 's/^[0-9]* /   /'
  probe drive_view.exe key 2 >/dev/null; sleep 2
fi
probe close_altium.exe >/dev/null
for _ in $(seq 1 25); do sleep 2; pgrep -f '^C:.Program Files.Altium.AD26.X2.exe' >/dev/null || break; done
pgrep -f '^C:.Program Files.Altium.AD26.X2.exe' >/dev/null && echo " note: Altium did not close (a prompt may be open)"
rm -f "$WORK/launch.env"
