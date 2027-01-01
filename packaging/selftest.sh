#!/bin/bash
# Checks a built app without touching the real Altium environment: makes a throwaway
# Windows environment with the app's own set-up engine and runs the probes that cover
# our Wine fixes. One line per check; exit status 0 only if all pass.
#
#   selftest.sh [--windows] [<app>]
#
#   <app>       default /Users/Shared/altium-launcher-build/app/Altium Launcher.app
#   --windows   also run the checks that open windows on screen for a few seconds
#               (floating-panel edge resize, Altium's installer starting if the
#               installer is in ~/altium-wine/installer)
# The HTTPS check needs an internet connection.
set -uo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; proj="$(cd "$here/.." && pwd)"
windows=0
[ "${1:-}" = "--windows" ] && { windows=1; shift; }
app="${1:-/Users/Shared/altium-launcher-build/app/Altium Launcher.app}"
E="$app/Contents/Resources/support/engine.sh"
[ -x "$E" ] || { echo "No app at $app" >&2; exit 2; }
BUILDROOT=/Users/Shared/altium-launcher-build
export ALTIUM_LAUNCHER_HOME="$BUILDROOT/selftest-home"
export ALTIUM_LAUNCHER_LOGS="$BUILDROOT/selftest-home/logs" ALTIUM_LAUNCHER_APPS_DIR="$BUILDROOT/selftest-home/apps"
cleanup() {
  "$E" stop >/dev/null 2>&1
  [ -d "$BUILDROOT/selftest-home" ] && /bin/rm -rf "/Users/Shared/altium-launcher-build/selftest-home"
}
cleanup
fails=0
check() {   # name, text expected in the output (grep -E), command...
  local name="$1" want="$2" out; shift 2
  out="$("$@" 2>&1)"
  if printf '%s\n' "$out" | grep -a -E -q -- "$want"; then echo "ok    $name"
  else echo "FAIL  $name"; printf '%s\n' "$out" | tail -5 | sed 's/^/        /'; fails=$((fails + 1)); fi
}
P="$ALTIUM_LAUNCHER_HOME/prefix/drive_c/probes"
run() { local exe="$1"; shift; ( cd "$P" && "$E" run "C:\\probes\\$exe" "$@" ); }

