#!/bin/bash
# Puts wine-tdxinput.dll into the Altium prefix and registers it as the TDxInput
# COM classes Altium asks for. Run once (and again after rebuilding the DLL).
# A running Altium keeps using the old DLL until it is restarted.   install.sh [--remove]
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
ROOT="${ALTIUM_WINE_HOME:-$HOME/altium-wine}"
export WINEPREFIX="$ROOT/prefixes/clean" WINEDEBUG=-all WINEDLLOVERRIDES="mshtml=d"
WINE="$ROOT/dist/bin/wine"
dll='C:\windows\system32\wine-tdxinput.dll'
classes="82C5AB54-C92C-4D52-AAC5-27E25E22604C:Device 85004B00-1AA7-4777-B1CE-8427301B942D:Sensor
25BBE090-583A-4903-A61B-D0EC629AC4EC:Keyboard 1A960ECE-0E57-4A68-B694-8373114F1FF4:TDxInfo"
for c in $classes; do
  id="{${c%%:*}}"; name="${c##*:}"
  if [ "${1:-}" = "--remove" ]; then
    "$WINE" reg delete "HKLM\\Software\\Classes\\CLSID\\$id" /f >/dev/null 2>&1 || true
    "$WINE" reg delete "HKLM\\Software\\Classes\\TDxInput.$name" /f >/dev/null 2>&1 || true
    continue
  fi
  "$WINE" reg add "HKLM\\Software\\Classes\\CLSID\\$id" /ve /d "TDxInput $name (Wine SpaceMouse bridge)" /f >/dev/null
  "$WINE" reg add "HKLM\\Software\\Classes\\CLSID\\$id\\InprocServer32" /ve /d "$dll" /f >/dev/null
  "$WINE" reg add "HKLM\\Software\\Classes\\CLSID\\$id\\InprocServer32" /v ThreadingModel /d Apartment /f >/dev/null
  "$WINE" reg add "HKLM\\Software\\Classes\\CLSID\\$id\\ProgID" /ve /d "TDxInput.$name" /f >/dev/null
  "$WINE" reg add "HKLM\\Software\\Classes\\TDxInput.$name\\CLSID" /ve /d "$id" /f >/dev/null
done
if [ "${1:-}" = "--remove" ]; then rm -f "$WINEPREFIX/drive_c/windows/system32/wine-tdxinput.dll"; echo "removed"; exit 0; fi
# replace, do not overwrite: a running Altium may have the old file mapped
cp "$here/build/wine-tdxinput.dll" "$WINEPREFIX/drive_c/windows/system32/wine-tdxinput.dll.new"
mv "$WINEPREFIX/drive_c/windows/system32/wine-tdxinput.dll.new" "$WINEPREFIX/drive_c/windows/system32/wine-tdxinput.dll"
mkdir -p "$WINEPREFIX/drive_c/ProgramData/WineSpaceMouse"
"$WINE" reg add 'HKCU\Software\Wine\SpaceMouse' /v Log /d "${SPACEMOUSE_LOG:-1}" /f >/dev/null
echo "installed and registered $dll"
