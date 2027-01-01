#!/bin/bash
# The certificate the apps are signed with, so that macOS keeps the permissions it was given
# (folders, the local network, ...) when Altium Launcher is updated. macOS remembers a permission
# for "this identifier, signed by this certificate"; an ad hoc signature has no certificate, so
# there it remembers the exact program, and every new build is a stranger.
# The certificate is self-made, costs nothing and proves nothing to Gatekeeper: a download still
# needs "Open Anyway". It is not the update key (update_key.sh), which says a release is ours.
#
# Key and certificate live in the login Keychain of the Mac that makes the releases. Keep a copy
# (Keychain Access > export as .p12): with a new certificate everybody is asked once more.
# signing_certificate.txt holds the certificate's public fingerprint; publish_release.sh refuses
# to release with another one.
#
#   signing_identity.sh create    make it (refuses when there is one) and write the fingerprint
#   signing_identity.sh show      print the fingerprint of the one in the Keychain
# ALTIUM_SIGN_KEYCHAIN names another keychain, for tests.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
NAME="Altium Launcher Signing"; RECORD="${ALTIUM_SIGN_RECORD:-$here/signing_certificate.txt}"
die() { echo "signing_identity: $*" >&2; exit 1; }
# Not -v (valid only): a self-made certificate is not trusted, and need not be.
fingerprint() {
  /usr/bin/security find-identity ${ALTIUM_SIGN_KEYCHAIN:+"$ALTIUM_SIGN_KEYCHAIN"} 2>/dev/null |
    /usr/bin/sed -n "s/.* \([0-9A-F]\{40\}\) \"$NAME\".*/\1/p" | /usr/bin/head -1
}
case "${1:-}" in
  create)
    [ -z "$(fingerprint)" ] || die "there is one already: $(fingerprint)"
    [ ! -s "$RECORD" ] || die "$RECORD names a certificate this Mac does not have; import its copy instead"
    tmp="$(/usr/bin/mktemp -d)"; trap '/bin/rm -rf "${tmp:?}"' EXIT; chmod 700 "$tmp"
    printf '%s\n' '[req]' 'distinguished_name=d' 'x509_extensions=x' 'prompt=no' '[d]' "CN=$NAME" '[x]' \
      'keyUsage=critical,digitalSignature' 'extendedKeyUsage=critical,codeSigning' 'basicConstraints=critical,CA:false' > "$tmp/c.cnf"
    pass="$(/usr/bin/openssl rand -hex 16)"
    /usr/bin/openssl req -x509 -newkey rsa:2048 -nodes -days 9125 -config "$tmp/c.cnf" -keyout "$tmp/k.pem" -out "$tmp/c.pem" 2>/dev/null
    PASS="$pass" /usr/bin/openssl pkcs12 -export -name "$NAME" -inkey "$tmp/k.pem" -in "$tmp/c.pem" -out "$tmp/c.p12" -passout env:PASS
    # Only codesign may use the key. macOS asks for the Keychain password at its first use.
    /usr/bin/security import "$tmp/c.p12" ${ALTIUM_SIGN_KEYCHAIN:+-k "$ALTIUM_SIGN_KEYCHAIN"} -P "$pass" -T /usr/bin/codesign >/dev/null
    [ -n "$(fingerprint)" ] || die "the certificate could not be stored in the Keychain"
    fingerprint | /usr/bin/tee "$RECORD" ;;
  show)
    [ -n "$(fingerprint)" ] || die "no certificate in the Keychain (signing_identity.sh create)"
    fingerprint ;;
  *) /usr/bin/sed -n '2,20p' "$0"; exit 2 ;;
esac
