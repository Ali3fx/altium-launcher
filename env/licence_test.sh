#!/bin/bash
# Stops Altium in a chosen way, optionally waits, starts it again and reports whether it
# came up licensed by itself. For finding out when the licence is not remembered.
#   licence_test.sh kill|close [seconds to wait before restarting] [label]
set -uo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; . "$here/common.sh"; use_prefix clean
how="${1:?kill or close}"; wait_s="${2:-0}"; label="${3:-lic-$how-$wait_s}"
probe() { WINEDEBUG=-all "$WINE" "$here/../probes/$1" 2>/dev/null; }
title() { probe windows_all.exe | grep -a -E 'TDocumentForm|Dialog\]' | sed -E 's/^pid [0-9a-f]+ //; s/ -?[0-9]+x-?[0-9]+ at .*//' | tr '\n' ' '; }
echo "before: $(title)"
if [ "$how" = close ]; then
  probe close_altium.exe
  for _ in $(seq 1 30); do sleep 2; pgrep -f 'AD26.X2.exe' >/dev/null || break; done
  if pgrep -f 'AD26.X2.exe' >/dev/null; then echo "still running after 60 s (a prompt may be open): $(title)"; exit 1; fi
  echo "closed normally"
  "$WINESERVER" -k 2>/dev/null   # leftover helper processes (WebView2)
else
  "$WINESERVER" -k 2>/dev/null; echo "killed"
fi
sleep 2; [ "$wait_s" -gt 0 ] && { echo "waiting $wait_s s"; sleep "$wait_s"; }
( "$here/run.sh" clean "$label" 'C:\Program Files\Altium\AD26\X2.exe' >/dev/null 2>&1 & )
for i in $(seq 1 12); do sleep 10; t="$(title)"; case "$t" in *"No License"*|*Professional*|*"Connect to Workspace"*) [ "$i" -ge 5 ] && break ;; esac; done
echo "after $((i*10)) s: $t"
case "$t" in *Professional*) echo "RESULT: licensed by itself" ;; *) echo "RESULT: NOT licensed" ;; esac