# A function that is newer than macOS 15 becomes a weak import: null on an older macOS, where
# calling it crashes. The three left out are in macOS 15 (DXMT links everything weakly).
newer_functions() {
  local f
  for f in "$app"/Contents/Resources/wine/bin/* "$app"/Contents/Resources/wine/lib/*.dylib \
           "$app"/Contents/Resources/wine/lib/wine/x86_64-unix/*; do
    /usr/bin/nm -m "$f" 2>/dev/null | grep 'undefined) weak external .*(from libSystem)' | grep -v -E ' (___ulock_wait2|__availability_version_check|_dispatch_once_f) ' | sed "s|^|$(basename "$f"):|"
  done | grep . || echo "none"
}
check "no system functions newer than macOS 15" "^none$" newer_functions
# What a failed first attempt leaves behind: a registry and nothing else.
mkdir -p "$ALTIUM_LAUNCHER_HOME/prefix"
printf 'WINE REGISTRY Version 2\n;; All keys relative to \\\\Machine\n\n#arch=win64\n' > "$ALTIUM_LAUNCHER_HOME/prefix/system.reg"
check "a half-made environment counts as missing" "^prefix=missing" "$E" status
check "create the Windows environment"          "environment is ready"  "$E" prefix --scale 2
check "environment reported ready"              "^prefix=ready"         "$E" status
mkdir -p "$P"; cp "$proj"/probes/*.exe "$P/" 2>/dev/null
[ -f "$proj/spacemouse/build/tdx_test.exe" ] && cp "$proj/spacemouse/build/tdx_test.exe" "$P/"
check "Direct3D 11 on Metal (DXMT), level 11"   "feature level b\."     run d3d11_probe.exe
check "Direct2D into a Direct3D 11 texture"     "CORRECT"               run d2d_on_d3d11_probe.exe
check "Direct2D on a swap chain (patch 6)"      "all steps passed"      run d2d_swapchain_probe.exe 10 gdi
check "GDI drawing into Direct2D (patch 34)"    "GDI INTEROP OK"        run d2d_gdi_interop_probe.exe
check "Direct2D arcs (patch 37)"                 "ARC OK"                run d2d_arc_probe.exe
check "Direct2D text under a large zoom (patch 47)" "BIG TEXT OK"       run d2d_bigtext_probe.exe scale=150 repeat=3
check "a font stands in for Segoe UI"            "UI FONT OK"            run ui_font_probe.exe
check "icon for a file without extension (patch 38)" "ICON OK"          run assoc_icon_probe.exe
check "RSA decryption without padding (patch 5)" "plaintext MATCHES"    run bcrypt_rsa_raw_probe.exe
check "short network-adapter list (patch 15)"   "^[1-4] adapters"       run adapters_probe.exe
check "HTTPS through the bundled GnuTLS"        "HTTP 200"              run https_probe.exe
check "SpaceMouse support on"                   "is on"                 "$E" spacemouse on
check "SpaceMouse library loads"                "create Device: 00000000" run tdx_test.exe
check "SpaceMouse support off"                  "is off"                "$E" spacemouse off
check "panel sliding over Direct3D leaves no strips (patch 28)" "D3D view hidden, before repaint: 0 blue" run slide_probe.exe 20 30 2
check "panels keep no stale picture after a pause (patch 48)" "PANELS OK" run panel_stale_probe.exe dock-after-pause paused-view-hidden pending-child
check "painting into another process's window (patch 30)" "100% red" run cross_paint_probe.exe
check "window hooks behave (patch 58)"          "HOOKS OK"              run hook_test.exe
check "hooked messages are cheap (patch 58)"    "1 hook of each kind    send +[0-9]\.[0-9] us" run hook_bench.exe
check "Direct3D 9 keeps its speed after a window is destroyed (patch 53)" "LOST WINDOW OK" env E="$E" "$proj/env/d3d9_lost_window_test.sh"
check "Starting a program while .NET collects does not freeze (patch 54)" "NO FREEZE OK" env E="$E" "$proj/env/fork_flush_test.sh" 15
check "Freeing a DLL while .NET collects does not freeze (patch 60)" "NO UNLOAD FREEZE" env E="$E" "$proj/env/unload_flush_test.sh" 10
check "focus leaves a destroyed hidden window (patch 33)" "DESTROY FOCUS OK" run destroy_focus_probe.exe
check "display scaling switch"                  "^scale=1"              /bin/sh -c "'$E' display 1 >/dev/null; '$E' status"
check "Mac shortcuts switch"                    "^shortcuts=mac"        /bin/sh -c "'$E' shortcuts mac >/dev/null; '$E' status"
[ "$windows" = 1 ] || "$E" shortcuts windows >/dev/null    # the window tests below use them first
check "separate Altium Designer app (own name, Altium Launcher's Wine)" "altium_app_state=current" /bin/sh -c "
  '$E' app >/dev/null && '$E' status && /usr/bin/defaults read '$ALTIUM_LAUNCHER_APPS_DIR/Altium Designer.app/Contents/Info' CFBundleName"

if [ "$windows" = 1 ]; then
  # The edge-resize script addresses Wine and the environment through the build folder.
  mkdir -p "$BUILDROOT/prefixes"
  # a real folder there (left by a manual run) would turn the link into one inside it
  if [ -d "$BUILDROOT/prefixes/selftest" ] && [ ! -L "$BUILDROOT/prefixes/selftest" ]; then
    /bin/rm -rf "/Users/Shared/altium-launcher-build/prefixes/selftest"
  fi
  ln -sfn "$ALTIUM_LAUNCHER_HOME/prefix" "$BUILDROOT/prefixes/selftest"
  "$E" display 2 >/dev/null
  # focus moves to the Finder and back while the probe polls keys (patch 31)
  check "no window messages inside GetAsyncKeyState (patch 31)" "messages inside GetAsyncKeyState: 0 " /bin/sh -c "
    ( cd '$P' && WINE_MAC_TEST_MOUSE='$BUILDROOT/gaks-mouse.txt' '$E' run 'C:\\probes\\gaks_probe.exe' 12 > '$BUILDROOT/gaks.out' 2>&1 & )
    for i in \$(seq 1 30); do grep -q ready '$BUILDROOT/gaks.out' 2>/dev/null && break; sleep 0.5; done
    for i in 1 2 3; do osascript -e 'tell application \"Finder\" to activate' >/dev/null 2>&1; sleep 1; printf '100 move 1 1\\n' > '$BUILDROOT/gaks-mouse.txt'; sleep 1.5; done
    sleep 6; cat '$BUILDROOT/gaks.out'"
  # Command-Q through the test aid (key 12 = Q, modifier 8 = Command)
  check "Command-Q closes the main window (patch 41)" "QUIT BY WM_CLOSE" /bin/sh -c "
    rm -f '$BUILDROOT/quit.out'
    ( cd '$P' && WINE_MAC_QUIT_CLOSES_WINDOWS=1 WINE_MAC_TEST_MOUSE='$BUILDROOT/quit-keys.txt' '$E' run 'C:\\probes\\quit_probe.exe' 20 > '$BUILDROOT/quit.out' 2>&1 & )
    for i in \$(seq 1 30); do grep -q 'main window' '$BUILDROOT/quit.out' 2>/dev/null && break; sleep 0.5; done
    sleep 1; printf '100 key 12 8 q\\n' > '$BUILDROOT/quit-keys.txt'
    for i in \$(seq 1 30); do grep -q -E 'exiting|timed out' '$BUILDROOT/quit.out' && break; sleep 0.5; done; cat '$BUILDROOT/quit.out'"
  # Mac shortcuts are on (set above): Command-S (key 1) is Ctrl-S; Command-Shift-Z (key 6) is Redo, Ctrl-Y (patch 46)
  check "Mac shortcuts: Command is Ctrl, Command-Shift-Z is Ctrl-Y (patch 46)" "KEY Ctrl\+S .*KEY Ctrl\+Y " /bin/sh -c "
    rm -f '$BUILDROOT/keys.out'
    ( cd '$P' && WINE_MAC_TEST_MOUSE='$BUILDROOT/keys.txt' '$E' run 'C:\\probes\\key_log_probe.exe' 6 > '$BUILDROOT/keys.out' 2>&1 & )
    for i in \$(seq 1 30); do grep -q ready '$BUILDROOT/keys.out' 2>/dev/null && break; sleep 0.5; done
    sleep 1; printf '100 key 1 8 s\\n' > '$BUILDROOT/keys.txt'; sleep 1; printf '100 key 6 10 Z\\n' > '$BUILDROOT/keys.txt'
    sleep 5; tr '\\n' ' ' < '$BUILDROOT/keys.out'"
  "$E" shortcuts windows >/dev/null
  check "newer settings are applied after an update" "SETTINGS OK" "$proj/env/settings_update_test.sh" "$app/Contents/MacOS/AltiumLauncher"
  check "floating panel: left edge resizes (patch 25)"  "nc left down +10"  env ALTIUM_WINE_WORK="$BUILDROOT" "$proj/env/edge_resize_test.sh" selftest
  rm -f "$BUILDROOT/prefixes/selftest"
  # Edge WebView2 (Altium's Home page) needs Altium's environment, where the runtime is
  # installed; it only adds a throwaway data folder under C:\probes there.
  real="$HOME/Library/Application Support/Altium Launcher/prefix"
  loader="$(find "$real/drive_c/Program Files/Altium/" -maxdepth 3 -iname WebView2Loader.dll 2>/dev/null | head -1)"
  # SELFTEST_SKIP_REAL=1 leaves that environment alone.
  if [ -z "${SELFTEST_SKIP_REAL:-}" ] && [ -n "$loader" ] && ! /usr/bin/pgrep -i -f '^[A-Za-z]:\\.*\\X2\.exe' >/dev/null; then
    mkdir -p "$real/drive_c/probes"; cp "$proj/probes/webview2_probe.exe" "$real/drive_c/probes/"
    wl="C:\\${loader#"$real/drive_c/"}"; wl="${wl//\//\\}"
    check "Edge WebView2: no GPU process crash (patch 27)" "process failures seen: 0" /bin/sh -c "
      cd '$real/drive_c/probes' && ALTIUM_LAUNCHER_HOME='$HOME/Library/Application Support/Altium Launcher' '$E' run 'C:\\probes\\webview2_probe.exe' '$wl' 'C:\\probes\\selftest-wv2' '' 25 stay"
    [ -d "$real/drive_c/probes/selftest-wv2" ] && /bin/rm -rf "$HOME/Library/Application Support/Altium Launcher/prefix/drive_c/probes/selftest-wv2"
    ALTIUM_LAUNCHER_HOME="$HOME/Library/Application Support/Altium Launcher" "$E" stop >/dev/null 2>&1
  fi
  setup="$(ls "$HOME"/altium-wine/installer/AltiumDesignerSetup*.exe 2>/dev/null | head -1)"
  # the installer refuses to start while Altium is open
  if [ -n "$setup" ] && ! /usr/bin/pgrep -i -f '^[A-Za-z]:\\.*\\X2\.exe' >/dev/null; then
    check "Altium's installer opens its window" "TInstallerForm" /bin/sh -c "
      '$E' install '$setup' >/dev/null 2>&1 &
      sleep 40; ( cd '$P' && '$E' run 'C:\\probes\\windows_all.exe' ); '$E' stop >/dev/null; wait"
  fi
fi
# Uninstall ends Wine and names what the set-up window would move to the Trash. It removes
# nothing here: the caches it clears are skipped when the data folder is not the account's own.
if ! /usr/bin/pgrep -i -f '^[A-Za-z]:\\.*\\X2\.exe' >/dev/null; then
  check "uninstall names the app, the data folder and the logs" \
    "trash=.*/apps/Altium Designer\.app trash=.*/selftest-home trash=.*/selftest-home/logs" \
    /bin/sh -c "'$E' uninstall | grep '^trash=' | tr '\n' ' '"
fi
# The app's own update, with a throwaway copy of the set-up program and a stand-in release
# served on this Mac (env/update_test.sh): neither GitHub nor an installed app is touched.
check "Altium Launcher updates itself (stand-in release)" "UPDATE OK" "$proj/env/update_test.sh" "$app"
cleanup
if [ "$fails" = 0 ]; then echo "all checks passed"; else echo "$fails check(s) failed"; fi
exit "$fails"
