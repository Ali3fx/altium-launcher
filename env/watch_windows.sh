#!/bin/bash
# Waits until a window matching a pattern appears or disappears, then prints
# the open windows. Used to follow an installer without watching the screen.
#   watch_windows.sh <prefix> <stop-when-this-appears-regex> <stop-when-this-is-gone-regex> [minutes]
set -uo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; . "$here/common.sh"
use_prefix "${1:?prefix}"; appear="${2:?regex}"; gone="${3:?regex}"; minutes="${4:-60}"
probe="$here/../probes/windows_probe.exe"
reason="timed out after $minutes min"
for ((i = 0; i < minutes * 2; i++)); do
  windows="$(WINEDEBUG=-all "$WINE" "$probe" 2>/dev/null)"
  if ! grep -a -q -E "$gone" <<<"$windows"; then reason="window gone: $gone"; break; fi
  if grep -a -q -i -E "$appear" <<<"$windows"; then reason="window appeared: $appear"; break; fi
  sleep 30
done
printf 'Stopped (%s) after %d min\n%s\n' "$reason" $((i / 2)) "$windows"
