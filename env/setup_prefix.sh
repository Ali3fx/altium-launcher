#!/bin/bash
# Creates a repeatable Windows environment ("prefix") for the Altium test.
#
#   setup_prefix.sh <name> clean      Windows 10, Wine's own .NET stand-in (wine-mono)
#   setup_prefix.sh <name> dotnet48   Windows 10, Microsoft .NET Framework 4.8 plus the
#                                     fonts and runtimes Altium's installer expects
#
# Both kinds are worth testing: Wine bug 55216 reports Altium 23.6's installer
# breaking only when dotnet48 was installed first.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; . "$here/common.sh"
name="${1:?prefix name}"; kind="${2:-clean}"
use_prefix "$name"
log="$WORK/logs/prefix-$name.log"; mkdir -p "$WORK/logs"
echo "Prefix: $WINEPREFIX   kind: $kind   log: $log"
{
  WINEDEBUG=-all "$WINE" wineboot --init
  "$WINESERVER" -w
  WINEDEBUG=-all "$WINE" reg add 'HKCU\Software\Wine' /v Version /d win10 /f
  case "$kind" in
    clean) ;;
    dotnet48)
      # -q: unattended. Order matters: .NET first, it resets the Windows version.
      WINEDEBUG=-all winetricks -q dotnet48
      WINEDEBUG=-all winetricks -q corefonts tahoma vcrun2022 msxml6 d3dcompiler_47 gdiplus
      WINEDEBUG=-all winetricks -q win10
      ;;
    *) echo "Unknown kind: $kind" >&2; exit 1 ;;
  esac
  "$WINESERVER" -w
} >"$log" 2>&1 || { echo "FAILED — see $log" >&2; tail -30 "$log" >&2; exit 1; }
echo "ok  $name"
