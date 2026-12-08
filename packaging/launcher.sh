#!/bin/bash
# Main program of "Altium Designer.app". The app is self-contained: Wine (our patched
# build, with DXMT) is in Contents/Resources/wine; Altium itself and everything that
# changes live in ~/Library/Application Support/Altium on Mac.
#
# If something is missing (Rosetta, the Windows environment, Altium) this becomes the
# set-up window (Contents/MacOS/AltiumSetup). Holding Option while the app opens, or
# passing --setup, shows that window even when everything is in place.
#
# Otherwise it ends by exec'ing the copy of Wine's loader that sits next to it
# (Contents/MacOS/wine). So the process macOS launched for the app *is* Altium, and its
# program file is the app's own: one Dock icon with the app's name, and opening the app
# again just brings Altium to the front. This relies on Wine patch 16 (Altium runs in
# the first process, not via start.exe). The loader is told through its argv[0] where
# the real Wine is, which is where it loads everything from.
#
# For troubleshooting (files in the data folder, each applies to the next start):
#   winedebug    one line of extra Wine debug channels, e.g. +timestamp,+macdrv
#   launch.env   lines NAME=value added to Altium's environment
# and from a terminal: ALTIUM_ON_MAC_HOME (data folder), ALTIUM_WINEDEBUG (channels).
HERE="$(cd "$(dirname "$0")" && pwd)"; RES="$(cd "$HERE/../Resources" && pwd)"
. "$RES/support/common.sh"

fail() {
  /usr/bin/osascript -e 'on run argv' -e 'display alert "Altium Designer cannot start" message (item 1 of argv) as critical' -e 'end run' "$1" >/dev/null 2>&1
  exit 1
}
setup() { [ -x "$HERE/AltiumSetup" ] && exec "$HERE/AltiumSetup"; fail "$1"; }

[ "${1:-}" = "--setup" ] && setup "The set-up program is missing from the app."
# Already running (started by the installer or from a terminal, say)? Then don't start
# a second copy. (Anchored at the start: a plain search for the name also finds
# unrelated processes that merely mention it on their command line.)
if altium_running; then exit 0; fi
[ -x "$HERE/AltiumSetup" ] && "$HERE/AltiumSetup" --option-key-down && setup ""

[ -x "$WINE" ] || fail "Wine is missing from the app: $WINE"
# Windows programs cannot use paths longer than 260 characters, and Wine's own files
# are deep inside this app.
[ "${#WINEROOT}" -le 180 ] || fail "This app is in a folder whose path is too long for Windows programs. Move it to the Applications folder."
has_rosetta || setup "Rosetta is not installed. Install it with: softwareupdate --install-rosetta"
[ "$(prefix_state)" = ready ] || setup "The Windows environment has not been set up: $WINEPREFIX"
X2="$(find_x2)"
[ -n "$X2" ] || setup "Altium Designer is not installed in $WINEPREFIX"
EXE_DIR="$(dirname "$X2")"; EXE_WIN="$(win_path "$X2")"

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

# When Altium has exited, stop what it leaves behind in the environment (browser helper
# processes, Wine services) so the next start is clean. $$ is this process, which
# becomes Altium below.
# It runs in its own session: macOS ends what is left of an app's process group when
# the app exits, which would stop this helper before it has done its work.
WATCH='while /bin/kill -0 "$1" 2>/dev/null; do /bin/sleep 3; done; /bin/sleep 3
/usr/bin/pgrep -i -f "$3" >/dev/null || "$2" -k'
/usr/bin/perl -e 'use POSIX; exit 0 if fork; setsid(); exec @ARGV' /bin/sh -c "$WATCH" watcher $$ "$WINESERVER" "$RUNNING" >/dev/null 2>&1

# SpaceMouse: a helper passes motion from 3Dconnexion's Mac driver to the TDxInput
# stand-in registered in the environment. It stops when Altium exits.
if [ -x "$HERE/spacemouse-bridge" ] && [ -d /Library/Frameworks/3DconnexionClient.framework ] &&
   [ -f "$WINEPREFIX/drive_c/windows/system32/wine-tdxinput.dll" ]; then
  SM="$WINEPREFIX/drive_c/ProgramData/WineSpaceMouse"; /bin/mkdir -p "$SM"
  /usr/bin/perl -e 'use POSIX; exit 0 if fork; setsid(); exec @ARGV' \
    "$HERE/spacemouse-bridge" $$ "$SM/state.bin" --log "$LOGDIR/spacemouse.log" >/dev/null 2>&1
fi

cd "$EXE_DIR" || fail "Cannot open $EXE_DIR"
[ -x "$HERE/wine" ] && [ -x "$LOADER" ] && exec -a "$LOADER" "$HERE/wine" "$EXE_WIN" >>"$LOG" 2>&1
exec "$WINE" "$EXE_WIN" >>"$LOG" 2>&1
