#!/bin/bash
# Starting a program while another thread flushes the write buffers (probes/fork_flush_probe.c).
# The .NET collector flushes all the time. Under Rosetta a flush that met a fork, or a second
# flush, stopped the whole process for good: Altium froze that way on 27 Dec while it opened
# its 28th document. Patch 54 makes them take turns.
#   env/fork_flush_test.sh [seconds per case]
# Runs three cases in a throwaway environment (ALTIUM_LAUNCHER_HOME etc. from the caller, or
# the build folder's probe-home): with a thread that suspends the starting threads and
# flushes, as a collector does; without one; and with many threads. A good run prints three
# "ok" lines and NO FREEZE OK. Before patch 54 the first case gives no answer at all (the
# probe's own watchdog is frozen too), and this script ends the probe after the time is up.
set -uo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; proj="$here/.."
B="${ALTIUM_LAUNCHER_BUILD:-/Users/Shared/altium-launcher-build}"
export ALTIUM_LAUNCHER_HOME="${ALTIUM_LAUNCHER_HOME:-$B/probe-home}" ALTIUM_LAUNCHER_LOGS="${ALTIUM_LAUNCHER_LOGS:-$B/probe-home/logs}"
E="${E:-$B/app/Altium Launcher.app/Contents/Resources/support/engine.sh}"
P="$ALTIUM_LAUNCHER_HOME/prefix/drive_c/probes"; mkdir -p "$P"; cp "$proj/probes/fork_flush_probe.exe" "$P/"
secs="${1:-20}"; tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
fail=0

run_case() {   # run_case <name> <flush threads> <start threads> <idle threads> <collectors>
  local name="$1" out="$tmp/out" tag="tag$$x$RANDOM" job i line n verdict=ok; shift
  ALTIUM_WINEDEBUG="fixme-all,err+all" "$E" run 'C:\probes\fork_flush_probe.exe' "$secs" "$@" "$tag" > "$out" 2>&1 &
  job=$!; disown "$job" 2>/dev/null
  for ((i = 0; i < (secs + 30) * 2; i++)); do
    grep -a -q '^FORK FLUSH' "$out" && break
    kill -0 "$job" 2>/dev/null || break
    sleep 0.5
  done
  line=$(grep -a '^FORK FLUSH' "$out" | tr -d '\r')
  if [ -z "$line" ]; then
    # Frozen, watchdog and all. End the probe this case started, and nothing else.
    pkill -9 -f "fork_flush_probe\.exe .* $tag" 2>/dev/null
    line="no answer after $((secs + 30)) s; last: $(grep -a '^t=' "$out" | tail -1 | tr -d '\r')"
    verdict=FAIL
  fi
  for ((i = 0; i < 20; i++)); do kill -0 "$job" 2>/dev/null || break; sleep 0.5; done
  # A child whose parent was ended while it started stays behind; only this probe starts them.
  pkill -9 -f 'fork_flush_probe\.exe child' 2>/dev/null
  case "$line" in "FORK FLUSH OK"*) ;; *) verdict=FAIL ;; esac
  n=$(printf '%s\n' "$line" | sed -n 's/^FORK FLUSH OK: \([0-9]*\) processes.*/\1/p')
  [ "${n:-0}" -ge 20 ] || verdict=FAIL
  [ "$verdict" = ok ] || fail=1
  echo "$verdict  $name: $line"
}

run_case "with a collector" 2 2 40 1
run_case "without one"      2 2 40 0
run_case "many threads"     4 6 300 0
[ "$fail" = 0 ] && echo "NO FREEZE OK"
exit "$fail"
