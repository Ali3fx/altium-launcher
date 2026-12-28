#!/bin/bash
# After an update of Altium Launcher with newer settings, the set-up window must apply them by
# itself, once, without touching the user's display scaling, and never while Altium is open.
# The window runs against a stand-in engine, so no Wine environment is involved.
#   settings_update_test.sh [<AltiumLauncher program>]
# Prints ok or FAIL for each case, and "SETTINGS OK" (exit 0) when all pass. Opens the window briefly.
set -uo pipefail
program="${1:-/Users/Shared/altium-launcher-build/app/Altium Launcher.app/Contents/MacOS/AltiumLauncher}"
[ -x "$program" ] || { echo "no set-up program: $program" >&2; exit 2; }
T="$(mktemp -d)"; pids=; trap '[ -n "$pids" ] && { kill $pids; wait $pids; } 2>/dev/null; /bin/rm -rf "$T"' EXIT
/bin/cp "$program" "$T/AltiumLauncher"   # outside an app: no preferences, no update check
start() {   # start <case> <prefix state> <running> <exit status of "prefix">
  local d="$T/$1"; /bin/mkdir -p "$d"; echo "$2" > "$d/state"; echo "$3" > "$d/running"; : > "$d/calls"
  /bin/cat > "$d/engine.sh" <<ENGINE
case "\$1" in
  status) printf 'rosetta=yes\nprefix=%s\naltium=/x/X2.exe\nrunning=%s\nscale=1\naltium_app_state=current\n' "\$(cat "$d/state")" "\$(cat "$d/running")" ;;
  *) echo "\$*" >> "$d/calls"; [ $4 = 0 ] && echo ready > "$d/state"; exit $4 ;;
esac
ENGINE
  ALTIUM_SETUP_ENGINE="$d/engine.sh" "$T/AltiumLauncher" --show settings >/dev/null 2>&1 & pids="$pids $!"
}
start outdated unconfigured no 0; start open unconfigured yes 0; start new missing no 0
start current ready no 0; start failing unconfigured no 1
/bin/sleep 9
failed=0
expect() { if [ "$(cat "$T/$2/calls")" = "$3" ]; then echo "ok    $1"; else echo "FAIL  $1: $(tr '\n' ';' < "$T/$2/calls")"; failed=1; fi; }
expect "newer settings are applied by themselves, once, scaling untouched" outdated "prefix"
expect "not while Altium is open"                       open ""
expect "a new environment still waits for the user"     new ""
expect "nothing to do when the settings are current"    current ""
expect "a failure is not repeated by itself"            failing "prefix"
echo no > "$T/open/running"; /bin/sleep 6
expect "applied once Altium has quit"                   open "prefix"
[ "$failed" = 0 ] && echo "SETTINGS OK"
exit "$failed"
