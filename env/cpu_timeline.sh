#!/bin/bash
# Prints, once a second, how busy Altium is: CPU of the Altium process (100% = one core)
# and of the Wine server, as macOS's `top` measures it. No tracing, no pausing - safe to
# run against a live session.
#   cpu_timeline.sh [seconds] [windows path of a document to open after 5 s]
set -uo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; . "$here/common.sh"; use_prefix clean
secs="${1:-30}"; doc="${2:-}"
pid=$(pgrep -f '^C:.Program Files.Altium.AD26.X2.exe' | head -1); [ -n "$pid" ] || { echo "Altium is not running"; exit 1; }
srv=$(pgrep -f 'bin/wineserver' | head -1)
if [ -n "$doc" ]; then
  cp "$here"/../probes/open_in_altium.exe "$WINEPREFIX/drive_c/probes/" 2>/dev/null
  ( sleep 5; WINEDEBUG=-all "$WINE" 'C:\probes\open_in_altium.exe' "$doc" >/dev/null 2>&1 ) &
fi
top -l $((secs + 1)) -s 1 -pid "$pid" -pid "$srv" -stats pid,cpu,threads 2>/dev/null |
  awk -v p="$pid" -v s="$srv" -v doc="$doc" '
    $1==p {a=$2; th=$3} $1==s {w=$2}
    /^Processes:/ { if (n>0) printf "t+%2ds  altium %6s%%  (%s threads)  wineserver %5s%%%s\n", n, a, th, w, (doc!="" && n==5 ? "   <- document open requested" : ""); n++ }
    END { printf "t+%2ds  altium %6s%%  (%s threads)  wineserver %5s%%\n", n, a, th, w }' | tail -n +2
