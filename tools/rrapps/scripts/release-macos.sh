#!/bin/sh
# Builds, tests, signs and notarises the macOS disk image on this Mac, then staples the
# notarisation ticket to it. With --upload, it also attaches the disk image to the GitHub release
# tagged rrapps/v<version>, replacing the one the release workflow attached.
#
#   sh tools/rrapps/scripts/release-macos.sh <version> [--upload]
#
# Needs a "Developer ID Application" certificate in the keychain and notarisation credentials
# stored once with:
#
#   xcrun notarytool store-credentials rrapps --apple-id <Apple ID> --team-id <team ID>
#
# CODESIGN_IDENTITY overrides the certificate (default: "Developer ID Application") and
# NOTARY_PROFILE the credentials profile (default: rrapps). The release workflow uses an
# App Store Connect API key instead of a profile: NOTARY_KEY (path to the .p8 file),
# NOTARY_KEY_ID and NOTARY_ISSUER.

set -eu

usage() {
    echo "usage: sh tools/rrapps/scripts/release-macos.sh <version> [--upload]" >&2
    exit 2
}

[ $# -ge 1 ] || usage
VERSION=${1#v}
UPLOAD=0
if [ $# -ge 2 ]; then
    [ "$2" = "--upload" ] || usage
    UPLOAD=1
fi
if ! echo "$VERSION" | grep -Eq '^[0-9]+\.[0-9]+\.[0-9]+$'; then
    echo "Version '$1' is not X.Y.Z or vX.Y.Z" >&2
    exit 2
fi

IDENTITY=${CODESIGN_IDENTITY:-Developer ID Application}
PROFILE=${NOTARY_PROFILE:-rrapps}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BUILD="$ROOT/build/macos-release"
DMG="$BUILD/rrapps-$VERSION-macos.dmg"

# notarytool with the API key when one is set, otherwise with the stored profile.
notary() {
    if [ -n "${NOTARY_KEY:-}" ]; then
        xcrun notarytool "$@" --key "$NOTARY_KEY" \
            --key-id "$NOTARY_KEY_ID" --issuer "$NOTARY_ISSUER"
    else
        xcrun notarytool "$@" --keychain-profile "$PROFILE"
    fi
}

# Check the certificate and the credentials before the build, not after it.
if ! security find-identity -v -p codesigning | grep -q "\"$IDENTITY"; then
    echo "No codesigning identity matching '$IDENTITY' in the keychain." >&2
    exit 1
fi
if ! CHECK=$(notary history 2>&1); then
    echo "$CHECK" >&2
    echo "The notarytool credentials do not work. For a profile, store them with:" >&2
    echo "  xcrun notarytool store-credentials $PROFILE --apple-id <Apple ID> --team-id <team ID>" >&2
    exit 1
fi

# Qt comes from cpp/'s setup, into $QT_ROOT or cpp/.qt/ where the presets look.
sh "$ROOT/../../cpp/scripts/setup.sh"

# The presets are in the tool's folder; the release workflow starts this script at the root.
cd "$ROOT"

# A separate build folder, so the Developer ID setting does not reach everyday builds.
cmake --preset macos -B "$BUILD" \
    "-DRRAPPS_VERSION=$VERSION" "-DRRAPPS_CODESIGN_IDENTITY=$IDENTITY"
cmake --build "$BUILD" --config Release
ctest --test-dir "$BUILD" -C Release --output-on-failure

rm -f "$DMG"
(cd "$BUILD" && cpack -C Release)
codesign --sign "$IDENTITY" --timestamp "$DMG"

# notarytool can exit with 0 for a rejected submission, so check the status it prints.
RESULT=$(notary submit "$DMG" --wait)
echo "$RESULT"
if ! echo "$RESULT" | grep -q "status: Accepted"; then
    ID=$(echo "$RESULT" | awk '/^ *id:/ { print $2; exit }')
    echo "Notarisation failed. Apple's log:" >&2
    notary log "$ID" >&2 || true
    exit 1
fi
xcrun stapler staple "$DMG"
spctl --assess --type open --context context:primary-signature --verbose "$DMG"

echo "Notarised disk image: $DMG"

if [ "$UPLOAD" = 1 ]; then
    gh release upload "rrapps/v$VERSION" "$DMG" --clobber
    echo "Attached to release rrapps/v$VERSION"
fi
