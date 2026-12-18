#!/usr/bin/env bash
# arm64 の deb を作る。ビルドは arm64 の Debian コンテナの中で行う(Docker が必要)。
# 使い方: scripts/build-deb.sh   → dist/nova-patrol_<version>-1_arm64.deb
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
NAME="nova-patrol"
VERSION="$(sed -n 's/.*"version": *"\([^"]*\)".*/\1/p' "$ROOT/app-builder.json" | head -n1)"
WORK="$ROOT/build"
PKG="$WORK/pkg"

mkdir -p "$WORK" "$ROOT/dist"
rm -rf "$PKG"

docker run --rm --platform linux/arm64 -v "$ROOT":/src -w /src debian:bookworm-slim bash -c '
  set -e
  apt-get update -qq >/dev/null
  apt-get install -y -qq gcc make libc6-dev >/dev/null
  make device CC=gcc CFLAGS="-O2 -std=c11"
  mkdir -p build
  mv nova-patrol build/nova-patrol-arm64
'

install -d "$PKG/DEBIAN" "$PKG/usr/bin" "$PKG/usr/share/APPLaunch/applications" "$PKG/usr/share/APPLaunch/share/images"
install -m 0755 "$WORK/nova-patrol-arm64" "$PKG/usr/bin/$NAME"
install -d "$PKG/usr/share/nova-patrol/sounds"
for f in "$ROOT"/assets/sounds/*.wav "$ROOT"/assets/voice/*.wav "$ROOT"/assets/music/*.wav; do install -m 0644 "$f" "$PKG/usr/share/nova-patrol/sounds/"; done
install -m 0644 "$ROOT/assets/icon.png" "$PKG/usr/share/APPLaunch/share/images/$NAME.png"
# ライセンス表記(Debian の copyright の形): このゲームは MIT、日本語の表示に美咲フォントを埋め込んでいる
install -d "$PKG/usr/share/doc/$NAME"
{
  cat "$ROOT/LICENSE"
  printf '\n----------------------------------------------------------------------\n\n'
  cat "$ROOT/assets/font/misaki-LICENSE.txt"
  printf '\n----------------------------------------------------------------------\n\n'
  printf 'stb_truetype.h (public domain / MIT, Sean Barrett) is used to draw text with the system font\n'
  printf 'Noto Sans CJK (SIL Open Font License, installed by the fonts-noto-cjk package; not bundled).\n'
} > "$PKG/usr/share/doc/$NAME/copyright"
chmod 0644 "$PKG/usr/share/doc/$NAME/copyright"
cat > "$PKG/usr/share/APPLaunch/applications/$NAME.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=Nova Patrol
Comment=Turn-based command-style 3D space game
Exec=/usr/bin/$NAME
Icon=share/images/$NAME.png
Terminal=false
Categories=Game;
StartupNotify=false
EOF
cat > "$PKG/DEBIAN/control" <<EOF
Package: $NAME
Version: $VERSION-1
Section: games
Priority: optional
Architecture: arm64
Depends: libc6, pipewire-bin | alsa-utils, fonts-noto-cjk
Maintainer: lafine1211 <lafine1211@users.noreply.github.com>
Description: Nova Patrol, a turn-based command-style 3D space game
 Plan a route across a galaxy and fight raiders by typing commands.
 Draws straight to the framebuffer; no network access.
EOF

dpkg-deb --root-owner-group --build "$PKG" "$ROOT/dist/${NAME}_${VERSION}-1_arm64.deb"
echo "作成: dist/${NAME}_${VERSION}-1_arm64.deb"
