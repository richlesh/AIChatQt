#!/usr/bin/env bash
# Regenerates core/tests/golden/html/expected/* from the ORIGINAL Java pipeline (needs a JDK + ~/.m2; CI does not).
# The case separator handling: a case is the text between "@@@ name" lines minus the final newline;
# a trailing blank line before the next separator is dropped too.
# Usage: JAVA_SRC=/path/to/AIChat/src/main ./generate_html_fixtures.sh
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
src="${JAVA_SRC:-/Users/rich/Development/Glowing Cat Projects/AIChat/src/main}"
pkg="$src/java/com/glowingcat/aichat"
m2="${M2:-$HOME/.m2/repository/org/commonmark}"
v="${COMMONMARK_VERSION:-0.24.0}"
cp="$m2/commonmark/$v/commonmark-$v.jar:$m2/commonmark-ext-gfm-tables/$v/commonmark-ext-gfm-tables-$v.jar:$m2/commonmark-ext-gfm-strikethrough/$v/commonmark-ext-gfm-strikethrough-$v.jar:$m2/commonmark-ext-task-list-items/$v/commonmark-ext-task-list-items-$v.jar:$m2/commonmark-ext-autolink/$v/commonmark-ext-autolink-$v.jar"
gs="$(ls "$HOME"/.m2/repository/com/google/code/gson/gson/*/gson-*.jar | grep -v sources | sort -V | tail -1)"
al="$(ls "$HOME"/.m2/repository/org/nibor/autolink/autolink/*/autolink-*.jar | grep -v sources | sort -V | tail -1)"
work="$(mktemp -d "${KIROCREW_SCRATCH:-${TMPDIR:-/tmp}}/htmlgolden.XXXXXX")"
trap 'rm -rf "$work"' EXIT
javac -encoding UTF-8 -d "$work" -cp "$cp:$al:$gs:$src/resources" \
  "$pkg/MarkdownExtras.java" "$pkg/EmojiReplacer.java" "$pkg/ResourceText.java" "$here/java/HtmlGolden.java"
java -Dfile.encoding=UTF-8 -Djava.awt.headless=true -cp "$work:$cp:$al:$gs:$src/resources" HtmlGolden "$here"
