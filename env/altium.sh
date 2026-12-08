#!/bin/bash
# Starts Altium Designer.
#   altium.sh                    each Altium window is its own Mac window
#   altium.sh --desktop [WxH]    everything inside one "virtual desktop" window, where
#                                Wine alone orders popups and dialogs (size in pixels)
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
exe='C:\Program Files\Altium\AD26\X2.exe'
if [ "${1:-}" = "--desktop" ]; then
  exec "$here/run.sh" clean altium-desktop explorer "/desktop=Altium,${2:-4400x2400}" "$exe"
fi
exec "$here/run.sh" clean altium "$exe"
