#!/bin/bash
# Measures how long Altium takes to start and to open documents, as CPU work: starts Altium
# from the app, then opens three bundled examples one after another and reports for each
# the wall time until the process is quiet again and the CPU seconds used (program / kernel).
# Altium must not be running; it is closed again at the end.
#   load_time.sh <label> [NAME=value ...]      (extra environment for this run)
set -uo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; . "$here/common.sh"; use_prefix clean
label="${1:?label}"; shift
RUN='^C:.Program Files.Altium.AD26.X2.exe'
pgrep -f "$RUN" >/dev/null && { echo "Altium is running - close it first"; exit 1; }
probe() { WINEDEBUG=-all "$WINE" "C:\\probes\\$1" "${@:2}" 2>/dev/null; }
cp "$here"/../probes/*.exe "$WINEPREFIX/drive_c/probes/" 2>/dev/null
: > "$WORK/launch.env"; for kv in "$@"; do echo "$kv" >> "$WORK/launch.env"; done
ex='C:\users\Public\Documents\Altium\AD26\Examples'
t0=$(python3 -I -c 'import time; print(time.time())')
open "/Applications/Altium Launcher.app"
for _ in $(seq 1 60); do sleep 2; probe windows_all.exe | grep -a -q TDocumentForm && break; done
pid=$(pgrep -f "$RUN" | head -1)
python3 -I - "$pid" "$t0" "$label" "${*:-default}" <<'PY' &
import ctypes, sys, time, subprocess
lib = ctypes.CDLL('/usr/lib/libproc.dylib')
class RU(ctypes.Structure):
    _fields_ = [('uuid', ctypes.c_uint8*16), ('user', ctypes.c_uint64), ('system', ctypes.c_uint64)] + [('pad', ctypes.c_uint64*48)]
class TB(ctypes.Structure): _fields_ = [('n', ctypes.c_uint32), ('d', ctypes.c_uint32)]
tb = TB(); ctypes.CDLL('/usr/lib/libSystem.dylib').mach_timebase_info(ctypes.byref(tb)); f = tb.n/tb.d/1e9
pid = int(sys.argv[1]); t0 = float(sys.argv[2])
def cpu():
    r = RU(); lib.proc_pid_rusage(pid, 2, ctypes.byref(r)); return r.user*f, r.system*f
def until_quiet(start_wall, limit=90):
    """wait until the process used < 0.7 CPU-s per second for 3 s running; return (wall, user, sys) of the busy part"""
    u0, s0 = cpu(); quiet = 0; last = (u0, s0); busy_end = time.time(); busy_cpu = (u0, s0)
    while time.time() - start_wall < limit:
        time.sleep(0.5); u, s = cpu(); used = (u - last[0]) + (s - last[1]); last = (u, s)
        if used < 0.35: quiet += 1
        else: quiet = 0; busy_end = time.time(); busy_cpu = (u, s)
        if quiet >= 6: break
    return busy_end - start_wall, busy_cpu[0] - u0, busy_cpu[1] - s0
w, u, s = until_quiet(t0); u, s = cpu()
print(f'== {sys.argv[3]}  [{sys.argv[4]}]')
print(f'   start-up            {w:5.1f} s wall   {u:5.1f} s program + {s:4.1f} s kernel CPU')
open('/private/tmp/claude-501/s/037116540704/scratchpad/altium_load_ready', 'w').write('1')
for name in ('board 1 (3.2 MB)', 'board 2 (6.8 MB)', 'schematic (0.3 MB)'):
    while True:
        try:
            if open('/private/tmp/claude-501/s/037116540704/scratchpad/altium_load_go').read().strip() == name: break
        except OSError: pass
        time.sleep(0.05)
    w, u, s = until_quiet(time.time(), 60)
    print(f'   {name:19s} {w:5.1f} s wall   {u:5.1f} s program + {s:4.1f} s kernel CPU')
    open('/private/tmp/claude-501/s/037116540704/scratchpad/altium_load_ready', 'w').write(name)
PY
mon=$!
wait_ready() { for _ in $(seq 1 400); do [ "$(cat /private/tmp/claude-501/s/037116540704/scratchpad/altium_load_ready 2>/dev/null)" = "$1" ] && return; sleep 0.25; done; }
rm -f /private/tmp/claude-501/s/037116540704/scratchpad/altium_load_ready /private/tmp/claude-501/s/037116540704/scratchpad/altium_load_go
wait_ready 1
open_doc() { probe open_in_altium.exe "$2" >/dev/null & echo "$1" > /private/tmp/claude-501/s/037116540704/scratchpad/altium_load_go; wait_ready "$1"; }
open_doc 'board 1 (3.2 MB)' "$ex\\SpiritLevel-SL1\\SL1 Xilinx Spartan-IIE PQ208 Rev1.02.PcbDoc"
open_doc 'board 2 (6.8 MB)' "$ex\\Mini PC\\Mini PC - SODIMM\\PC4-SODIMM_V200_RC_A1_20141015.PcbDoc"
open_doc 'schematic (0.3 MB)' "$ex\\SpiritLevel-SL1\\SL_FPGA_Auto_2E.SchDoc"
wait $mon 2>/dev/null
probe close_altium.exe >/dev/null
for _ in $(seq 1 25); do sleep 2; pgrep -f "$RUN" >/dev/null || break; done
pgrep -f "$RUN" >/dev/null && echo "   note: Altium did not close (a prompt may be open)"
rm -f "$WORK/launch.env" /private/tmp/claude-501/s/037116540704/scratchpad/altium_load_ready /private/tmp/claude-501/s/037116540704/scratchpad/altium_load_go
sleep 4
