#!/usr/bin/env python3
"""Fail if a bundled asset or fetched dependency version differs from THIRD_PARTY_NOTICES.md.

Usage: python3 tools/check_notices.py   (run from anywhere; paths are relative to the repo root)
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
NOTICES = (ROOT / "THIRD_PARTY_NOTICES.md").read_text(encoding="utf-8")
WEB = ROOT / "core" / "resources" / "web"


def read(path):
    return path.read_text(encoding="utf-8", errors="replace")


def first(pattern, text):
    m = re.search(pattern, text)
    return m.group(1) if m else None


found = {
    "highlight.js": first(r"Highlight\.js v([0-9][0-9.]*)", read(WEB / "highlight.min.js")[:2000]),
    "MathJax": first(r'VERSION="([0-9][0-9.]*)",\w+\.LOCALES', read(WEB / "tex-svg.js")),
    "Mermaid": first(r'version:"([0-9][0-9.]*)"', read(WEB / "mermaid.min.js")),
    "DOMPurify": first(r"@license DOMPurify ([0-9][0-9.]*)", read(WEB / "mermaid.min.js")),
    "yaml-cpp": first(r"yaml-cpp\.git GIT_TAG ([^\s)]+)", read(ROOT / "core" / "CMakeLists.txt")),
    "cmark-gfm": first(r"cmark-gfm\.git GIT_TAG ([^\s)]+)", read(ROOT / "core" / "CMakeLists.txt")),
}

errors = []
for name, version in found.items():
    if version is None:
        errors.append(f"{name}: could not read the version (header format changed?)")
        continue
    row = next((line for line in NOTICES.splitlines() if line.startswith(f"| {name} ")), "")
    if f"| {version} " not in row and f"| {version} (" not in row:
        errors.append(f"{name}: {version} in the repository, but THIRD_PARTY_NOTICES.md says: {row or 'no row'}")

# resources/web must carry the same JS as core/resources/web
for fname in ("highlight.min.js", "mermaid.min.js", "tex-svg.js"):
    a, b = WEB / fname, ROOT / "resources" / "web" / fname
    if b.exists() and a.read_bytes() != b.read_bytes():
        errors.append(f"{fname}: resources/web differs from core/resources/web")

if errors:
    print("THIRD_PARTY_NOTICES.md is out of date:")
    for e in errors:
        print("  -", e)
    sys.exit(1)
print("notices ok: " + ", ".join(f"{k} {v}" for k, v in found.items()))
