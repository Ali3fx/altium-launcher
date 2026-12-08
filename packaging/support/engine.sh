#!/bin/bash
# The set-up steps behind "Altium Designer.app". The set-up window runs these; they
# work from a terminal too:
#   engine.sh status                      what is in place (name=value lines)
#   engine.sh rosetta                     install Apple's Rosetta (accepts its licence)
#   engine.sh prefix [--scale 1|2]        create the Windows environment / re-apply settings
#   engine.sh display 1|2                 standard or Retina drawing
#   engine.sh install <setup.exe>         run Altium's installer and wait for it
#   engine.sh run <program.exe> [args]    run any other Windows program in the environment
#   engine.sh spacemouse on|off           3Dconnexion SpaceMouse support inside Altium
#   engine.sh adopt <folder>              use an existing Wine prefix that already has Altium
#   engine.sh stop                        end every Windows process of the environment
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; RES="$(cd "$HERE/.." && pwd)"
. "$HERE/common.sh"
export PATH="$WINEROOT/bin:/usr/bin:/bin:/usr/sbin:/sbin"
export WINEDLLOVERRIDES="mshtml=d"                 # no prompt to download Wine's browser engine
export WINEDEBUG="${ALTIUM_WINEDEBUG:--all}"
die() { echo "error: $*" >&2; exit 1; }
need_wine() {
  [ -x "$WINE" ] || die "Wine is missing from the app: $WINE"
  has_rosetta || die "Rosetta is not installed"
}

main_screen_scale() {   # 2 on a Retina main screen, else 1
  local s
  s="$(/usr/bin/osascript -l JavaScript -e 'ObjC.import("AppKit"); $.NSScreen.mainScreen.backingScaleFactor' 2>/dev/null)"
  case "$s" in 2*|3*) echo 2 ;; *) echo 1 ;; esac
}

# Imports registry text ($1) into the environment.
reg_import() {
  local tmp="$WINEPREFIX/drive_c/windows/temp"; /bin/mkdir -p "$tmp"
  printf '%s\n' "$1" > "$tmp/altium-on-mac.reg"
  "$WINE" regedit /S 'C:\windows\temp\altium-on-mac.reg'; local rc=$?
  /bin/rm -f "$tmp/altium-on-mac.reg"; return $rc
}

display_settings() {   # scale 1|2
  local retina=n dpi=00000060
  [ "$1" = 2 ] && { retina=y; dpi=000000c0; }
  reg_import "REGEDIT4

[HKEY_CURRENT_USER\\Software\\Wine\\Mac Driver]
\"RetinaMode\"=\"$retina\"

[HKEY_CURRENT_USER\\Control Panel\\Desktop]
\"LogPixels\"=dword:$dpi
"
}

# Everything Altium needs that a plain Wine environment does not have. Safe to repeat.
apply_settings() {
  reg_import 'REGEDIT4

[HKEY_CURRENT_USER\Software\Wine]
"Version"="win10"

[HKEY_CURRENT_USER\Software\Microsoft\Avalon.Graphics]
"DisableHWAcceleration"=dword:00000001

[HKEY_CURRENT_USER\Software\Wine\Direct3D]
"renderer"="gl"
' || return 1
  # DXMT (Direct3D 11 on Metal): Wine only finds winemetal.dll inside the environment.
  /bin/cp "$WINEROOT/lib/wine/x86_64-windows/winemetal.dll" "$WINEPREFIX/drive_c/windows/system32/" || return 1
  /bin/cp "$WINEROOT/lib/wine/i386-windows/winemetal.dll" "$WINEPREFIX/drive_c/windows/syswow64/" || return 1
}

# Altium's own settings that it needs under Wine, for each installed version (each has
# its own {GUID}). Safe to repeat; does nothing before Altium is installed.
#   System.UseWebView2 = off: Altium then shows its web pages (Home page, HTML reports)
#   with its bundled Chromium (CefSharp) instead of Microsoft Edge WebView2. WebView2
#   composes its pages with DirectComposition, which Wine does not have, so they stayed
#   blank; the bundled Chromium draws with GDI, which Wine passes on (patch 30).
altium_settings() {
  local dir guid text="REGEDIT4
" found=0
  for dir in "$WINEPREFIX"/drive_c/ProgramData/Altium/Altium\ Designer\ \{*\}; do
    [ -d "$dir" ] || continue
    guid="${dir##*Designer }"
    text="$text
[HKEY_CURRENT_USER\\Software\\Altium\\Altium Designer $guid\\DesignExplorer\\Preferences\\InternalOptions\\System.UseWebView2]
\"TypeName\"=\"bool\"
\"Value\"=dword:00000000
"
    found=1
  done
  [ "$found" = 1 ] || return 0
  reg_import "$text"
}

