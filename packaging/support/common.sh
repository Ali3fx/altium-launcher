# Shared by the launcher and the set-up engine inside Lumen.app.
# Expects RES = <app>/Contents/Resources. Everything the app changes lives in DATA.
WINEROOT="${ALTIUM_WINE_ROOT:-$RES/wine}"
WINE="$WINEROOT/bin/wine"; WINESERVER="$WINEROOT/bin/wineserver"
LOADER="$WINEROOT/lib/wine/x86_64-unix/wine"       # Wine's loader; ntdll.so is beside it
DATA="${ALTIUM_ON_MAC_HOME:-$HOME/Library/Application Support/Lumen}"
export WINEPREFIX="$DATA/prefix"                   # the Windows environment (may be a link)
LOGDIR="${LUMEN_LOGS:-$HOME/Library/Logs/Lumen}"
MARKER="$WINEPREFIX/.altium-on-mac"                # written once our settings are applied
CONFIG_VERSION=1
# The separate "Altium Designer" app Lumen makes (engine.sh app): its own name and icon in
# the Dock, while Wine and the data stay Lumen's. LUMEN_APPS_DIR overrides the folder.
ALTIUM_APP_ID="local.lumen.altium"
altium_app_dir() {
  if [ -n "${LUMEN_APPS_DIR:-}" ]; then echo "$LUMEN_APPS_DIR"
  elif [ -w /Applications ]; then echo /Applications
  else echo "$HOME/Applications"; fi
}
ALTIUM_APP="$(altium_app_dir)/Altium Designer.app"
# Checksum of Lumen's loader; the app records it, because signing changes the app's copy.
loader_sum() { /usr/bin/cksum < "$LOADER" 2>/dev/null | /usr/bin/awk '{print $1 "-" $2}'; }
# Is the app at $1 made from this Lumen's Wine?
altium_app_matches() { [ "$(/bin/cat "$1/Contents/Resources/lumen-loader" 2>/dev/null)" = "$(loader_sum)" ]; }
# How a running Altium shows up in the process list (Wine sets the Windows path as title).
RUNNING='^[A-Za-z]:\\.*\\X2\.exe'

has_rosetta() { /usr/bin/arch -x86_64 /usr/bin/true 2>/dev/null; }
altium_running() { /usr/bin/pgrep -i -f "$RUNNING" >/dev/null; }
prefix_state() {   # missing | unconfigured | ready
  if [ ! -f "$WINEPREFIX/system.reg" ]; then echo missing
  elif [ "$(/bin/cat "$MARKER" 2>/dev/null)" != "config=$CONFIG_VERSION" ]; then echo unconfigured
  else echo ready; fi
}
# Unix path of the installed X2.exe (the newest version folder if there are several).
find_x2() {
  /usr/bin/find "$WINEPREFIX/drive_c/Program Files/Altium/" -maxdepth 2 -iname X2.exe 2>/dev/null |
    /usr/bin/sort | /usr/bin/tail -1
}
# Windows path for a file inside the environment's C: drive.
win_path() { local p="${1#"$WINEPREFIX/drive_c/"}"; p="${p//\/\//\/}"; printf 'C:\\%s' "${p//\//\\}"; }
