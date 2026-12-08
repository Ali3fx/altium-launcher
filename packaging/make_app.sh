#!/bin/bash
# Builds the self-contained "Altium Designer.app": launcher, set-up window, our Wine
# (the relocatable release build), DXMT, the libraries Wine needs, the SpaceMouse
# pieces and the licence texts. It does not contain Altium: the app's set-up window
# runs Altium's own installer on first start.
#
#   make_app.sh [--wine <dist>] [--dxmt <dir>] [--neutral-icon] [--install] [--dmg <file>]
#
#   --wine          release Wine (default /Users/Shared/altium-on-mac-build/dist, made by
#                   RELOCATABLE=1 build/build_wine.sh; see make_release.sh)
#   --dxmt          unpacked DXMT build (default: the pinned CI build in ~/altium-wine/downloads)
#   --neutral-icon  do not use Altium's icon from a local installation (for a copy you share)
#   --install       replace /Applications/Altium Designer.app
#   --dmg           also write a disk image with the app
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; proj="$(cd "$here/.." && pwd)"
BUILDROOT=/Users/Shared/altium-on-mac-build
dist="$BUILDROOT/dist"
dxmt="$HOME/altium-wine/downloads/dxmt-0060b56d/0060b56d03e841f345dd6c261342b43a8cf8ad4a"
neutral=0; install=0; dmg=""
while [ $# -gt 0 ]; do
  case "$1" in
    --wine) dist="$2"; shift 2 ;;
    --dxmt) dxmt="$2"; shift 2 ;;
    --neutral-icon) neutral=1; shift ;;
    --install) install=1; shift ;;
    --dmg) dmg="$2"; shift 2 ;;
    *) echo "unknown option: $1" >&2; exit 1 ;;
  esac
done
APP_VERSION=1.0.4
# The Windows environment is refreshed by Wine whenever this file's time changes.
# Keep it fixed while Wine's own files (not ours) stay the same; change it to force
# a refresh of existing environments after a Wine upgrade.
WINE_INF_TIME=1796650206
[ -x "$dist/bin/wine" ] && [ -f "$dist/lib/libfreetype.6.dylib" ] ||
  { echo "No relocatable Wine build at $dist (run make_release.sh)" >&2; exit 1; }
[ -f "$dxmt/x86_64-windows/d3d11.dll" ] || { echo "DXMT not found at $dxmt" >&2; exit 1; }

# Built outside the project folder, at a short path: Wine cannot load its own files
# from a folder whose path is longer than about 200 characters, so an app assembled
# deep inside a project folder could not be tried out where it was built.
out="$BUILDROOT/app"; app="$out/Altium Designer.app"
mkdir -p "$out"
[ -d "$app" ] && /bin/rm -rf "${app:?}"
[ -d "$out/AppIcon.iconset" ] && /bin/rm -rf "${out:?}/AppIcon.iconset"
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources/support" "$out/AppIcon.iconset"
C="$app/Contents"

# --- programs -----------------------------------------------------------------------
export SDKROOT="${SDKROOT:-/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk}"
/usr/bin/swiftc -O -target arm64-apple-macos13.0 -o "$C/MacOS/AltiumSetup" "$here/setup/main.swift" 2>&1 |
  { grep -E "error" || true; }
[ -x "$C/MacOS/AltiumSetup" ] || { echo "The set-up window did not compile" >&2; exit 1; }
cp "$here/launcher.sh" "$C/MacOS/altium-launcher"; chmod 755 "$C/MacOS/altium-launcher"
cp "$here/support/common.sh" "$here/support/engine.sh" "$C/Resources/support/"; chmod 755 "$C/Resources/support/engine.sh"
# SpaceMouse (built by spacemouse/build.sh): Mac helper and the library Altium loads.
if [ -x "$proj/spacemouse/build/spacemouse-bridge" ]; then cp "$proj/spacemouse/build/spacemouse-bridge" "$C/MacOS/"; fi
if [ -f "$proj/spacemouse/build/wine-tdxinput.dll" ]; then cp "$proj/spacemouse/build/wine-tdxinput.dll" "$C/Resources/support/"; fi
if [ ! -f "$proj/spacemouse/build/wine-tdxinput.dll" ]; then
  echo "warning: SpaceMouse pieces are not built (run spacemouse/build.sh); the app will have no SpaceMouse support" >&2
