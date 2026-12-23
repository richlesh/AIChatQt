#!/usr/bin/env bash
# Regenerates core/tests/data/rag/golden.json from the ORIGINAL Java classes (needs a JDK; CI does not).
# Usage: JAVA_SRC=/path/to/AIChat/src/main ./generate_rag_fixtures.sh
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
src="${JAVA_SRC:-/Users/rich/Development/Glowing Cat Projects/AIChat/src/main}"
# DocumentRetriever drags in GenericVendorConfig/AIChatPreferences, which need snakeyaml and gson.
libs="${EXTRA_CP:-$HOME/.m2/repository/org/yaml/snakeyaml/2.2/snakeyaml-2.2.jar:$HOME/.m2/repository/com/google/code/gson/gson/2.10.1/gson-2.10.1.jar}"
work="$(mktemp -d "${KIROCREW_SCRATCH:-${TMPDIR:-/tmp}}/raggolden.XXXXXX")"
trap 'rm -rf "$work"' EXIT
javac -encoding UTF-8 -d "$work" -sourcepath "$src/java" -cp "$src/resources:$libs" \
  "$here/java/com/glowingcat/aichat/RagGolden.java"
java -Dfile.encoding=UTF-8 -Djava.awt.headless=true -cp "$work:$here/../../data/rag:$src/resources:$libs" \
  com.glowingcat.aichat.RagGolden "$here/../../data/rag/golden.json"
