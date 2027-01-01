#!/bin/bash
# Builds a release from a clean main branch and uploads it as a draft GitHub release.
#
#   packaging/publish_release.sh [--no-rebuild]
#
# The version is APP_VERSION in make_app.sh; CHANGELOG.md needs a "## [x.y.z]" section
# for it, which becomes the release notes. Steps: build Wine from scratch and the app
# (make_release.sh, with the self-test), write the disk image, sign it with the update
# key in this Mac's Keychain (update_key.sh; Altium Launcher installs only signed
# releases by itself), collect the third-party
# sources the Wine in it was built from (the LGPL asks for them to be offered with the
# binaries), checksum everything, tag the commit, push the tag and create the draft.
# Review the draft on GitHub and publish it there.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; proj="$(cd "$here/.." && pwd)"
BUILDROOT=/Users/Shared/altium-launcher-build
rebuild=--rebuild
[ "${1:-}" = "--no-rebuild" ] && rebuild=
die() { echo "publish_release: $*" >&2; exit 1; }

version="$(/usr/bin/sed -n 's/^APP_VERSION=//p' "$here/make_app.sh")"; tag="v$version"
[ -n "$version" ] || die "no APP_VERSION in make_app.sh"
cd "$proj"
[ -z "$(git status --porcelain)" ] || die "the working tree has changes; commit or stash them first"
[ "$(git branch --show-current)" = main ] || die "releases are made from main"
git rev-parse -q --verify "refs/tags/$tag" >/dev/null && die "tag $tag already exists"
grep -q "^## \[$version\]" CHANGELOG.md || die "CHANGELOG.md has no '## [$version]' section"
command -v gh >/dev/null || die "needs the GitHub CLI (gh)"
# Before the long build: the key that the app in this release will check updates with.
[ "$("$here/update_key.sh" public)" = "$(/usr/bin/sed -n 's/.*static let updateKey = "\([A-Za-z0-9+\/=]*\)".*/\1/p' "$here/setup/Updates.swift")" ] ||
  die "the update key in the Keychain is not the one in setup/Updates.swift"

# And the certificate that lets permissions survive an update, once there is one.
if [ -s "$here/signing_certificate.txt" ]; then
  [ "$("$here/signing_identity.sh" show)" = "$(/bin/cat "$here/signing_certificate.txt")" ] ||
    die "the signing certificate in the Keychain is not the one in signing_certificate.txt"
fi

out="$BUILDROOT/release/$version"; /bin/rm -rf "$out"; mkdir -p "$out"
dmg="$out/Altium-Launcher-$version.dmg"
"$here/make_release.sh" $rebuild --dmg "$dmg"
"$here/update_key.sh" sign "$dmg" > "$dmg.sig"
"$here/update_key.sh" verify "$dmg" "$dmg.sig" || die "the disk image's signature does not verify"

sources="$out/Altium-Launcher-$version-third-party-sources.tar"
/usr/bin/tar -cf "$sources" -C "$BUILDROOT/downloads" crossover-sources-26.3.0.tar.gz \
  gnutls-3.8.13.tar.xz nettle-3.10.2.tar.gz freetype-2.13.3.tar.gz
(cd "$out" && /usr/bin/shasum -a 256 "$(basename "$dmg")" "$(basename "$sources")" > SHA256SUMS.txt)

notes="$out/notes.md"
/usr/bin/awk -v v="$version" '
  $0 ~ "^## \\[" v "\\]" { on = 1; next }
  on && /^## \[/ { exit }
  on { print }' CHANGELOG.md > "$notes"
/bin/cat >> "$notes" <<NOTES

## Install

1. Download **Altium-Launcher-$version.dmg** below and drag **Altium Launcher** to Applications.
2. Open it. The app is not notarised by Apple, so the first time macOS blocks it: open
   **System Settings → Privacy & Security** and click **Open Anyway**.
3. Follow the window: Rosetta, the Windows environment, then Altium's own installer. Afterwards
   open **Altium Designer** from Applications like any app.

Needs an Apple Silicon Mac, macOS 15 or later (tested on macOS 27), about 10 GB free, and your own
Altium account and licence. Your Windows environment and Altium stay when the app is updated.

The third-party sources archive holds the exact Wine (CrossOver 26.3), GnuTLS, Nettle and FreeType
sources this build was made from; the patches are in this tag's source code.

Altium Launcher is not made, endorsed or supported by Altium. Altium and Altium Designer are
trademarks of their respective owners.
NOTES

git tag -a "$tag" -m "Altium Launcher $version"
git push origin "$tag"
gh release create "$tag" --draft --verify-tag --title "Altium Launcher $version" --notes-file "$notes" \
  "$dmg" "$dmg.sig" "$sources" "$out/SHA256SUMS.txt"
echo "Draft release $tag created; review and publish it on GitHub:"
gh release view "$tag" --json url --jq .url
