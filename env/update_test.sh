#!/bin/bash
# Tests Altium Launcher's own update (packaging/setup/Updates.swift) without GitHub and
# without touching an installed app: a throwaway copy of the set-up program in a temporary
# folder updates itself from a release served on this Mac. The "new version" is a stand-in
# app that only writes a marker file when it is opened; it is signed with a key made for
# this run (packaging/update_key.swift), which the copy is told to check with.
#   update_test.sh [<Altium Launcher.app>]    default: the build in /Users/Shared/altium-launcher-build/app
# Prints ok or FAIL for each case, and "UPDATE OK" (exit 0) when all pass.
set -uo pipefail
app="${1:-/Users/Shared/altium-launcher-build/app/Altium Launcher.app}"
program="$app/Contents/MacOS/AltiumLauncher"
[ -x "$program" ] || { echo "no set-up program in $app" >&2; exit 2; }
proj="$(cd "$(dirname "$0")/.." && pwd)"
T="$(cd "$(mktemp -d)" && pwd -P)"; server=
cleanup() { [ -n "$server" ] && { kill "$server"; wait "$server"; } 2>/dev/null; /bin/rm -rf "$T"; }
trap cleanup EXIT
# Its own identifier, so that the copy's preferences are not the installed app's.
ID=io.github.ali3fx.altium-launcher.updatetest
installed="$T/Applications/Altium Launcher.app"

