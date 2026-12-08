#!/bin/bash
# Poor man's profiler for a document load: starts Altium from the app, opens a document and
# takes several all-thread stack snapshots with winedbg while it loads, then reports which
# modules the *running* threads were in. (macOS's `sample` cannot name x86 code under
# Rosetta.) Each snapshot pauses Altium for a few seconds. Altium must not be running.
#   profile_load.sh <windows path of document> [snapshots] [NAME=value ...]
set -uo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; . "$here/common.sh"; use_prefix clean
doc="${1:?document}"; shots="${2:-6}"; shift; shift || true
pgrep -f '^C:.Program Files.Altium.AD26.X2.exe' >/dev/null && { echo "Altium is running - close it first"; exit 1; }
probe() { WINEDEBUG=-all "$WINE" "C:\\probes\\$1" "${@:2}" 2>/dev/null; }
cp "$here"/../probes/*.exe "$WINEPREFIX/drive_c/probes/" 2>/dev/null
: > "$WORK/launch.env"; for kv in "$@"; do echo "$kv" >> "$WORK/launch.env"; done
out="$WORK/logs/profile"; rm -rf "$out"; mkdir -p "$out"
open "/Applications/Altium Designer.app"
for _ in $(seq 1 40); do sleep 3; probe windows_all.exe | grep -a -q TDocumentForm && break; done
sleep 25
probe open_in_altium.exe "$doc" >/dev/null
sleep 0.5
for i in $(seq 1 "$shots"); do
  WINEDEBUG=-all "$WINE" winedbg --command 'bt all' > "$out/bt$i.txt" 2>&1
  sleep 0.25
done
sleep 6
probe close_altium.exe >/dev/null
for _ in $(seq 1 25); do sleep 2; pgrep -f '^C:.Program Files.Altium.AD26.X2.exe' >/dev/null || break; done
rm -f "$WORK/launch.env"
python3 -I "$here/profile_summary.py" "$out"/bt*.txt
