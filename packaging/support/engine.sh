#!/bin/bash
# The set-up steps behind Altium Launcher.app. The set-up window runs these; they
# work from a terminal too:
#   engine.sh status                      what is in place (name=value lines)
#   engine.sh rosetta                     install Apple's Rosetta (accepts its licence)
#   engine.sh prefix [--scale 1|2]        create the Windows environment / re-apply settings
#   engine.sh display 1|2                 standard or Retina drawing
#   engine.sh shortcuts mac|windows       Command as Ctrl and left Option as Alt, or as Windows has them
#   engine.sh install <setup.exe>         run Altium's installer and wait for it
#   engine.sh installing                  exit status 0 while one of Altium's installers is running
#   engine.sh installed                   wait for a running installer (Altium's own update), then
#                                         apply Altium's settings and refresh the Altium Designer app
#   engine.sh app                         make or refresh the "Altium Designer" app in Applications
#   engine.sh run <program.exe> [args]    run any other Windows program in the environment
#   engine.sh spacemouse on|off           3Dconnexion SpaceMouse support inside Altium
#   engine.sh adopt <folder>              use an existing Wine prefix that already has Altium
#   engine.sh stop                        end every Windows process of the environment
#   engine.sh uninstall                   end them, clear the caches, and list (trash=<path>) what
#                                         the set-up window then moves to the Trash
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
  printf '%s\n' "$1" > "$tmp/altium-launcher.reg"
  "$WINE" regedit /S 'C:\windows\temp\altium-launcher.reg'; local rc=$?
  /bin/rm -f "$tmp/altium-launcher.reg"; return $rc
}

# What was last chosen in the set-up window. The registry cannot be read back for this:
# Wine only writes it to disk when its server exits, which is not while Altium runs.
CHOICES="$DATA/choices"
choice_get() { /usr/bin/sed -n "s/^$1=//p" "$CHOICES" 2>/dev/null | /usr/bin/tail -1; }
choice_set() {
  { /usr/bin/grep -v "^$1=" "$CHOICES" 2>/dev/null; echo "$1=$2"; } > "$CHOICES.new" && /bin/mv "$CHOICES.new" "$CHOICES"
}
# Lets Wine's server exit so that the registry is on disk, unless Altium keeps it running.
# Only where something reads the files next; a single setting does not wait for it (the
# change is in the registry either way, and the set-up window reads $CHOICES).
settle() { altium_running || "$WINESERVER" -w; }

display_settings() {   # scale 1|2
  local retina=n dpi=00000060
  [ "$1" = 2 ] && { retina=y; dpi=000000c0; }
  reg_import "REGEDIT4

[HKEY_CURRENT_USER\\Software\\Wine\\Mac Driver]
\"RetinaMode\"=\"$retina\"

[HKEY_CURRENT_USER\\Control Panel\\Desktop]
\"LogPixels\"=dword:$dpi
" && choice_set scale "$1"
}

# Mac shortcuts: both Command keys are Ctrl for Windows programs (Command-S saves,
# Command-click is Ctrl-click) and the left Option key is Alt, which Command no longer is.
# The right Option key keeps typing characters (@, brackets and so on, depending on the
# keyboard). Command-Q, Command-Tab and the like stay the Mac's. Off (windows): Command is
# Alt, except in Command-Z/X/C/V/A, which Wine's Edit menu sends as Ctrl; Option types
# characters.
shortcut_settings() {   # mac|windows
  local v=-
  [ "$1" = mac ] && v='"y"'
  reg_import "REGEDIT4

[HKEY_CURRENT_USER\\Software\\Wine\\Mac Driver]
\"LeftCommandIsCtrl\"=$v
\"RightCommandIsCtrl\"=$v
\"LeftOptionIsAlt\"=$v
" && choice_set shortcuts "$1"
}

