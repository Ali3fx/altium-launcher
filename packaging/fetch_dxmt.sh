#!/bin/bash
# Downloads the pinned DXMT build (Direct3D 10/11 on Metal, github.com/3Shain/dxmt,
# LGPL 2.1 or later, unmodified) and unpacks it where make_app.sh looks for it.
#
# DXMT's own CI builds expire, so this project keeps the one it was tested with as an
# asset of its "deps" release. The archive is hash-checked before use.
set -euo pipefail
BUILDROOT=/Users/Shared/altium-launcher-build
COMMIT=0060b56d03e841f345dd6c261342b43a8cf8ad4a
NAME="dxmt-$COMMIT.tar.gz"
SHA256=7df5ffca2cd100a8cf8f087281b55c30c5ac4c8b0a7212c2d292451d1d01d733
REPO="${GITHUB_REPOSITORY:-Ali3fx/altium-launcher}"
dest="$BUILDROOT/downloads/dxmt-0060b56d"

if [ -f "$dest/$COMMIT/x86_64-windows/d3d11.dll" ]; then echo "ok  DXMT (already here)"; exit 0; fi
mkdir -p "$dest"
if [ ! -f "$dest/$NAME" ]; then
  echo "Downloading DXMT $COMMIT"
  # gh works while the repository is private; plain HTTPS once it is public.
  if command -v gh >/dev/null 2>&1 && gh release download deps -R "$REPO" -p "$NAME" -D "$dest" 2>/dev/null; then :
  else
    /usr/bin/curl --fail --location --retry 2 --proto '=https' --proto-redir '=https' --silent --show-error \
      -o "$dest/$NAME.part" "https://github.com/$REPO/releases/download/deps/$NAME"
    mv "$dest/$NAME.part" "$dest/$NAME"
  fi
fi
got="$(/usr/bin/shasum -a 256 "$dest/$NAME" | cut -d' ' -f1)"
[ "$got" = "$SHA256" ] || { echo "Hash mismatch for $NAME: got $got, want $SHA256" >&2; /bin/rm -f "$dest/$NAME"; exit 1; }
/usr/bin/tar -xzf "$dest/$NAME" -C "$dest"
[ -f "$dest/$COMMIT/x86_64-windows/d3d11.dll" ] || { echo "DXMT archive has an unexpected layout" >&2; exit 1; }
echo "ok  DXMT $COMMIT"
