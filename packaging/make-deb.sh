#!/bin/bash
# Makes the Linux package with the desktop app (only the app, without the server).
# Usage: packaging/make-deb.sh PATH_TO_dormick VERSION OUTPUT.deb
set -euo pipefail
BIN=$1 VERSION=$2 OUT=$3
ROOT=$(cd "$(dirname "$0")/.." && pwd)
PKG=$(mktemp -d)
trap 'rm -rf "$PKG"' EXIT
chmod 755 "$PKG"

install -Dm755 "$BIN" "$PKG/usr/bin/dormick"
strip "$PKG/usr/bin/dormick"
install -Dm644 "$ROOT/packaging/dormick.desktop" "$PKG/usr/share/applications/dormick.desktop"
install -Dm644 "$ROOT/client/assets/icon.png" "$PKG/usr/share/icons/hicolor/512x512/apps/dormick.png"
install -d "$PKG/usr/share/doc/dormick"
cat "$ROOT/client/assets/LICENSE-NotoSans.txt" "$ROOT/client/assets/LICENSE-FontAwesome.txt" \
  > "$PKG/usr/share/doc/dormick/copyright"

# The X11 libraries are opened by GLFW while the app runs, so they are listed by hand.
install -d "$PKG/DEBIAN"
cat > "$PKG/DEBIAN/control" <<CONTROL
Package: dormick
Version: $VERSION
Architecture: amd64
Maintainer: Dormick <https://github.com/hodzicmirza/dormick>
Section: sound
Priority: optional
Installed-Size: $(du -sk "$PKG/usr" | cut -f1)
Depends: libc6 (>= 2.35), libstdc++6, libssl3, libopus0, libportaudio2, libgl1, libx11-6, libxrandr2, libxinerama1, libxcursor1, libxi6, ca-certificates
Homepage: https://github.com/hodzicmirza/dormick
Description: Voice chat with channels
 Desktop app for Dormick: talk with your friends in voice channels.
 Everybody in a channel is played equally loud, whatever microphone they have.
CONTROL

dpkg-deb --root-owner-group --build "$PKG" "$OUT"
