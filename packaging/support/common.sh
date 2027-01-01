# shellcheck shell=bash
# Shared by the launcher and the set-up engine inside Altium Launcher.app.
# Expects RES = <app>/Contents/Resources. Everything the app changes lives in DATA.
WINEROOT="${ALTIUM_WINE_ROOT:-$RES/wine}"
WINE="$WINEROOT/bin/wine"; WINESERVER="$WINEROOT/bin/wineserver"
export MVK_CONFIG_LOG_LEVEL="${MVK_CONFIG_LOG_LEVEL:-1}"   # MoltenVK: errors only, not 300 lines per start
LOADER="$WINEROOT/lib/wine/x86_64-unix/wine"       # Wine's loader; ntdll.so is beside it
DATA="${ALTIUM_LAUNCHER_HOME:-$HOME/Library/Application Support/Altium Launcher}"
export WINEPREFIX="$DATA/prefix"                   # the Windows environment (may be a link)
LOGDIR="${ALTIUM_LAUNCHER_LOGS:-$HOME/Library/Logs/Altium Launcher}"
# Development builds before 1.0 were called Lumen: carry their data and logs over once,
# while nothing of Wine's is running from them.
if [ -z "${ALTIUM_LAUNCHER_HOME:-}" ] && [ ! -e "$DATA" ] && [ -d "$HOME/Library/Application Support/Lumen" ] &&
   ! /usr/bin/pgrep -x wineserver >/dev/null; then
  /bin/mv "$HOME/Library/Application Support/Lumen" "$DATA" 2>/dev/null || true
fi
if [ -z "${ALTIUM_LAUNCHER_LOGS:-}" ] && [ ! -e "$LOGDIR" ] && [ -d "$HOME/Library/Logs/Lumen" ]; then
  /bin/mv "$HOME/Library/Logs/Lumen" "$LOGDIR" 2>/dev/null || true
fi
MARKER="$WINEPREFIX/.altium-on-mac"                # written once our settings are applied
CONFIG_VERSION=4                                   # 4: Microsoft Sans Serif, else Arial, for Segoe UI
# The separate "Altium Designer" app Altium Launcher makes (engine.sh app): its own name and icon in
# the Dock, while Wine and the data stay Altium Launcher's. ALTIUM_LAUNCHER_APPS_DIR overrides the folder.
ALTIUM_APP_ID="io.github.ali3fx.altium-launcher.altium"
ALTIUM_APP_ID_OLD="local.lumen.altium"
altium_app_dir() {
  if [ -n "${ALTIUM_LAUNCHER_APPS_DIR:-}" ]; then echo "$ALTIUM_LAUNCHER_APPS_DIR"
  elif [ -w /Applications ]; then echo /Applications
  else echo "$HOME/Applications"; fi
}
ALTIUM_APP="$(altium_app_dir)/Altium Designer.app"
# Checksum of Altium Launcher's loader; the app records it, because signing changes the app's copy.
# The number after it is the layout of the Altium Designer app: raising it remakes older ones
# (2: document types, so Altium's files open from the Finder; 3: Wine's loader with the
# signature it got when Altium Launcher was built).
ALTIUM_APP_FORMAT=3
loader_sum() { /usr/bin/cksum < "$LOADER" 2>/dev/null | /usr/bin/awk -v f="$ALTIUM_APP_FORMAT" '{print $1 "-" $2 "-" f}'; }
# Is the app at $1 made from this Altium Launcher's Wine?
altium_app_matches() { [ "$(/bin/cat "$1/Contents/Resources/launcher-loader" 2>/dev/null)" = "$(loader_sum)" ]; }
# How a running Altium shows up in the process list (Wine sets the Windows path as title).
RUNNING='^[A-Za-z]:\\.*\\X2\.exe'
# How Altium's installer shows up there, whoever started it: the set-up window, or Altium's
# own update. (ALTIUM_LAUNCHER_INSTALLER_PATTERN stands in for it in tests.)
INSTALLER='(AltiumDesignerSetup|AltiumInstaller|Authorizer)[^\\/]*\.exe'
[ -z "${ALTIUM_LAUNCHER_INSTALLER_PATTERN:-}" ] || INSTALLER="$ALTIUM_LAUNCHER_INSTALLER_PATTERN"

has_rosetta() { /usr/bin/arch -x86_64 /usr/bin/true 2>/dev/null; }
altium_running() { /usr/bin/pgrep -i -f "$RUNNING" >/dev/null; }
prefix_state() {   # missing | unconfigured | ready
  # Wine's server writes system.reg even when creating the environment failed right after;
  # without Windows' own files it is still missing, and is created again.
  if [ ! -f "$WINEPREFIX/system.reg" ] || [ ! -f "$WINEPREFIX/drive_c/windows/system32/kernel32.dll" ]; then echo missing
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
