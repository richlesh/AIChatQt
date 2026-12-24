#!/usr/bin/env python3
"""Convert the Java AIChatMessages*.properties bundles to Qt Linguist .ts files.

Usage: properties_to_ts.py <properties-dir> <out-dir>

Context is 'AIChat'; the source text is the English value (AIChatMessages.properties) with
placeholders converted to Qt style:
  MessageFormat {0},{1}  -> %1,%2
  String.format %,d / %s -> %1,%2,... in order
MessageFormat apostrophe rules: a doubled '' is one apostrophe; a lone ' is kept as a literal
apostrophe (Java would start a quoted section and swallow text, which is a bug in the source
bundles, e.g. French "L'indexation ... {0}"; the Qt port renders them as intended).
Keys that share an English text but differ in a translation get the key as <extracomment> and
the disambiguation 'key' is not used: the converter fails instead, so conflicts are visible.
"""
import re
import sys
from pathlib import Path
from xml.sax.saxutils import escape

LANGS = ["de", "fr", "it", "ja", "es", "zh"]
CONTEXT = "AIChat"


def parse_properties(path: Path) -> dict:
    """java.util.Properties.load semantics (ISO-8859-1 file with \\uXXXX escapes; UTF-8 also tolerated)."""
    raw = path.read_bytes()
    try:
        text = raw.decode("utf-8")
    except UnicodeDecodeError:
        text = raw.decode("latin-1")
    out = {}
    lines = text.splitlines()
    i = 0
    while i < len(lines):
        line = lines[i].lstrip(" \t\f")
        i += 1
        if not line or line[0] in "#!":
            continue
        while True:  # continuation lines
            bs = len(line) - len(line.rstrip("\\"))
            if bs % 2 == 1 and i < len(lines):
                line = line[:-1] + lines[i].lstrip(" \t\f")
                i += 1
            else:
                break
        m = re.match(r"((?:\\.|[^=:\s\\])*)[ \t\f]*[=:]?[ \t\f]*(.*)$", line, re.S)
        key, value = unescape(m.group(1)), unescape(m.group(2))
        out[key] = value
    return out


def unescape(s: str) -> str:
    res = []
    i = 0
    while i < len(s):
        c = s[i]
        if c != "\\":
            res.append(c)
            i += 1
            continue
        i += 1
        if i >= len(s):
            break
        c = s[i]
        i += 1
        if c == "u":
            res.append(chr(int(s[i:i + 4], 16)))
            i += 4
        else:
            res.append({"n": "\n", "t": "\t", "r": "\r", "f": "\f"}.get(c, c))
    return "".join(res)


def to_qt(value: str) -> str:
    """MessageFormat / String.format text -> Qt %n text."""
    if "%" in value:
        n = [0]

        def fmt(_m):
            n[0] += 1
            return "%" + str(n[0])
        value = re.sub(r"%,?[ds]", fmt, value)
    value = re.sub(r"\{(\d+)\}", lambda m: "%" + str(int(m.group(1)) + 1), value)
    return value.replace("''", "'")


def main() -> int:
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    src, dst = Path(sys.argv[1]), Path(sys.argv[2])
    dst.mkdir(parents=True, exist_ok=True)
    base = parse_properties(src / "AIChatMessages.properties")
    status = 0
    for lang in LANGS:
        tr = parse_properties(src / f"AIChatMessages_{lang}.properties")
        seen = {}
        msgs = []
        for key, en in base.items():
            source = to_qt(en)
            if key not in tr:
                continue  # Java falls back to the English text
            translation = to_qt(tr[key])
            if source in seen and seen[source] != translation:
                print(f"conflict {lang}: {key!r}: {source!r}: {seen[source]!r} vs {translation!r}", file=sys.stderr)
                status = 1
            seen[source] = translation
            msgs.append((key, source, translation))
        done = set()
        lines = ['<?xml version="1.0" encoding="utf-8"?>', "<!DOCTYPE TS>",
                 f'<TS version="2.1" language="{lang}" sourcelanguage="en">', "<context>", f"    <name>{CONTEXT}</name>"]
        for key, source, translation in msgs:
            if source in done:
                continue  # same text under several keys: one message
            done.add(source)
            lines += ["    <message>", f"        <extracomment>{escape(key)}</extracomment>",
                      f"        <source>{escape(source)}</source>",
                      f"        <translation>{escape(translation)}</translation>", "    </message>"]
        lines += ["</context>", "</TS>", ""]
        (dst / f"aichat_{lang}.ts").write_text("\n".join(lines), encoding="utf-8")
        print(f"aichat_{lang}.ts: {len(done)} messages")
    return status


if __name__ == "__main__":
    sys.exit(main())