# Everything Altium needs that a plain Wine environment does not have. Safe to repeat.
#   WPF (the multi-board schematic, ActiveBOM) draws with Direct3D 9 on OpenGL; Altium's
#   OpenGL views are see-through where nothing was drawn, as on Windows (patches 35, 36).
#   No Wine crash dialog: the launcher shows a Mac alert with the log instead.
#   Segoe UI, the Windows interface font, is not on a Mac. The grid of the Constraint Manager
#   uses it without checking that it exists and throws a NullReferenceException, so a font
#   that comes with macOS stands in: Microsoft Sans Serif, or Arial on a Mac without it (the
#   value is a list, Wine takes the first font it has; in the file below it is spelled out as
#   bytes: "Microsoft Sans Serif", "Arial"). Wine ignores the replacement where the
#   real font is installed.
#   Raise CONFIG_VERSION in common.sh when this changes, so existing environments get it.
apply_settings() {
  reg_import 'REGEDIT4

[HKEY_CURRENT_USER\Software\Wine]
"Version"="win10"

[HKEY_CURRENT_USER\Software\Microsoft\Avalon.Graphics]
"DisableHWAcceleration"=dword:00000000

[HKEY_CURRENT_USER\Software\Wine\AppDefaults\X2.EXE\Mac Driver]
"OpenGLSurfaceMode"="transparent"

[HKEY_CURRENT_USER\Software\Wine\Direct3D]
"renderer"="gl"

[HKEY_CURRENT_USER\Software\Wine\WineDbg]
"ShowCrashDialog"=dword:00000000

[HKEY_CURRENT_USER\Software\Wine\Fonts\Replacements]
"Segoe UI"=hex(7):4d,69,63,72,6f,73,6f,66,74,20,53,61,6e,73,20,53,65,72,69,66,00,41,72,69,61,6c,00,00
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
    /bin/rm -f "$CHOICES"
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
  settle
  echo "config=$CONFIG_VERSION" > "$MARKER"
  echo "The Windows environment is ready."
}

# Waits while any installer process is alive (the set-up program unpacks and starts
# a second one, so waiting for the first is not enough).
# $$ is left out: this script's own command line can contain the installer's name.
installer_running() { /usr/bin/pgrep -i -f "$INSTALLER" | /usr/bin/grep -v -x "$$" | /usr/bin/grep -q .; }
altium_folder_exists() {
  local dir
  for dir in "$WINEPREFIX"/drive_c/ProgramData/Altium/Altium\ Designer\ \{*\}; do [ -d "$dir" ] && return 0; done
  return 1
}
# The installer's last page can start Altium, and Altium reads its settings as it starts.
# So they are applied as soon as the installation's folder exists, not only when the
# installer has closed: an Altium started with Edge WebView2 draws its web pages (Home,
# the account strip of License Management) wrongly until it is restarted.
wait_for_installer() {
  local early=0
  /bin/sleep 5
  while installer_running; do
    if [ "$early" = 0 ] && altium_folder_exists; then altium_settings >/dev/null 2>&1 && early=1; fi
    /bin/sleep 2
  done
}
# Runs the helper that launcher.sh starts beside Altium, for an Altium that something else
# started (the installer's last page): when it exits, what it leaves behind is stopped,
# and a crash is reported. In its own session, as in launcher.sh.
watch_running_altium() {   # log
  local pid; pid="$(/usr/bin/pgrep -i -f "$RUNNING" | /usr/bin/head -1)"
  [ -n "$pid" ] || return 0
  /usr/bin/perl -e 'use POSIX; exit 0 if fork; setsid(); exec @ARGV' \
    /bin/bash "$HERE/watcher.sh" "$pid" "$WINESERVER" "$RUNNING" "$1" >/dev/null 2>&1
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
  # The WINE_MAC_ and WINE_LOG_ settings are launcher.sh's: an Altium that the installer
  # starts from its last page inherits this session and should run like any other.
  ( cd "$(dirname "$exe")" && WINEPRELOADERAPPNAME="Altium Installer" WINEDEBUG="fixme-all,err+all" \
      WINE_MAC_QUIT_CLOSES_WINDOWS=1 WINE_MAC_OPEN_WITH="$WINE" WINE_LOG_ACTIVATION=1 \
      WINE_MAC_STARTUP_CURTAIN_MS="${WINE_MAC_STARTUP_CURTAIN_MS:-12000}" \
      "$WINE" "$exe" >>"$log" 2>&1 )
  wait_for_installer
  local x2; x2="$(find_x2)"
  [ -n "$x2" ] || die "The installer closed, but Altium Designer was not installed (log: $log)"
  altium_settings || echo "warning: could not apply Altium's own settings; use Re-apply Settings"
  echo "Altium Designer is installed: $(win_path "$x2")"
  do_app || echo "warning: could not make the Altium Designer app; Altium Launcher tries again"
  watch_running_altium "$log"
}

