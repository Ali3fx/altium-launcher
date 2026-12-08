#!/bin/bash
# Runs a Windows program under Wine's debugger and prints registers and a
# backtrace at every exception, stopping shortly after the first access violation.
#   debug_exceptions.sh <prefix> <output log> <program.exe>
set -uo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; . "$here/common.sh"
use_prefix "${1:?prefix}"; out="${2:?log}"; exe="${3:?program}"
cmds="$(dirname "$out")/dbg-commands.txt"
# 'cont' leaves the startup stop; after that 'pass' hands each exception back to
# the program (a plain 'cont' would swallow it and change the program's behaviour).
{ echo cont; for _ in $(seq 1 80); do printf 'info reg\nbt\npass\n'; done; echo quit; } >"$cmds"
WINEDEBUG=-all "$WINE" reg add 'HKCU\Software\Wine\WineDbg' /v BreakOnFirstChance /t REG_DWORD /d 1 /f >/dev/null 2>&1
WINEDEBUG=-all "$WINE" winedbg --file "$(WINEDEBUG=-all "$WINE" winepath -w "$cmds" | tr -d '\r')" "$exe" >"$out" 2>&1 &
pid=$!
for _ in $(seq 1 150); do
  kill -0 $pid 2>/dev/null || break
  if grep -a -q -E 'page fault|c0000005' "$out" 2>/dev/null; then sleep 8; break; fi
  sleep 2
done
kill $pid 2>/dev/null
"$WINESERVER" -k 2>/dev/null   # ends every program in this prefix, debugger included
echo "done: $(grep -a -c -E 'First chance|Unhandled' "$out") exception stops logged in $out"
