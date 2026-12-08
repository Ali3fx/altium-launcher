#!/bin/bash
# Runs a Windows program in a prefix and keeps a log of what Wine reported.
#   run.sh <prefix> <label> <program.exe> [args...]
# Extra tracing: WINEDEBUG=+loaddll,+seh run.sh ...
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; . "$here/common.sh"
name="${1:?prefix name}"; label="${2:?label}"; shift 2
use_prefix "$name"
mkdir -p "$WORK/logs/runs"
log="$WORK/logs/runs/$(date +%Y%m%d-%H%M%S)-$name-$label.log"
export WINEDEBUG="${WINEDEBUG:-fixme-all,err+all,+loaddll}"
echo "Log: $log"
"$WINE" "$@" >"$log" 2>&1 && code=0 || code=$?
echo "Exit code: $code"
exit $code