# The "Altium Designer" app: a small bundle whose main program is a copy of Wine's loader,
# so the running Altium is that app to macOS (its name and icon in the Dock and menu bar),
# not Altium Launcher. Its script finds Altium Launcher and runs Altium Launcher's launcher, which starts Altium with
# Altium Launcher's Wine and data. Rebuilt when Altium Launcher's Wine changes (launcher checks) or is missing.
LAUNCHER_APP="$(cd "$RES/../.." && pwd)"
altium_app_state() {   # none | current | stale | foreign
  [ -d "$ALTIUM_APP" ] || { echo none; return; }
  case "$(/usr/bin/defaults read "$ALTIUM_APP/Contents/Info" CFBundleIdentifier 2>/dev/null)" in
    "$ALTIUM_APP_ID") ;;
    "$ALTIUM_APP_ID_OLD") echo stale; return ;;   # made by a Lumen development build
    *) echo foreign; return ;;
  esac
  if altium_app_matches "$ALTIUM_APP" &&
     [ "$(/bin/cat "$ALTIUM_APP/Contents/Resources/launcher-app" 2>/dev/null)" = "$LAUNCHER_APP" ]; then echo current
  else echo stale; fi
}

# File types Altium's installer registered in the environment (classes "Altium…"), less
# extensions other programs use too, which the Finder should not send to Altium.
altium_extensions() {
  /usr/bin/awk '
    /^\[Software\\\\Classes\\\\\.[A-Za-z0-9_]+\]/ { ext = $1; sub(/^\[Software\\\\Classes\\\\\./, "", ext); sub(/\]$/, "", ext); next }
    /^\[/ { ext = "" }
    ext != "" && /^@="Altium/ { print ext; ext = "" }' "$WINEPREFIX/system.reg" 2>/dev/null |
    /usr/bin/sort -uf | /usr/bin/grep -v -i -x -E 'bas|cam|dot|drr|lib|net|sch|sdf|tcl'
}

# Info.plist entries that let the Finder open Altium's files with the Altium Designer app
# (winemac hands them to "wine start /unix", patch 40).
document_types() {
  local ext types="" decls=""
  for ext in $(altium_extensions); do
    types="$types<string>com.altium.$(echo "$ext" | /usr/bin/tr '[:upper:]' '[:lower:]')</string>"
    decls="$decls
        <dict><key>UTTypeIdentifier</key><string>com.altium.$(echo "$ext" | /usr/bin/tr '[:upper:]' '[:lower:]')</string>
            <key>UTTypeDescription</key><string>Altium $ext file</string>
            <key>UTTypeConformsTo</key><array><string>public.data</string></array>
            <key>UTTypeTagSpecification</key><dict><key>public.filename-extension</key><array><string>$ext</string></array></dict></dict>"
  done
  [ -n "$types" ] || return 0
  cat <<PLIST
    <key>UTImportedTypeDeclarations</key><array>$decls
    </array>
    <key>CFBundleDocumentTypes</key><array>
        <dict><key>CFBundleTypeName</key><string>Altium Designer file</string>
            <key>CFBundleTypeRole</key><string>Editor</string>
            <key>LSHandlerRank</key><string>Default</string>
            <key>LSItemContentTypes</key><array>$types</array></dict>
    </array>
PLIST
}

do_app() {
  local state tmp app x2 version signed
  state="$(altium_app_state)"
  [ "$state" != foreign ] || die "Another app is already called Altium Designer: $ALTIUM_APP"
  [ -x "$LOADER" ] || die "Wine is missing from Altium Launcher: $LOADER"
  /bin/mkdir -p "$(dirname "$ALTIUM_APP")" || die "Cannot write to $(dirname "$ALTIUM_APP")"
  tmp="$(/usr/bin/mktemp -d "$(dirname "$ALTIUM_APP")/.altium-app.XXXXXX")" || die "Cannot write to $(dirname "$ALTIUM_APP")"
  app="$tmp/Altium Designer.app"
  /bin/mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources"
  # macOS gives permissions to this program, by its signature. Altium Launcher's own copy was
  # signed when it was built, with the same certificate in every version, so it is taken as it
  # is; one without a certificate is signed here.
  if /usr/bin/codesign -d -r- "$LAUNCHER_APP/Contents/MacOS/wine" 2>/dev/null | /usr/bin/grep -q 'certificate leaf'; then
    /bin/cp "$LAUNCHER_APP/Contents/MacOS/wine" "$app/Contents/MacOS/wine"; signed=1
  else
    /bin/cp "$LOADER" "$app/Contents/MacOS/wine"; signed=""
  fi
  printf '%s\n' "$LAUNCHER_APP" > "$app/Contents/Resources/launcher-app"
  loader_sum > "$app/Contents/Resources/launcher-loader"
  /bin/cat > "$app/Contents/MacOS/altium" <<'SCRIPT'
#!/bin/bash
# Altium Designer, started through Altium Launcher. Altium Launcher made this app and remakes it when needed.
HERE="$(cd "$(dirname "$0")" && pwd)"; APP="$(cd "$HERE/../.." && pwd)"
start() { [ -n "$1" ] && [ -f "$1/Contents/Resources/support/launcher.sh" ] &&
  exec /usr/bin/env ALTIUM_APP_BUNDLE="$APP" /bin/bash "$1/Contents/Resources/support/launcher.sh"; }
start "$(/bin/cat "$APP/Contents/Resources/launcher-app" 2>/dev/null)"
start "/Applications/Altium Launcher.app"
start "$HOME/Applications/Altium Launcher.app"
start "$(/usr/bin/mdfind 'kMDItemCFBundleIdentifier == "io.github.ali3fx.altium-launcher"' 2>/dev/null | /usr/bin/head -1)"
/usr/bin/osascript -e 'display alert "Altium Launcher is needed" message "Altium Designer runs through Altium Launcher. Put Altium Launcher back in the Applications folder, or install it again." as critical' >/dev/null 2>&1
exit 1
SCRIPT
  /bin/chmod 755 "$app/Contents/MacOS/altium" "$app/Contents/MacOS/wine"
  x2="$(find_x2)"
  if [ -z "$x2" ] || ! "$LAUNCHER_APP/Contents/MacOS/AltiumLauncher" --windows-icon "$x2" "$app/Contents/Resources/AppIcon.icns" 2>/dev/null; then
    /bin/cp "$RES/AppIcon.icns" "$app/Contents/Resources/AppIcon.icns"
  fi
  version="$( [ -n "$x2" ] && altium_version "$x2")"
  /bin/cat > "$app/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleName</key><string>Altium Designer</string>
    <key>CFBundleDisplayName</key><string>Altium Designer</string>
    <key>CFBundleIdentifier</key><string>$ALTIUM_APP_ID</string>
    <key>CFBundleExecutable</key><string>altium</string>
    <key>CFBundleIconFile</key><string>AppIcon</string>
    <key>CFBundlePackageType</key><string>APPL</string>
    <key>CFBundleInfoDictionaryVersion</key><string>6.0</string>
    <key>CFBundleShortVersionString</key><string>${version:-1.0}</string>
    <key>NSHighResolutionCapable</key><true/>
    <key>LSMinimumSystemVersion</key><string>15.0</string>
    <key>LSApplicationCategoryType</key><string>public.app-category.developer-tools</string>
$(document_types)
    <key>NSHumanReadableCopyright</key><string>Started by Altium Launcher. Altium Designer is Altium's software, installed with your own account; Altium Launcher is not made or supported by Altium.</string>
</dict>
</plist>
PLIST
  /usr/bin/plutil -lint "$app/Contents/Info.plist" >/dev/null || die "The Altium Designer app's Info.plist is malformed"
  [ -n "$signed" ] || /usr/bin/codesign --force --sign - "$app/Contents/MacOS/wine" 2>/dev/null
  /usr/bin/codesign --force --sign - "$app" 2>/dev/null || echo "note: could not sign the app (it still runs on this Mac)"
  if [ -d "$ALTIUM_APP" ]; then
    /bin/mv "$ALTIUM_APP" "$tmp/old.app" || die "Cannot replace $ALTIUM_APP"
  fi
  /bin/mv "$app" "$ALTIUM_APP" || die "Cannot create $ALTIUM_APP"
  /bin/rm -rf "${tmp:?}"
  /System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister -f "$ALTIUM_APP" 2>/dev/null
  echo "Altium Designer app: $ALTIUM_APP"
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
  /bin/rm -f "$CHOICES"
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
  local scale shortcuts
  scale="$(choice_get scale)"; shortcuts="$(choice_get shortcuts)"
  if [ "$state" = missing ]; then scale=1; shortcuts=windows; fi
  if [ -z "$scale" ]; then
    if /usr/bin/grep -q '^"RetinaMode"="y"' "$WINEPREFIX/user.reg" 2>/dev/null; then scale=2; else scale=1; fi
  fi
  if [ -z "$shortcuts" ]; then
    if /usr/bin/grep -q '^"LeftCommandIsCtrl"="y"' "$WINEPREFIX/user.reg" 2>/dev/null; then shortcuts=mac; else shortcuts=windows; fi
  fi
  echo "scale=$scale"; echo "shortcuts=$shortcuts"
  echo "altium_app=$ALTIUM_APP"; echo "altium_app_state=$(altium_app_state)"
  echo "data=$DATA"; echo "logs=$LOGDIR"
}

# Takes Altium Launcher's things off this Mac, short of the app itself. Caches are
# removed here. What holds the user's own things (the Altium Designer app, the data
# folder with the Windows environment, the logs) is only named, one "trash=<path>" line
# each: the set-up window moves those to the Trash, where they can still be taken back.
# ALTIUM_LAUNCHER_USER_CACHE stands in for the per-user cache folder (for tests).
do_uninstall() {
  altium_running && die "Altium Designer is running; quit it first"
  if [ -x "$WINESERVER" ] && [ -e "$WINEPREFIX" ]; then
    "$WINESERVER" -k 2>/dev/null; "$WINESERVER" -w 2>/dev/null
    echo "Windows processes ended."
  fi
  local lib="$HOME/Library" tmp id d
  tmp="${ALTIUM_LAUNCHER_USER_CACHE:-$(/usr/bin/getconf DARWIN_USER_CACHE_DIR 2>/dev/null)}"; tmp="${tmp%/}"
  for id in "${ALTIUM_APP_ID%.altium}" "$ALTIUM_APP_ID" "${ALTIUM_APP_ID_OLD%.altium}" "$ALTIUM_APP_ID_OLD"; do
    [ -z "${ALTIUM_LAUNCHER_HOME:-}" ] || break   # a test set-up leaves the account's caches alone
    for d in "$lib/Caches/$id" "$lib/HTTPStorages/$id" "$lib/HTTPStorages/$id.binarycookies" "$lib/WebKit/$id" \
             "$lib/Saved Application State/$id.savedState" "$lib/Preferences/$id.plist" ${tmp:+"$tmp/$id"}; do
      if [ -e "$d" ]; then /bin/rm -rf "$d" && echo "Removed $d"; fi
    done
  done
  local app seen=""
  for app in "$ALTIUM_APP" "/Applications/Altium Designer.app" "$HOME/Applications/Altium Designer.app"; do
    [ -n "${ALTIUM_LAUNCHER_APPS_DIR:-}" ] && [ "$app" != "$ALTIUM_APP" ] && continue
    case "$seen" in *"|$app|"*) continue ;; esac; seen="$seen|$app|"
    [ -d "$app" ] || continue
    case "$(/usr/bin/defaults read "$app/Contents/Info" CFBundleIdentifier 2>/dev/null)" in
      "$ALTIUM_APP_ID"|"$ALTIUM_APP_ID_OLD") echo "trash=$app" ;;
      *) echo "note: $app was not made by Altium Launcher and stays" ;;
    esac
  done
  if [ -L "$WINEPREFIX" ]; then
    echo "note: the environment at $(/usr/bin/readlink "$WINEPREFIX") was made elsewhere and stays; only the link to it goes"
  fi
  if [ -e "$DATA" ] || [ -L "$DATA" ]; then echo "trash=$DATA"; fi
  if [ -e "$LOGDIR" ]; then echo "trash=$LOGDIR"; fi
  return 0
}