do_prefix() {
  local scale=""
  [ "${1:-}" = "--scale" ] && scale="${2:-}"
  need_wine
  /bin/mkdir -p "$DATA" "$LOGDIR"
  local state; state="$(prefix_state)"
  if [ "$state" = missing ]; then
    echo "Creating the Windows environment. This takes a minute or two."
    WINEPRELOADERAPPNAME="Altium Setup" "$WINE" wineboot --init >>"$LOGDIR/setup.log" 2>&1 ||
      die "Wine could not create the environment (see $LOGDIR/setup.log)"
    "$WINESERVER" -w
    [ -f "$WINEPREFIX/system.reg" ] || die "The environment was not created (see $LOGDIR/setup.log)"
  fi
  echo "Applying the settings Altium needs."
  apply_settings || die "Could not apply the settings"
  altium_settings || die "Could not apply Altium's own settings"
  # Display scaling is chosen once; later runs keep it unless a scale is given.
  if [ -n "$scale" ] || [ "$state" = missing ]; then
    display_settings "${scale:-$(main_screen_scale)}" || die "Could not set the display scaling"
  fi
  "$WINESERVER" -w
  echo "config=$CONFIG_VERSION" > "$MARKER"
  echo "The Windows environment is ready."
}

# Waits while any installer process is alive (the set-up program unpacks and starts
# a second one, so waiting for the first is not enough).
wait_for_installer() {
  /bin/sleep 5
  # $$ is left out: this script's own command line contains the installer's name.
  while /usr/bin/pgrep -i -f '(AltiumDesignerSetup|AltiumInstaller|Authorizer)[^\\/]*\.exe' | /usr/bin/grep -v -x "$$" | /usr/bin/grep -q .; do
    /bin/sleep 2
  done
}

do_install() {
  local exe="${1:-}"
  [ -f "$exe" ] || die "Installer not found: $exe"
  need_wine
  [ "$(prefix_state)" = ready ] || do_prefix
  altium_running && die "Altium Designer is running; quit it first"
  /bin/mkdir -p "$LOGDIR"
  local log="$LOGDIR/installer-$(/bin/date +%Y%m%d-%H%M%S).log"
  echo "Altium's installer is opening. Sign in and finish it in its own window."
  ( cd "$(dirname "$exe")" && WINEPRELOADERAPPNAME="Altium Installer" WINEDEBUG="fixme-all,err+all" \
      "$WINE" "$exe" >>"$log" 2>&1 )
  wait_for_installer
  local x2; x2="$(find_x2)"
  [ -n "$x2" ] || die "The installer closed, but Altium Designer was not installed (log: $log)"
  altium_settings || echo "warning: could not apply Altium's own settings; use Re-apply Settings"
  echo "Altium Designer is installed: $(win_path "$x2")"
}

SM_DLL='C:\\windows\\system32\\wine-tdxinput.dll'
SM_CLASSES="82C5AB54-C92C-4D52-AAC5-27E25E22604C:Device 85004B00-1AA7-4777-B1CE-8427301B942D:Sensor
25BBE090-583A-4903-A61B-D0EC629AC4EC:Keyboard 1A960ECE-0E57-4A68-B694-8373114F1FF4:TDxInfo"
do_spacemouse() {
  need_wine
  [ "$(prefix_state)" = ready ] || die "Set up the Windows environment first"
  local text="REGEDIT4
" c id name
  for c in $SM_CLASSES; do
    id="{${c%%:*}}"; name="${c##*:}"
    if [ "$1" = on ]; then
      text="$text
[HKEY_LOCAL_MACHINE\\Software\\Classes\\CLSID\\$id]
@=\"TDxInput $name (Wine SpaceMouse bridge)\"

[HKEY_LOCAL_MACHINE\\Software\\Classes\\CLSID\\$id\\InprocServer32]
@=\"$SM_DLL\"
\"ThreadingModel\"=\"Apartment\"

[HKEY_LOCAL_MACHINE\\Software\\Classes\\CLSID\\$id\\ProgID]
@=\"TDxInput.$name\"

[HKEY_LOCAL_MACHINE\\Software\\Classes\\TDxInput.$name\\CLSID]
@=\"$id\"
"
    else
      text="$text
[-HKEY_LOCAL_MACHINE\\Software\\Classes\\CLSID\\$id]

[-HKEY_LOCAL_MACHINE\\Software\\Classes\\TDxInput.$name]
"
    fi
  done
  local dll="$WINEPREFIX/drive_c/windows/system32/wine-tdxinput.dll"
  if [ "$1" = on ]; then
    [ -f "$HERE/wine-tdxinput.dll" ] || die "This app was built without SpaceMouse support"
    # replace, do not overwrite: a running Altium may have the old file mapped
    /bin/cp "$HERE/wine-tdxinput.dll" "$dll.new" && /bin/mv "$dll.new" "$dll" || die "Could not copy the SpaceMouse library"
    /bin/mkdir -p "$WINEPREFIX/drive_c/ProgramData/WineSpaceMouse"
    reg_import "$text" || die "Could not register the SpaceMouse library"
    echo "SpaceMouse support is on. It applies the next time Altium starts."
  else
    reg_import "$text" || die "Could not remove the SpaceMouse registration"
    /bin/rm -f "$dll"
    echo "SpaceMouse support is off."
  fi
}

