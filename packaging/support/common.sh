# Shared by the launcher and the set-up engine inside "Altium Designer.app".
# Expects RES = <app>/Contents/Resources. Everything the app changes lives in DATA.
WINEROOT="${ALTIUM_WINE_ROOT:-$RES/wine}"
WINE="$WINEROOT/bin/wine"; WINESERVER="$WINEROOT/bin/wineserver"
LOADER="$WINEROOT/lib/wine/x86_64-unix/wine"       # Wine's loader; ntdll.so is beside it
DATA="${ALTIUM_ON_MAC_HOME:-$HOME/Library/Application Support/Altium on Mac}"
export WINEPREFIX="$DATA/prefix"                   # the Windows environment (may be a link)
LOGDIR="$HOME/Library/Logs/Altium on Mac"
MARKER="$WINEPREFIX/.altium-on-mac"                # written once our settings are applied
CONFIG_VERSION=1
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