fi

# --- Wine + DXMT ----------------------------------------------------------------------
cp -Rc "$dist" "$C/Resources/wine" 2>/dev/null || cp -R "$dist" "$C/Resources/wine"
W="$C/Resources/wine"; L="$W/lib/wine"
for arch in x86_64-windows i386-windows; do
  for f in d3d11.dll dxgi.dll d3d10core.dll winemetal.dll; do
    # copy to a new file and rename, so the build's own copy (a clone) is never written to
    cp "$dxmt/$arch/$f" "$L/$arch/$f.new"; mv -f "$L/$arch/$f.new" "$L/$arch/$f"
  done
done
cp "$dxmt/x86_64-unix/winemetal.so" "$L/x86_64-unix/winemetal.so"
touch -t "$(date -r "$WINE_INF_TIME" +%Y%m%d%H%M.%S)" "$W/share/wine/wine.inf"
# Wine's small loader program, so that the running Altium process belongs to this app.
cp "$L/x86_64-unix/wine" "$C/MacOS/wine"; chmod 755 "$C/MacOS/wine"
if grep -r -l -a -F "$HOME" "$C" >/dev/null 2>&1; then
  echo "warning: these files contain your home folder's path:" >&2; grep -r -l -a -F "$HOME" "$C" | head -5 >&2
fi

# --- icon ---------------------------------------------------------------------------
# Altium's own icon when Altium is installed here (personal copy), else a neutral one.
x2=""
if [ "$neutral" = 0 ]; then
  for p in "$HOME/Library/Application Support/Altium on Mac/prefix" "$HOME/altium-wine/prefixes/clean"; do
    x2="$(find "$p/drive_c/Program Files/Altium/" -maxdepth 2 -iname X2.exe 2>/dev/null | sort | tail -1 || true)"
    if [ -n "$x2" ]; then break; fi
  done
fi
if [ -n "$x2" ]; then
  python3 -I "$here/extract_icon.py" "$x2" "$out/altium.ico" >/dev/null
  python3 -I "$here/ico_to_png.py" "$out/altium.ico" "$out/altium.png" >/dev/null
  sips -z 832 832 "$out/altium.png" --out "$out/icon-832.png" >/dev/null
  sips --padToHeightWidth 1024 1024 "$out/icon-832.png" --out "$out/icon-1024.png" >/dev/null
  icon_note="Altium's icon (from the local installation)"
else
  "$C/MacOS/AltiumSetup" --neutral-icon "$out/icon-1024.png"
  icon_note="neutral icon"
fi
for s in 16 32 128 256 512; do
  sips -z $s $s "$out/icon-1024.png" --out "$out/AppIcon.iconset/icon_${s}x${s}.png" >/dev/null
  sips -z $((s*2)) $((s*2)) "$out/icon-1024.png" --out "$out/AppIcon.iconset/icon_${s}x${s}@2x.png" >/dev/null
done
iconutil -c icns "$out/AppIcon.iconset" -o "$C/Resources/AppIcon.icns"