do_adopt() {
  local src="${1:-}"
  [ -f "$src/system.reg" ] || die "Not a Wine environment: $src"
  [ ! -e "$WINEPREFIX" ] && [ ! -L "$WINEPREFIX" ] || die "An environment already exists: $WINEPREFIX"
  /bin/mkdir -p "$DATA"
  /bin/ln -s "$(cd "$src" && pwd)" "$WINEPREFIX"
  [ -n "$(find_x2)" ] || echo "note: no Altium installation was found in it"
  echo "config=$CONFIG_VERSION" > "$MARKER"
  echo "Using the existing environment at $src"
}

# ProductVersion from X2.exe's version resource, cached beside the environment.
altium_version() {
  local x2="$1" key cache="$DATA/altium-version"
  key="$(/usr/bin/stat -f '%m-%z' "$x2" 2>/dev/null)"
  if [ "$(/usr/bin/head -1 "$cache" 2>/dev/null)" != "$key" ]; then
    { echo "$key"; /usr/bin/perl -e 'local $/; open F, "<:raw", $ARGV[0] or exit; my $d = <F>;
        my $k = join "", map { "$_\0" } split //, "ProductVersion";
        if ($d =~ /\Q$k\E(?:\0\0)+((?:[0-9.]\0)+)/) { (my $v = $1) =~ s/\0//g; print "$v\n" }' "$x2"; } > "$cache" 2>/dev/null
  fi
  /usr/bin/sed -n 2p "$cache" 2>/dev/null
}

do_status() {
  local x2 state
  has_rosetta && echo "rosetta=yes" || echo "rosetta=no"
  state="$(prefix_state)"; echo "prefix=$state"
  x2="$(find_x2)"
  if [ -n "$x2" ]; then echo "altium=$x2"; echo "altium_version=$(altium_version "$x2")"; else echo "altium=none"; fi
  altium_running && echo "running=yes" || echo "running=no"
  [ -d /Library/Frameworks/3DconnexionClient.framework ] && echo "spacemouse_driver=yes" || echo "spacemouse_driver=no"
  [ -f "$WINEPREFIX/drive_c/windows/system32/wine-tdxinput.dll" ] && echo "spacemouse=on" || echo "spacemouse=off"
  [ -f "$HERE/wine-tdxinput.dll" ] && echo "spacemouse_available=yes" || echo "spacemouse_available=no"
  if [ "$state" != missing ] && /usr/bin/grep -q '^"RetinaMode"="y"' "$WINEPREFIX/user.reg" 2>/dev/null; then echo "scale=2"; else echo "scale=1"; fi
  echo "data=$DATA"; echo "logs=$LOGDIR"
}

case "${1:-}" in
  status)     do_status ;;
  rosetta)    echo "Installing Rosetta."; /usr/sbin/softwareupdate --install-rosetta --agree-to-license 2>&1; has_rosetta || die "Rosetta is still missing" ;;
  prefix)     shift; do_prefix "$@" ;;
  display)    need_wine; [ "$(prefix_state)" != missing ] || die "No environment yet"
              case "${2:-}" in 1|2) display_settings "$2" && "$WINESERVER" -w && echo "Display scaling set. It applies the next time Altium starts." ;; *) die "display 1|2" ;; esac ;;
  install)    do_install "${2:-}" ;;
  run)        shift; need_wine; [ -n "${1:-}" ] || die "run <program.exe>"; exec "$WINE" "$@" ;;
  spacemouse) case "${2:-}" in on|off) do_spacemouse "$2" ;; *) die "spacemouse on|off" ;; esac ;;
  adopt)      do_adopt "${2:-}" ;;
  stop)       [ -x "$WINESERVER" ] && "$WINESERVER" -k; echo "Stopped." ;;
  *) /usr/bin/sed -n '2,13p' "$0"; exit 2 ;;
esac
