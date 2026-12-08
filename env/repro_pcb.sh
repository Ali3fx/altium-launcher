#!/bin/bash
# Starts Altium fresh, waits for its main window, then makes it open a PCB
# document (default: a bundled example) and waits. Reproduces PCB-open bugs
# without anyone clicking.
#   WINEDEBUG=... repro_pcb.sh <prefix> <label> [seconds to wait after opening] [windows path]
set -uo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; . "$here/common.sh"
name="${1:?prefix}"; label="${2:?label}"; wait_s="${3:-40}"
doc="${4:-C:\\users\\Public\\Documents\\Altium\\AD26\\Examples\\SpiritLevel-SL1\\SL1 Xilinx Spartan-IIE PQ208 Rev1.02.PcbDoc}"
use_prefix "$name"
"$WINESERVER" -k 2>/dev/null; sleep 2
# ALTIUM_DESKTOP=WxH runs Altium inside one Wine "virtual desktop" window.
if [ -n "${ALTIUM_DESKTOP:-}" ]; then
  ( "$here/run.sh" "$name" "$label" explorer "/desktop=Altium,$ALTIUM_DESKTOP" 'C:\Program Files\Altium\AD26\X2.exe' >/dev/null 2>&1 & )
else
  ( "$here/run.sh" "$name" "$label" 'C:\Program Files\Altium\AD26\X2.exe' >/dev/null 2>&1 & )
fi
# A program only sees windows on its own Wine desktop, so the helpers must be
# started on the same virtual desktop as Altium.
# The helpers are copied to C:\probes (no spaces) and write to a file, because
# explorer does not pass a program's output back.
mkdir -p "$WINEPREFIX/drive_c/probes"; cp "$here"/../probes/*.exe "$WINEPREFIX/drive_c/probes/"
helper() {  # program.exe [one argument]
  local out="$WINEPREFIX/drive_c/probes/out.txt" line="C:\\probes\\$1"
  [ $# -gt 1 ] && line="$line $2"   # unquoted: the helper rejoins a path with spaces
  rm -f "$out"
  if [ -n "${ALTIUM_DESKTOP:-}" ]; then
    WINEDEBUG=-all "$WINE" explorer "/desktop=Altium,$ALTIUM_DESKTOP" cmd /c "$line > C:\\probes\\out.txt" 2>/dev/null
  else
    WINEDEBUG=-all "$WINE" cmd /c "$line > C:\\probes\\out.txt" 2>/dev/null
  fi
  for _ in 1 2 3 4 5 6; do [ -s "$out" ] && break; sleep 1; done
  cat "$out" 2>/dev/null
}
for _ in $(seq 1 15); do
  sleep 8
  helper windows_all.exe | grep -a -q TDocumentForm && break
done
sleep 20   # let startup settle
helper open_in_altium.exe "$doc" | tail -1
sleep "$wait_s"
helper windows_all.exe | sed -E 's/ -?[0-9]+x-?[0-9]+ at .*//' | cut -c1-150
ls -t "$WORK"/logs/runs/*-"$name-$label".log | head -1