# --- licences and source ------------------------------------------------------------
S="$BUILDROOT/src"; LIC="$C/Resources/licenses"; mkdir -p "$LIC" "$C/Resources/source"
copy_lic() { if [ -f "$1" ]; then cp "$1" "$LIC/$2"; else echo "note: licence text missing: $1"; fi; }
copy_lic "$S/sources/wine/COPYING.LIB" Wine-COPYING.LIB.txt
copy_lic "$S/sources/wine/LICENSE" Wine-LICENSE.txt
copy_lic "$S/sources/wine/AUTHORS" Wine-AUTHORS.txt
copy_lic "$here/licenses/DXMT-LICENSE.txt" DXMT-LICENSE.txt
copy_lic "$S/MoltenVK/LICENSE" MoltenVK-LICENSE.txt
copy_lic "$S/gnutls-3.8.13/COPYING.LESSERv2" GnuTLS-COPYING.LESSERv2.txt
copy_lic "$S/nettle-3.10.2/COPYING.LESSERv3" Nettle-GMP-COPYING.LESSERv3.txt
copy_lic "$S/nettle-3.10.2/COPYINGv2" Nettle-GMP-COPYINGv2.txt
copy_lic "$S/freetype-2.13.3/docs/FTL.TXT" FreeType-FTL.txt
cp "$here/SOURCE.md" "$C/Resources/source/README.md"
cp -R "$proj/patches" "$C/Resources/source/patches"
cp "$proj/build/build_wine.sh" "$C/Resources/source/"

# --- Info.plist ---------------------------------------------------------------------
cat > "$C/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleName</key><string>Altium Designer</string>
    <key>CFBundleDisplayName</key><string>Altium Designer</string>
    <key>CFBundleIdentifier</key><string>local.altium-wine.launcher</string>
    <key>CFBundleExecutable</key><string>altium-launcher</string>
    <key>CFBundleIconFile</key><string>AppIcon</string>
    <key>CFBundlePackageType</key><string>APPL</string>
    <key>CFBundleInfoDictionaryVersion</key><string>6.0</string>
    <key>CFBundleShortVersionString</key><string>$APP_VERSION</string>
    <key>CFBundleVersion</key><string>$(date +%Y%m%d.%H%M)</string>
    <key>NSHighResolutionCapable</key><true/>
    <key>LSMinimumSystemVersion</key><string>15.0</string>
    <key>LSApplicationCategoryType</key><string>public.app-category.developer-tools</string>
    <key>NSHumanReadableCopyright</key><string>Unofficial launcher, not made or supported by Altium. Altium Designer is installed separately with your own Altium account and runs here on Wine (LGPL); see Contents/Resources/licenses.</string>
</dict>
</plist>
PLIST
plutil -lint "$C/Info.plist" >/dev/null

# --- signature (ad hoc: enough to run locally; not notarised) -------------------------
for f in AltiumSetup spacemouse-bridge wine; do
  if [ -f "$C/MacOS/$f" ]; then codesign --force --sign - "$C/MacOS/$f" 2>/dev/null || true; fi
done
codesign --force --sign - "$app" 2>/dev/null || echo "note: ad-hoc signing of the bundle failed (the app still runs locally)"
echo "built: $app  ($(du -sh "$app" | cut -f1), $icon_note)"

if [ -n "$dmg" ]; then
  stage="$out/dmg"
  [ -d "$stage" ] && /bin/rm -rf "${stage:?}"
  mkdir -p "$stage"
  cp -Rc "$app" "$stage/" 2>/dev/null || cp -R "$app" "$stage/"
  ln -s /Applications "$stage/Applications"
  cp "$here/README-dmg.txt" "$stage/Read Me.txt"
  [ -f "$dmg" ] && /bin/rm -f "${dmg:?}"
  hdiutil create -quiet -volname "Altium Designer on Mac" -srcfolder "$stage" -format ULFO "$dmg"
  /bin/rm -rf "${stage:?}"
  echo "disk image: $dmg  ($(du -sh "$dmg" | cut -f1))"
fi

if [ "$install" = 1 ]; then
  dest="/Applications/Altium Designer.app"
  [ -w /Applications ] || dest="$HOME/Applications/Altium Designer.app"
  mkdir -p "$(dirname "$dest")"
  [ -d "$dest" ] && /bin/rm -rf "${dest:?}"
  cp -Rc "$app" "$dest" 2>/dev/null || cp -R "$app" "$dest"
  /System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister -f "$dest" 2>/dev/null || true
  echo "installed: $dest"
fi
