#!/bin/bash
# Freeing DLLs while another thread flushes the write buffers (probes/unload_flush_probe.c), as
# the .NET collector does all the time. Under Rosetta that stopped the whole process for good,
# mostly within a second, until patch 60.
#   env/unload_flush_test.sh [seconds]
# Uses the environment of the caller (ALTIUM_LAUNCHER_HOME ..., E = engine.sh). A frozen probe
# cannot end itself, so this script does.
set -uo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; proj="$here/.."
B="${ALTIUM_LAUNCHER_BUILD:-/Users/Shared/altium-launcher-build}"
export ALTIUM_LAUNCHER_HOME="${ALTIUM_LAUNCHER_HOME:-$B/probe-home}" ALTIUM_LAUNCHER_LOGS="${ALTIUM_LAUNCHER_LOGS:-$B/probe-home/logs}"
E="${E:-$B/app/Altium Launcher.app/Contents/Resources/support/engine.sh}"
P="$ALTIUM_LAUNCHER_HOME/prefix/drive_c/probes"; mkdir -p "$P"; cp "$proj/probes/unload_flush_probe.exe" "$P/"
secs="${1:-10}"; out="$(mktemp)"; trap 'rm -f "$out"' EXIT; tag="tag$$x$RANDOM"
"$E" run 'C:\probes\unload_flush_probe.exe' "$secs" 4 2 40 "$tag" > "$out" 2>&1 & job=$!
for ((i = 0; i < (secs + 20) * 2; i++)); do kill -0 "$job" 2>/dev/null || break; sleep 0.5; done
pkill -9 -f "unload_flush_probe\.exe .*$tag" 2>/dev/null     # only the one this script started
line="$(grep -a '^UNLOAD FLUSH OK' "$out" | tr -d '\r')"
[ -n "$line" ] && { echo "$line"; echo "NO UNLOAD FREEZE"; exit 0; }
echo "FROZEN; last: $(grep -a '^t=' "$out" | tail -1 | tr -d '\r')"; exit 1
