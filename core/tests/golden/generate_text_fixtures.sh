#!/usr/bin/env bash
# Regenerates core/tests/data/text/*.json from the ORIGINAL Java classes (needs a JDK; CI does not).
# Usage: JAVA_SRC=/path/to/AIChat/src/main ./generate_text_fixtures.sh
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
src="${JAVA_SRC:-/Users/rich/Development/Glowing Cat Projects/AIChat/src/main}"
pkg="$src/java/com/glowingcat/aichat"
work="$(mktemp -d "${KIROCREW_SCRATCH:-${TMPDIR:-/tmp}}/textgolden.XXXXXX")"
trap 'rm -rf "$work"' EXIT
javac -encoding UTF-8 -d "$work" -cp "$src/resources" \
  "$pkg/DiffApplier.java" "$pkg/EmojiReplacer.java" "$pkg/SymbolReplacer.java" "$pkg/ResourceText.java" \
  "$here/java/com/glowingcat/aichat/TextGolden.java"
java -Dfile.encoding=UTF-8 -Djava.awt.headless=true -cp "$work:$src/resources" com.glowingcat.aichat.TextGolden "$here/../data/text"
