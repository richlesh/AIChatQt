#!/bin/bash
# Build the .deb and .rpm for AIChatQt from an already built binary.
# Usage: package.sh <version> <x64|arm64> <path-to-AIChatQt-binary> <output-dir>
set -euo pipefail
VERSION="$1"; ARCH="$2"; BIN="$(cd "$(dirname "$3")" && pwd)/$(basename "$3")"; OUT="$4"
HERE="$(cd "$(dirname "$0")" && pwd)"
ICON="$HERE/../icons/aichatqt_256.png"
if [ "$ARCH" = arm64 ]; then DEB_ARCH=arm64; RPM_ARCH=aarch64; else DEB_ARCH=amd64; RPM_ARCH=x86_64; fi
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"

stage() { # stage <root>
  install -Dm755 "$BIN" "$1/usr/bin/AIChatQt"
  install -Dm644 "$HERE/aichatqt.desktop" "$1/usr/share/applications/aichatqt.desktop"
  install -Dm644 "$ICON" "$1/usr/share/icons/hicolor/256x256/apps/aichatqt.png"
}

# ---- deb ----
PKG="$WORK/aichatqt_${VERSION}_${DEB_ARCH}"
stage "$PKG"
mkdir -p "$PKG/DEBIAN"
# Library dependencies from the binary itself (handles Ubuntu's t64 package names),
# plus the packages Qt loads at run time and ldd cannot see.
# dpkg-shlibdeps needs a debian/control with a source and a binary stanza.
mkdir -p "$WORK/debian"
printf 'Source: aichatqt\n\nPackage: aichatqt\nArchitecture: any\n' > "$WORK/debian/control"
SHLIBS="$(cd "$WORK" && dpkg-shlibdeps -O -e"$BIN" | sed -n 's/^shlibs:Depends=//p')" || {
  echo "::error::dpkg-shlibdeps failed for $BIN" >&2; exit 1; }
[ -n "$SHLIBS" ] || { echo "::error::dpkg-shlibdeps found no library dependencies" >&2; exit 1; }
DEPENDS="${SHLIBS:+$SHLIBS, }libqt6webenginecore6-bin, libqt6webchannel6, libqt6positioning6"
sed -e "s/@VERSION@/$VERSION/" -e "s/@DEB_ARCH@/$DEB_ARCH/" -e "s/@DEPENDS@/$DEPENDS/" \
  "$HERE/control.in" > "$PKG/DEBIAN/control"
cat "$PKG/DEBIAN/control"
dpkg-deb --build --root-owner-group "$PKG" "$OUT/aichatqt_${VERSION}_${DEB_ARCH}.deb"

# ---- rpm ----
mkdir -p "$WORK"/rpmbuild/{BUILD,RPMS,SOURCES,SPECS,SRPMS}
BR="$WORK/rpmbuild/BUILDROOT/aichatqt-${VERSION}-1.${RPM_ARCH}"
stage "$BR"
sed -e "s/@VERSION@/$VERSION/" "$HERE/aichatqt.spec.in" > "$WORK/rpmbuild/SPECS/aichatqt.spec"
rpmbuild --define "_topdir $WORK/rpmbuild" --define "_build_id_links none" --target "$RPM_ARCH" \
  -bb "$WORK/rpmbuild/SPECS/aichatqt.spec"
find "$WORK/rpmbuild/RPMS" -name '*.rpm' -exec mv {} "$OUT/" \;
ls -l "$OUT"
