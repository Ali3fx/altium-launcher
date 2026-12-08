#!/bin/bash
# Builds the two SpaceMouse pieces into spacemouse/build:
#   spacemouse-bridge     native Mac helper (needs 3DxWare for macOS installed, for its
#                         3DconnexionClient framework and headers)
#   wine-tdxinput.dll     the TDxInput stand-in Altium loads inside Wine
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; mkdir -p "$here/build"
export SDKROOT="${SDKROOT:-/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk}"
x86_64-w64-mingw32-gcc -O2 -Wall -shared -static-libgcc -o "$here/build/wine-tdxinput.dll" \
  "$here/tdxinput.c" "$here/tdxinput.def" -lole32 -loleaut32 -luuid -ladvapi32 -luser32
x86_64-w64-mingw32-gcc -O2 -Wall -o "$here/build/tdx_test.exe" "$here/tdx_test.c" -lole32 -loleaut32 -luuid
if [ -d /Library/Frameworks/3DconnexionClient.framework ]; then
  /Library/Developer/CommandLineTools/usr/bin/clang -arch arm64 -arch x86_64 -mmacosx-version-min=13.0 -O2 -fobjc-arc -Wno-deprecated-declarations \
    -F/Library/Frameworks -framework AppKit -weak_framework 3DconnexionClient \
    -o "$here/build/spacemouse-bridge" "$here/bridge.m"
else
  echo "note: 3DxWare for macOS is not installed; the Mac helper was not built"
fi
ls -la "$here/build" | awk 'NR>1 && $9 !~ /^\./ {print $5, $9}'
