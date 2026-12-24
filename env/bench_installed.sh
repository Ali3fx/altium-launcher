#!/bin/bash
# Speed measurements on an installed Altium Launcher (the app in /Applications and its data
# folder), as used for the figures in the README. It starts the user's own Altium, so close
# Altium first and leave the Mac alone while it runs. Frame rates come from the Mac driver's
# frame counter (WINE_MAC_FRAME_STATS=1 in launch.env), input from probes/drive_view.exe.
#   bench_installed.sh prepare                 copy four probes into C:\probes, write launch.env
#   bench_installed.sh start                   start Altium; time to the main window and to quiet
#   bench_installed.sh load <name> <doc>       open a document (Windows path); time until quiet
#   bench_installed.sh view <zoom|pan|orbit> <seconds>   drive the view; frames per second
#   bench_installed.sh key <character>         press a key (3 = 3D, 2 = 2D)
#   bench_installed.sh idle <samples>          CPU of Altium and the Wine server, 5 s samples
#   bench_installed.sh windows | close | cleanup
# "cleanup" removes launch.env and the probes again. Build the probes first: probes/build.sh
set -uo pipefail
S="${TMPDIR:-/tmp}/altium-launcher-bench"; mkdir -p "$S"
A="${ALTIUM_LAUNCHER_APP:-/Applications/Altium Launcher.app}"; ENG="$A/Contents/Resources/support/engine.sh"
DATA="${ALTIUM_LAUNCHER_HOME:-$HOME/Library/Application Support/Altium Launcher}"; PFX="$DATA/prefix"
REPO="$(cd "$(dirname "$0")/.." && pwd)"
RUN='^[A-Za-z]:\\.*\\X2\.exe'
PROBES="windows_all.exe open_in_altium.exe drive_view.exe close_altium.exe"
probe() { WINEDEBUG=-all "$ENG" run "C:\\probes\\$1" "${@:2}" 2>/dev/null; }
logfile() { ls -t "${ALTIUM_LAUNCHER_LOGS:-$HOME/Library/Logs/Altium Launcher}"/altium-*.log 2>/dev/null | head -1; }
lines() { wc -l < "$(logfile)" | tr -d ' '; }
apid() { pgrep -i -f "$RUN" | head -1; }
quiet() {  # quiet <pid> <start wall> <limit>: wall and CPU seconds until the process is quiet
  /usr/bin/python3 -I - "$1" "$2" "$3" <<'PY'
import ctypes, sys, time
lib = ctypes.CDLL('/usr/lib/libproc.dylib')
class RU(ctypes.Structure):
    _fields_ = [('uuid', ctypes.c_uint8*16), ('user', ctypes.c_uint64), ('system', ctypes.c_uint64)] + [('pad', ctypes.c_uint64*48)]
class TB(ctypes.Structure): _fields_ = [('n', ctypes.c_uint32), ('d', ctypes.c_uint32)]
tb = TB(); ctypes.CDLL('/usr/lib/libSystem.dylib').mach_timebase_info(ctypes.byref(tb)); f = tb.n/tb.d/1e9
pid = int(sys.argv[1]); t0 = float(sys.argv[2]); limit = float(sys.argv[3])
def cpu():
    r = RU(); lib.proc_pid_rusage(pid, 2, ctypes.byref(r)); return r.user*f, r.system*f
u0, s0 = cpu(); quiet = 0; last = (u0, s0); busy_end = time.time(); busy = (u0, s0)
while time.time() - t0 < limit:
    time.sleep(0.5); u, s = cpu(); used = (u - last[0]) + (s - last[1]); last = (u, s)
    if used < 0.35: quiet += 1
    else: quiet = 0; busy_end = time.time(); busy = (u, s)
    if quiet >= 6: break
print('%5.1f s wall   %5.1f s program + %4.1f s kernel CPU%s' % (busy_end - t0, busy[0] - u0, busy[1] - s0, '' if quiet >= 6 else '   (limit reached)'))
PY
}
fps() {
  tail -n +"$1" "$(logfile)" | grep -a 'frame stats:' | /usr/bin/python3 -I -c '
import re,sys,collections
rows=collections.defaultdict(list)
for l in sys.stdin:
    m=re.search(r"layer (\S+) (\d+x\d+): (\d+) frames in ([0-9.]+) s, longest gap (\d+) ms, avg wait for drawable ([0-9.]+)",l)
    if m: rows[(m[1],m[2])].append((int(m[3]),float(m[4]),int(m[5]),float(m[6])))
if not rows: print("   (no frames)"); raise SystemExit
k=max(rows,key=lambda k:sum(r[0] for r in rows[k])); r=rows[k]
per=[round(f/max(d,0.5)) for f,d,_,_ in r]
print("   view %s: fps per second: %s" % (k[1]," ".join(str(p) for p in per)))
s=sorted(per); print("   median %d fps, min %d, max %d" % (s[len(s)//2], s[0], s[-1]))
print("   longest gap per second (ms): %s" % " ".join(str(g) for _,_,g,_ in r))
print("   avg wait for a drawable (ms): %.1f" % (sum(w*f for f,_,_,w in r)/max(1,sum(f for f,_,_,_ in r))))'
}
case "${1:-}" in
  prepare)
    [ -n "$(apid)" ] && { echo "Altium is running - close it first"; exit 1; }
    [ -e "$DATA/launch.env" ] && { echo "launch.env exists already - not touching it"; exit 1; }
    [ -d "$PFX/drive_c/probes" ] || { mkdir -p "$PFX/drive_c/probes"; : > "$S/made-probes-dir"; }
    for p in $PROBES; do cp "$REPO/probes/$p" "$PFX/drive_c/probes/"; done
    echo "WINE_MAC_FRAME_STATS=1" > "$DATA/launch.env"; : > "$S/made-launch-env"
    echo prepared ;;
  start)
    t0=$(/usr/bin/python3 -I -c 'import time; print(time.time())')
    open "/Applications/Altium Designer.app"
    for _ in $(seq 1 90); do sleep 2; probe windows_all.exe | grep -a -q TDocumentForm && break; done
    pid=$(apid); [ -n "$pid" ] || { echo "Altium did not start"; exit 1; }
    t1=$(/usr/bin/python3 -I -c 'import time; print(time.time())')
    echo "   main window after   $(/usr/bin/python3 -I -c "print('%.1f' % ($t1-$t0))") s"
    echo "   start-up            $(quiet "$pid" "$t0" 240)" ;;
  load)
    pid=$(apid); t=$(/usr/bin/python3 -I -c 'import time; print(time.time())')
    probe open_in_altium.exe "$3" >/dev/null &
    printf '   %-19s %s\n' "$2" "$(quiet "$pid" "$t" 90)" ;;
  view)
    n=$(lines); probe drive_view.exe "$2" "$3" >/dev/null; sleep 1.2; echo " $2 ${3}s:"; fps "$n" ;;
  key) probe drive_view.exe key "$2" ;;
  idle)
    pid=$(apid); srv=$(pgrep -f 'bin/wineserver$' | head -1)
    top -l $(( $2 + 1 )) -s 5 -pid "$pid" -pid "$srv" -stats pid,cpu,csw,threads,mem 2>/dev/null |
      awk -v p="$pid" -v s="$srv" '$1==p {a=$2; c=$3; th=$4; m=$5} $1==s {w=$2}
        /^Processes:/ { if (n>0) printf "   sample %2d  altium %5s%%  wineserver %5s%%  (csw total %s, %s threads, mem %s)\n", n, a, w, c, th, m; n++ }
        END { printf "   sample %2d  altium %5s%%  wineserver %5s%%  (csw total %s, %s threads, mem %s)\n", n, a, w, c, th, m }' | tail -n +2 ;;
  windows) probe windows_all.exe | grep -a -v '^pid.*""' | cut -c1-140 ;;
  close)
    probe close_altium.exe
    for _ in $(seq 1 25); do sleep 2; [ -z "$(apid)" ] && break; done
    [ -n "$(apid)" ] && echo "note: Altium did not close (a prompt may be open)" || echo "Altium closed" ;;
  cleanup)
    [ -e "$S/made-launch-env" ] && rm -f "$DATA/launch.env" "$S/made-launch-env"
    for p in $PROBES; do rm -f "$PFX/drive_c/probes/$p"; done
    [ -e "$S/made-probes-dir" ] && { rmdir "$PFX/drive_c/probes" && rm -f "$S/made-probes-dir"; }
    ls "$DATA"; ls "$PFX/drive_c/probes" 2>&1 | head -3 ;;
  *) sed -n "2,14p" "$0"; exit 2 ;;
esac