bundle() {   # bundle <app folder> <version> <identifier>: an app around the program already in it
  /bin/cat > "$1/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleName</key><string>Altium Launcher</string>
<key>CFBundleIdentifier</key><string>$3</string>
<key>CFBundleExecutable</key><string>AltiumLauncher</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleShortVersionString</key><string>$2</string>
<key>LSMinimumSystemVersion</key><string>15.0</string>
<key>LSUIElement</key><true/>
</dict></plist>
PLIST
  /usr/bin/codesign --force --sign - "$1" 2>/dev/null
}
fresh() {    # the copy that updates itself, version 1.0.0
  /bin/rm -rf "$T/Applications"; /bin/mkdir -p "$installed/Contents/MacOS"
  /bin/cp "$program" "$installed/Contents/MacOS/AltiumLauncher"
  bundle "$installed" 1.0.0 "$ID"
}
release() {  # release <name> <identifier of the stand-in> [checksum] [signing key | none]: served as <name>/feed.json
  local dir="$T/srv/$1" stage="$T/stage-$1"
  /bin/mkdir -p "$dir" "$stage/Altium Launcher.app/Contents/MacOS"
  printf '#!/bin/sh\necho opened >> "%s"\n' "$T/marker" > "$stage/Altium Launcher.app/Contents/MacOS/AltiumLauncher"
  /bin/chmod 755 "$stage/Altium Launcher.app/Contents/MacOS/AltiumLauncher"
  bundle "$stage/Altium Launcher.app" 2.0.0 "$2"
  /usr/bin/hdiutil create -quiet -volname "Altium Launcher" -srcfolder "$stage" -format ULFO "$dir/Altium-Launcher-2.0.0.dmg"
  local sum="${3:-$(/usr/bin/shasum -a 256 "$dir/Altium-Launcher-2.0.0.dmg" | /usr/bin/cut -d' ' -f1)}"
  local signature=""
  if [ "${4:-$key}" != none ]; then
    printf '%s' "${4:-$key}" | "$T/update_key" sign "$dir/Altium-Launcher-2.0.0.dmg" > "$dir/Altium-Launcher-2.0.0.dmg.sig"
    signature=", {\"name\": \"Altium-Launcher-2.0.0.dmg.sig\", \"size\": 89, \"browser_download_url\": \"http://127.0.0.1:$port/$1/Altium-Launcher-2.0.0.dmg.sig\"}"
  fi
  /bin/cat > "$dir/feed.json" <<JSON
{"tag_name": "v2.0.0", "html_url": "http://127.0.0.1:$port/", "body": "- A fix.\n",
 "assets": [{"name": "Altium-Launcher-2.0.0.dmg", "size": $(/usr/bin/stat -f %z "$dir/Altium-Launcher-2.0.0.dmg"),
             "digest": "sha256:$sum", "browser_download_url": "http://127.0.0.1:$port/$1/Altium-Launcher-2.0.0.dmg"}$signature]}
JSON
}
engine() {   # the engine's answer to "status": is Altium open?
  printf '#!/bin/bash\n[ "$1" = status ] && echo running=%s\nexit 0\n' "$1" > "$T/engine.sh"
}
update() {   # update <release name> [--no-relaunch]: the copy updates itself; output in $T/out
  ALTIUM_SETUP_ENGINE="$T/engine.sh" ALTIUM_LAUNCHER_UPDATE_FEED="http://127.0.0.1:$port/$1/feed.json" \
    ALTIUM_LAUNCHER_UPDATE_KEY="$public" \
    "$installed/Contents/MacOS/AltiumLauncher" --update ${2:-} > "$T/out" 2>&1
}
version() { /usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$installed/Contents/Info.plist" 2>/dev/null; }
mounts() { /sbin/mount | /usr/bin/grep -c ' on /Volumes/dmg\.'; }
failed=0
result() {   # result <what> <0 when right>
  if [ "$2" = 0 ]; then echo "ok    $1"; else echo "FAIL  $1"; /usr/bin/sed 's/^/        /' "$T/out"; failed=1; fi
}

port="$(/usr/bin/python3 -c 'import socket; s = socket.socket(); s.bind(("127.0.0.1", 0)); print(s.getsockname()[1])')"
/bin/mkdir -p "$T/srv"
/usr/bin/python3 -m http.server --bind 127.0.0.1 --directory "$T/srv" "$port" >/dev/null 2>&1 & server=$!
SDKROOT="${SDKROOT:-/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk}" /usr/bin/swiftc -O -o "$T/update_key" "$proj/packaging/update_key.swift" 2>/dev/null ||
  { echo "packaging/update_key.swift did not compile" >&2; exit 2; }
key="$("$T/update_key" generate)"; public="$(printf '%s' "$key" | "$T/update_key" public)"
release good "$ID"
release badsum "$ID" 0000000000000000000000000000000000000000000000000000000000000000
release other io.example.another-app
release unsigned "$ID" "" none
release forged "$ID" "" "$("$T/update_key" generate)"
for i in 1 2 3 4 5 6 7 8 9 10; do /usr/bin/curl -s -o /dev/null "http://127.0.0.1:$port/good/feed.json" && break; /bin/sleep 0.3; done
before="$(mounts)"

fresh; engine no; update unsigned --no-relaunch; code=$?
[ "$code" != 0 ] && [ "$(version)" = 1.0.0 ] && /usr/bin/grep -q "no signed disk image" "$T/out"
result "a release without a signature is not installed" $?

update forged --no-relaunch; code=$?
[ "$code" != 0 ] && [ "$(version)" = 1.0.0 ] && /usr/bin/grep -q "not signed with" "$T/out"
result "a download signed with another key is refused, the app stays" $?

update badsum --no-relaunch; code=$?
[ "$code" != 0 ] && [ "$(version)" = 1.0.0 ] && /usr/bin/grep -q checksum "$T/out"
result "a download with the wrong checksum is refused, the app stays" $?

update other --no-relaunch; code=$?
[ "$code" != 0 ] && [ "$(version)" = 1.0.0 ] && /usr/bin/grep -q "is not Altium Launcher" "$T/out"
result "another app in the disk image is refused, the app stays" $?

engine yes; update good --no-relaunch; code=$?
[ "$code" != 0 ] && [ "$(version)" = 1.0.0 ] && /usr/bin/grep -q "Altium Designer is open" "$T/out"
result "no update while Altium is open" $?

engine no; update good; code=$?
for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do [ -f "$T/marker" ] && break; /bin/sleep 0.5; done
[ "$code" = 0 ] && [ "$(version)" = 2.0.0 ] && [ -f "$T/marker" ] && /usr/bin/codesign --verify --deep "$installed" 2>/dev/null
result "the app replaces itself with the new version and opens it" $?

[ "$(/bin/ls -A "$T/Applications" | /usr/bin/wc -l | /usr/bin/tr -d ' ')" = 1 ] && [ "$(mounts)" = "$before" ]
result "nothing is left behind (no staged copy, no mounted image)" $?

/usr/bin/defaults delete "$ID" >/dev/null 2>&1
[ "$failed" = 0 ] && echo "UPDATE OK"
exit "$failed"
