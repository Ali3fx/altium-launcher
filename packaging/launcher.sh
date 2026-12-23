#!/bin/bash
# Starts Altium Designer. Run by the "Altium Designer" app that Altium Launcher makes in Applications
# (engine.sh app), which sets ALTIUM_APP_BUNDLE to itself. Altium Launcher.app itself opens its
# window (AltiumLauncher) instead. Wine (our patched build, with DXMT) is in Altium Launcher's
# Contents/Resources/wine; Altium and everything that changes live in
# ~/Library/Application Support/Altium Launcher.
#
# If something is missing (Rosetta, the Windows environment, Altium) it opens Altium Launcher.
# Holding Option while Altium Designer opens does the same.
#
# Otherwise it ends by exec'ing the copy of Wine's loader inside the Altium Designer app
# (Contents/MacOS/wine). So the process macOS launched for that app *is* Altium, and its
# program file is the app's own: one Dock icon with Altium's name and icon, and opening
# the app again just brings Altium to the front. This relies on Wine patch 16 (Altium runs
# in the first process, not via start.exe). The loader is told through its argv[0] where
# the real Wine is, which is where it loads everything from. Without ALTIUM_APP_BUNDLE
# (from a terminal) it uses the copy inside Altium Launcher, and Altium shows up as Altium Launcher.
#
# For troubleshooting (files in the data folder, each applies to the next start):
#   winedebug    one line of extra Wine debug channels, e.g. +timestamp,+macdrv
#   launch.env   lines NAME=value added to Altium's environment
# and from a terminal: ALTIUM_LAUNCHER_HOME (data folder), ALTIUM_WINEDEBUG (channels).
# This script is Contents/Resources/support/launcher.sh; HERE is the app's MacOS folder.
RES="$(cd "$(dirname "$0")/.." && pwd)"; HERE="$(cd "$RES/../MacOS" && pwd)"
. "$RES/support/common.sh"

fail() {
  /usr/bin/osascript -e 'on run argv' -e 'display alert "Altium Designer cannot start" message (item 1 of argv) as critical' -e 'end run' "$1" >/dev/null 2>&1
  exit 1
}
LAUNCHER_APP="$(cd "$HERE/../.." && pwd)"
# Opens Altium Launcher's window (it shows what is missing) and ends this start.
setup() { /usr/bin/open "$LAUNCHER_APP" 2>/dev/null && exit 0; fail "$1"; }

[ "${1:-}" = "--setup" ] && setup "Altium Launcher could not be opened."
# Already running (started by the installer or from a terminal, say)? Then don't start
# a second copy. (Anchored at the start: a plain search for the name also finds
# unrelated processes that merely mention it on their command line.)
if altium_running; then exit 0; fi
[ -x "$HERE/AltiumLauncher" ] && "$HERE/AltiumLauncher" --option-key-down && setup ""

[ -x "$WINE" ] || fail "Wine is missing from the app: $WINE"
# Windows programs cannot use paths longer than 260 characters, and Wine's own files
# are deep inside this app.
[ "${#WINEROOT}" -le 180 ] || fail "This app is in a folder whose path is too long for Windows programs. Move it to the Applications folder."
has_rosetta || setup "Rosetta is not installed. Install it with: softwareupdate --install-rosetta"
# Settings that came with an update of Altium Launcher are applied here, without asking:
# they take a few seconds, once.
[ "$(prefix_state)" = unconfigured ] && /bin/bash "$RES/support/engine.sh" prefix >/dev/null 2>&1
[ "$(prefix_state)" = ready ] || setup "The Windows environment has not been set up: $WINEPREFIX"
X2="$(find_x2)"
[ -n "$X2" ] || setup "Altium Designer is not installed in $WINEPREFIX"
EXE_DIR="$(dirname "$X2")"; EXE_WIN="$(win_path "$X2")"

# The Altium Designer app carries a copy of Wine's loader; after Altium Launcher was updated it is
# remade so the copy matches Altium Launcher's Wine.
APP_WINE=""
if [ -n "${ALTIUM_APP_BUNDLE:-}" ] && [ -d "$ALTIUM_APP_BUNDLE" ]; then
  if ! altium_app_matches "$ALTIUM_APP_BUNDLE"; then
    [ "$ALTIUM_APP_BUNDLE" = "$ALTIUM_APP" ] && /bin/bash "$RES/support/engine.sh" app >/dev/null 2>&1
  fi
  altium_app_matches "$ALTIUM_APP_BUNDLE" && APP_WINE="$ALTIUM_APP_BUNDLE/Contents/MacOS/wine"
