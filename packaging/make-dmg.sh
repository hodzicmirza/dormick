#!/bin/bash
# Makes the macOS disk image: Dormick.app and a shortcut to Applications.
# Usage: packaging/make-dmg.sh PATH_TO_dormick.app OUTPUT.dmg
set -euo pipefail
APP=$1 OUT=$2
STAGE=$(mktemp -d)
trap 'rm -rf "$STAGE"' EXIT

cp -R "$APP" "$STAGE/Dormick.app"
ln -s /Applications "$STAGE/Applications"
# A signature without a paid certificate. Without it macOS says the app is "damaged".
codesign --force --deep --sign - "$STAGE/Dormick.app"
codesign --verify --deep --strict "$STAGE/Dormick.app"

# hdiutil sometimes reports "Resource busy" on build machines; then we try again.
for i in 1 2 3 4 5; do
  hdiutil create -volname Dormick -srcfolder "$STAGE" -format UDZO -ov "$OUT" && exit 0
  sleep 3
done
exit 1
