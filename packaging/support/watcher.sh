#!/bin/bash
# Runs beside Altium Designer, started by launcher.sh in its own session:
#   watcher.sh <pid> <wineserver> <running-pattern> <log>
# When Altium (process <pid>) has exited:
#  - if Altium's installer is running (Altium's own update starts it and quits), leave
#    the environment alone until the installer has closed, apply what the set-up window
#    applies after an installation, and carry on beside the Altium the installer started,
#    if it started one;
#  - unless another Altium is running by then, stop what is left in the environment
#    (browser helper processes, Wine services), so the next start is clean;
#  - if Wine's debugger logged a crash of Altium itself, show a Mac alert that offers the
#    log (the environment has Wine's crash dialog turned off, see engine.sh).
pid="$1"; wineserver="$2"; running="$3"; log="$4"

while /bin/kill -0 "$pid" 2>/dev/null; do /bin/sleep 3; done
/bin/sleep 3

# Wine's debugger writes "Unhandled exception: …" and later the crashed process's module
# list, where Altium's main program shows up as module "x2". Crashes of helper processes
# (the bundled browser's, say) are left alone: Altium carries on without them.
crashed() {
  [ -f "$log" ] && /usr/bin/awk '
    /^Unhandled exception:/ { inblock = 1; x2 = 0; next }
    inblock && /^Modules:/ { mods = 1; next }
    inblock && mods && tolower($NF) == "x2" { x2 = 1 }
    inblock && mods && /^Threads:/ { mods = 0; if (x2) found = 1; inblock = 0 }
    END { if (inblock && x2) found = 1; exit !found }' "$log"
}

engine="$(dirname "$0")/engine.sh"
if /bin/bash "$engine" installing 2>/dev/null; then
  /bin/bash "$engine" installed >/dev/null 2>&1
  next="$(/usr/bin/pgrep -i -f "$running" | /usr/bin/head -1)"
  [ -z "$next" ] || exec /bin/bash "$0" "$next" "$wineserver" "$running" "$log"
fi

/usr/bin/pgrep -i -f "$running" >/dev/null || "$wineserver" -k

if crashed; then
  answer="$(/usr/bin/osascript -e 'display alert "Altium Designer quit unexpectedly." message "Wine wrote what happened to the log of this start. Include it when you report the problem." buttons {"Show Log", "OK"} default button "OK" as critical' 2>/dev/null)"
  case "$answer" in *"Show Log"*) /usr/bin/open -R "$log" ;; esac
fi
