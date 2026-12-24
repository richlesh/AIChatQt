#!/bin/bash
# Sign a deployed AIChatQt.app inside-out with the hardened runtime.
# Usage: sign-bundle.sh <App.app> <identity | -> [--timestamp]
# Identity "-" is an ad-hoc signature (local checks, unsigned CI builds).
# Any codesign failure fails the script (no "|| true").
set -euo pipefail

APP="$1"
IDENTITY="$2"
TS="${3:-}"
HERE="$(cd "$(dirname "$0")" && pwd)"
TSFLAG=()
if [ "$TS" = "--timestamp" ]; then TSFLAG=(--timestamp); fi

sign() { # sign <entitlements|""> <path>
  local ent="$1" path="$2"
  if [ -n "$ent" ]; then
    codesign --force --options runtime ${TSFLAG[@]+"${TSFLAG[@]}"} --entitlements "$ent" --sign "$IDENTITY" "$path"
  else
    codesign --force --options runtime ${TSFLAG[@]+"${TSFLAG[@]}"} --sign "$IDENTITY" "$path"
  fi
}

FW="$APP/Contents/Frameworks"
PLUGINS="$APP/Contents/PlugIns"
HELPER="$FW/QtWebEngineCore.framework/Helpers/QtWebEngineProcess.app"

if [ ! -d "$HELPER" ]; then
  echo "ERROR: $HELPER not found; WebEngine was not deployed" >&2
  exit 1
fi

# 0. macdeployqt can leave stray entries next to the real version in a framework's Versions/
#    directory (seen: an empty QtWebEngineCore.framework/Versions/Resources). codesign then
#    reports "embedded framework contains modified or invalid version". Keep only real
#    version directories and the Current symlink.
for fw in "$FW"/*.framework; do
  [ -d "$fw/Versions" ] || continue
  for entry in "$fw/Versions"/*; do
    name="$(basename "$entry")"
    [ "$name" = Current ] && continue
    if [ -d "$entry" ] && [ ! -L "$entry" ] && [ -z "$(ls -A "$entry")" ]; then
      echo "Removing stray empty $entry"
      rmdir "$entry"
    fi
  done
done

# 1. Loose dylibs and plugins (innermost first).
while IFS= read -r -d '' f; do sign "" "$f"; done < <(find "$FW" "$PLUGINS" -type f \( -name '*.dylib' -o -name '*.so' \) -print0)

# 2. The WebEngine helper app, with the JIT entitlements Chromium needs. It lives inside
#    QtWebEngineCore.framework, so it must be signed before that framework.
sign "$HERE/entitlements-webengine.plist" "$HELPER"

# 3. Framework bundles.
for fw in "$FW"/*.framework; do
  [ -d "$fw" ] || continue
  sign "" "$fw"
done

# 4. The app itself, last.
sign "$HERE/entitlements.plist" "$APP"

codesign --verify --deep --strict --verbose=2 "$APP"
echo "Signed $APP with identity '$IDENTITY'"
