#!/bin/bash
# Closes Altium normally, starts it again with network tracing and, while the
# "Connect to Workspace" box is up, records what the program is waiting in:
# open connections (lsof), native stacks (sample) and Windows-side stacks (winedbg).
#   [NOSAMPLE=1] stall_probe.sh [label] [extra WINEDEBUG channels]
# NOSAMPLE=1 only traces: attaching a debugger ends the wait early.
set -uo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; . "$here/common.sh"; use_prefix clean
label="${1:-stall}"; extra="${2:-+winsock}"
out="$WORK/logs/stall-$label"; mkdir -p "$out"
probe() { WINEDEBUG=-all "$WINE" "$here/../probes/$1" 2>/dev/null; }
title() { probe windows_all.exe | grep -a -E 'TDocumentForm|Dialog\]' | sed -E 's/^pid [0-9a-f]+ //; s/ -?[0-9]+x-?[0-9]+ at .*//' | tr '\n' ' '; }
if pgrep -f 'AD26.X2.exe' >/dev/null; then
  echo "before: $(title)"
  probe close_altium.exe
  for _ in $(seq 1 30); do sleep 2; pgrep -f 'AD26.X2.exe' >/dev/null || break; done
  if pgrep -f 'AD26.X2.exe' >/dev/null; then echo "still running after 60 s (a prompt may be open): $(title)"; exit 1; fi
  echo "closed normally"
fi
"$WINESERVER" -k 2>/dev/null; sleep 2
start=$(date +%s)
( WINEDEBUG="+timestamp,+wininet,+winhttp,$extra,err+all,fixme-all" "$here/run.sh" clean "$label" 'C:\Program Files\Altium\AD26\X2.exe' >/dev/null 2>&1 & )
for _ in $(seq 1 30); do sleep 3; t="$(title)"; case "$t" in *"Connect to Workspace"*) break ;; esac; done
echo "t+$(( $(date +%s)-start )) s: $t"
if [ -z "${NOSAMPLE:-}" ]; then
sleep 8
pid=$(pgrep -f 'AD26.X2.exe' | tail -1)
echo "t+$(( $(date +%s)-start )) s: sampling pid $pid"
lsof -a -i -n -P -p "$pid" > "$out/lsof.txt" 2>&1
sample "$pid" 2 -file "$out/sample.txt" >/dev/null 2>&1
echo "t+$(( $(date +%s)-start )) s: winedbg"
( WINEDEBUG=-all "$WINE" winedbg --command 'bt all' > "$out/bt.txt" 2>&1 & ) ; 
for _ in $(seq 1 45); do sleep 2; pgrep -f 'winedbg' >/dev/null || break; done
echo "t+$(( $(date +%s)-start )) s: winedbg done ($(wc -l < "$out/bt.txt") lines)"
fi
for _ in $(seq 1 20); do sleep 5; t="$(title)"; case "$t" in *Professional*) break ;; esac; done
echo "t+$(( $(date +%s)-start )) s: $t"
echo "$out"