fi

# One log per start, the newest ten kept.
/bin/mkdir -p "$LOGDIR"
LOG="$LOGDIR/altium-$(/bin/date +%Y%m%d-%H%M%S).log"
/bin/ls -t "$LOGDIR"/altium-*.log 2>/dev/null | /usr/bin/tail -n +10 | while read -r old; do /bin/rm -f "$old"; done

export PATH="$WINEROOT/bin:/usr/bin:/bin:/usr/sbin:/sbin"
export WINEDEBUG="${ALTIUM_WINEDEBUG:-fixme-all,err+all}"
# Tracing on request, without a terminal. Traced runs are slower and the logs large;
# delete the file to go back to normal.
[ -s "$DATA/winedebug" ] && WINEDEBUG="$WINEDEBUG,$(/usr/bin/head -1 "$DATA/winedebug")"
if [ -s "$DATA/launch.env" ]; then
  while IFS='=' read -r name value; do
    case "$name" in ''|\#*|*[!A-Za-z0-9_]*) continue ;; esac
    export "$name=$value"
  done < "$DATA/launch.env"
fi
export WINEDLLOVERRIDES="mshtml=d"             # no Gecko download prompt
# One line per window activation and top-level show/hide (patch 32), so a problem that
# depends on which window was active can be read from the log afterwards. Cheap.
export WINE_LOG_ACTIVATION="${WINE_LOG_ACTIVATION:-1}"
export WINEPRELOADERAPPNAME="Altium Designer"  # name in the Mac menu bar
# Altium's files opened from the Finder (the Altium Designer app declares their types) go to
# "wine start /unix <file>", like a double click in Explorer (patch 40).
export WINE_MAC_OPEN_WITH="$WINE"
# Command-Q, Quit in the menu and in the Dock close Altium's main window, as its close button
# does: Altium asks about unsaved changes and shuts down normally, returning its licence lease
# (patch 41). Without it, quitting ends Altium like the end of a Windows session.
export WINE_MAC_QUIT_CLOSES_WINDOWS=1
# Altium puts its main window on screen about five seconds before it has finished building
# it (white, then black in parts, then filling in). The window is covered in the plain
# window colour with a progress spinner until it has a picture, 12 s at most (patch 45).
# WINE_MAC_STARTUP_CURTAIN_MS=0 in launch.env turns this off.
export WINE_MAC_STARTUP_CURTAIN_MS="${WINE_MAC_STARTUP_CURTAIN_MS:-12000}"

# When Altium has exited, stop what it leaves behind in the environment (browser helper
# processes, Wine services) so the next start is clean, and say so if it crashed
# (support/watcher.sh). $$ is this process, which becomes Altium below.
# It runs in its own session: macOS ends what is left of an app's process group when
# the app exits, which would stop this helper before it has done its work.
/usr/bin/perl -e 'use POSIX; exit 0 if fork; setsid(); exec @ARGV' \
  /bin/bash "$RES/support/watcher.sh" $$ "$WINESERVER" "$RUNNING" "$LOG" >/dev/null 2>&1

# SpaceMouse: a helper passes motion from 3Dconnexion's Mac driver to the TDxInput
# stand-in registered in the environment. It stops when Altium exits.
if [ -x "$HERE/spacemouse-bridge" ] && [ -d /Library/Frameworks/3DconnexionClient.framework ] &&
   [ -f "$WINEPREFIX/drive_c/windows/system32/wine-tdxinput.dll" ]; then
  SM="$WINEPREFIX/drive_c/ProgramData/WineSpaceMouse"; /bin/mkdir -p "$SM"
  /usr/bin/perl -e 'use POSIX; exit 0 if fork; setsid(); exec @ARGV' \
    "$HERE/spacemouse-bridge" $$ "$SM/state.bin" --log "$LOGDIR/spacemouse.log" >/dev/null 2>&1
fi

cd "$EXE_DIR" || fail "Cannot open $EXE_DIR"
[ -n "$APP_WINE" ] && exec -a "$LOADER" "$APP_WINE" "$EXE_WIN" >>"$LOG" 2>&1
[ -x "$HERE/wine" ] && [ -x "$LOADER" ] && exec -a "$LOADER" "$HERE/wine" "$EXE_WIN" >>"$LOG" 2>&1
exec "$WINE" "$EXE_WIN" >>"$LOG" 2>&1