case "${1:-}" in
  status)     do_status ;;
  rosetta)    echo "Installing Rosetta."; /usr/sbin/softwareupdate --install-rosetta --agree-to-license 2>&1; has_rosetta || die "Rosetta is still missing" ;;
  prefix)     shift; do_prefix "$@" ;;
  display)    need_wine; [ "$(prefix_state)" != missing ] || die "No environment yet"
              case "${2:-}" in 1|2) display_settings "$2" && echo "Display scaling set. It applies the next time Altium starts." ;; *) die "display 1|2" ;; esac ;;
  shortcuts)  need_wine; [ "$(prefix_state)" != missing ] || die "No environment yet"
              case "${2:-}" in mac|windows) shortcut_settings "$2" && echo "Shortcuts set. They apply the next time Altium starts." ;; *) die "shortcuts mac|windows" ;; esac ;;
  install)    do_install "${2:-}" ;;
  installing) installer_running ;;
  installed)  need_wine
              while installer_running; do /bin/sleep 2; done
              [ -n "$(find_x2)" ] || die "Altium Designer is not installed"
              altium_settings || echo "warning: could not apply Altium's own settings; use Re-apply Settings"
              do_app ;;
  app)        do_app ;;
  run)        shift; need_wine; [ -n "${1:-}" ] || die "run <program.exe>"; exec "$WINE" "$@" ;;
  spacemouse) case "${2:-}" in on|off) do_spacemouse "$2" ;; *) die "spacemouse on|off" ;; esac ;;
  adopt)      do_adopt "${2:-}" ;;
  stop)       [ -x "$WINESERVER" ] && "$WINESERVER" -k; echo "Stopped." ;;
  uninstall)  do_uninstall ;;
  *) /usr/bin/sed -n '2,19p' "$0"; exit 2 ;;
esac
