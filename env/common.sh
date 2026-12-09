# shellcheck shell=bash
# Sourced by the other scripts. Points everything at the Wine we built.
WORK="${ALTIUM_WINE_WORK:-$HOME/altium-wine}"
export WINE="$WORK/dist/bin/wine" WINESERVER="$WORK/dist/bin/wineserver"
export PATH="$WORK/dist/bin:/opt/homebrew/bin:/usr/bin:/bin:/usr/sbin:/sbin"
# No Gecko (Wine's Internet Explorer stand-in): avoids the download prompt.
export WINEDLLOVERRIDES="${WINEDLLOVERRIDES:-mshtml=d}"
use_prefix() { export WINEPREFIX="$WORK/prefixes/$1"; mkdir -p "$WORK/prefixes"; }
[ -x "$WINE" ] || { echo "Wine is not built yet: $WINE" >&2; return 1 2>/dev/null || exit 1; }
