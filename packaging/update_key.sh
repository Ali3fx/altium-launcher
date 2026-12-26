#!/bin/bash
# The key that signs Altium Launcher's updates. Altium Launcher installs a release itself
# only when its disk image carries a signature made with this key (Updates.swift holds the
# public half), so a release put up by someone who merely got into the GitHub account is
# not installed. The private half lives in the login Keychain of the Mac that makes the
# releases, as the password of the item "Altium Launcher update key". Keep a copy of it
# somewhere safe (Keychain Access shows it): without it, people have to download one
# release by hand to get an app with a new key.
#
#   update_key.sh create         make the key (refuses when there is one) and print its public half
#   update_key.sh public         print the public half
#   update_key.sh sign <file>    print the signature for a disk image (publish_release.sh does this)
#   update_key.sh verify <file> <signature file>     check a signature against the key in Updates.swift
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
SERVICE="Altium Launcher update key"; ACCOUNT=ed25519
die() { echo "update_key: $*" >&2; exit 1; }

tool="${TMPDIR:-/tmp}/altium-launcher-update-key.$$"
trap '/bin/rm -f "$tool"' EXIT
export SDKROOT="${SDKROOT:-/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk}"
/usr/bin/swiftc -O -o "$tool" "$here/update_key.swift" 2>/dev/null || die "update_key.swift did not compile"

private() { /usr/bin/security find-generic-password -s "$SERVICE" -a "$ACCOUNT" -w 2>/dev/null; }
built_in() { /usr/bin/sed -n 's/.*static let updateKey = "\([A-Za-z0-9+\/=]*\)".*/\1/p' "$here/setup/Updates.swift"; }

case "${1:-}" in
  create)
    private >/dev/null && die "there is a key already (Keychain item \"$SERVICE\")"
    key="$("$tool" generate)"
    # Through security's own command reader, so the key is on no command line.
    printf 'add-generic-password -s "%s" -a "%s" -l "%s" -j "Signs Altium Launcher releases (packaging/update_key.sh)" -w "%s"\n' \
      "$SERVICE" "$ACCOUNT" "$SERVICE" "$key" | /usr/bin/security -i >/dev/null
    [ "$(private)" = "$key" ] || die "the key could not be stored in the Keychain"
    printf '%s' "$key" | "$tool" public ;;
  public)
    private >/dev/null || die "no key in the Keychain (update_key.sh create)"
    private | "$tool" public ;;
  sign)
    [ -f "${2:-}" ] || die "sign <file>"
    private >/dev/null || die "no key in the Keychain (update_key.sh create)"
    private | "$tool" sign "$2" ;;
  verify)
    [ -f "${2:-}" ] && [ -f "${3:-}" ] || die "verify <file> <signature file>"
    [ -n "$(built_in)" ] || die "no updateKey in setup/Updates.swift"
    "$tool" verify "$(built_in)" "$2" "$3" ;;
  *) /usr/bin/sed -n '2,14p' "$0"; exit 2 ;;
esac
