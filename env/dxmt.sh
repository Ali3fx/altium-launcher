#!/bin/bash
# Switches Direct3D 10/11 in our Wine between its own wined3d and DXMT (Direct3D on Metal).
#   dxmt.sh on <dxmt release dir>    e.g. ~/altium-wine/downloads/dxmt-v0.80/v0.80
#   dxmt.sh off                      puts Wine's own DLLs back
#   dxmt.sh status
# DXMT's "builtin" release replaces d3d11.dll, dxgi.dll and d3d10core.dll in Wine's
# library folders and adds winemetal.dll / winemetal.so. Originals are kept as *.wined3d.
set -euo pipefail
WORK="${ALTIUM_WINE_WORK:-$HOME/altium-wine}"; LIB="$WORK/dist/lib/wine"
dlls="d3d11.dll dxgi.dll d3d10core.dll"
case "${1:-status}" in
  on)
    src="${2:?path to the unpacked DXMT release}"
    for arch in x86_64-windows i386-windows; do
      for f in $dlls; do
        # Rebuilding Wine puts its own DLLs back, so refresh the backup whenever the
        # installed file is not DXMT's.
        cmp -s "$LIB/$arch/$f" "$src/$arch/$f" || cp -p "$LIB/$arch/$f" "$LIB/$arch/$f.wined3d"
        cp "$src/$arch/$f" "$LIB/$arch/$f"
      done
      cp "$src/$arch/winemetal.dll" "$LIB/$arch/"
    done
    cp "$src/x86_64-unix/winemetal.so" "$LIB/x86_64-unix/"
    # Wine does not find winemetal.dll as a builtin by name; it must sit in each prefix.
    for prefix in "$WORK"/prefixes/*/; do
      [ -d "$prefix/drive_c/windows/system32" ] || continue
      cp "$src/x86_64-windows/winemetal.dll" "$prefix/drive_c/windows/system32/"
      cp "$src/i386-windows/winemetal.dll" "$prefix/drive_c/windows/syswow64/"
    done
    echo "DXMT installed from $src" ;;
  off)
    for arch in x86_64-windows i386-windows; do
      for f in $dlls; do [ -f "$LIB/$arch/$f.wined3d" ] && cp -p "$LIB/$arch/$f.wined3d" "$LIB/$arch/$f"; done
    done
    echo "wined3d restored" ;;
  status)
    if [ -f "$LIB/x86_64-windows/d3d11.dll.wined3d" ] && ! cmp -s "$LIB/x86_64-windows/d3d11.dll" "$LIB/x86_64-windows/d3d11.dll.wined3d"; then echo "DXMT"; else echo "wined3d"; fi ;;
  *) echo "usage: $0 on <dir> | off | status" >&2; exit 1 ;;
esac
