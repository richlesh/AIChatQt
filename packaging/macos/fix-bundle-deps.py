#!/usr/bin/env python3
"""Make a macdeployqt'ed AIChatQt.app self-contained.

Homebrew's split Qt packages leave two kinds of dependencies that macdeployqt does not
rewrite for the QtWebEngineProcess helper: absolute /opt/homebrew (or /usr/local) paths and
@executable_path/../Frameworks paths that are wrong when the loader is the helper app.
Every Mach-O under Contents/ is rewritten to a @loader_path-relative path into
Contents/Frameworks. Fails (exit 1) when a dependency has no bundled copy.

Usage: fix-bundle-deps.py <App.app>
"""
import os
import subprocess
import sys

app = os.path.abspath(sys.argv[1])
frameworks = os.path.join(app, "Contents", "Frameworks")


def is_macho(path):
    try:
        with open(path, "rb") as f:
            return f.read(4) in (b"\xcf\xfa\xed\xfe", b"\xce\xfa\xed\xfe", b"\xca\xfe\xba\xbe")
    except OSError:
        return False


def deps_of(path):
    out = subprocess.run(["otool", "-L", path], capture_output=True, text=True, check=True).stdout
    lines = out.splitlines()[1:]
    return [ln.strip().split(" (")[0] for ln in lines]


def bundled_relpath(dep):
    """Path under Contents/Frameworks that satisfies dep, or None if dep needs no change."""
    if dep.startswith("@executable_path/../Frameworks/"):
        return dep[len("@executable_path/../Frameworks/"):]
    if dep.startswith("/opt/homebrew/") or dep.startswith("/usr/local/"):
        marker = ".framework/"
        if marker in dep:
            head = dep[: dep.index(marker)]
            name = head.rsplit("/", 1)[1]
            return name + dep[dep.index(marker):]
        return os.path.basename(dep)
    return None


files = []
for root, dirs, names in os.walk(os.path.join(app, "Contents")):
    for n in names:
        p = os.path.join(root, n)
        if not os.path.islink(p) and is_macho(p):
            files.append(p)

errors = 0
changed = 0
for f in files:
    own_id = None
    if f.endswith(".dylib") or ".framework/" in f:
        out = subprocess.run(["otool", "-D", f], capture_output=True, text=True).stdout.splitlines()
        own_id = out[1].strip() if len(out) > 1 else None
    rel_to_fw = os.path.relpath(frameworks, os.path.dirname(f))
    for dep in deps_of(f):
        if dep == own_id:
            continue
        rel = bundled_relpath(dep)
        if rel is None:
            continue
        if not os.path.exists(os.path.join(frameworks, rel)):
            print(f"ERROR: {f}: dependency {dep} has no bundled copy ({rel})", file=sys.stderr)
            errors += 1
            continue
        new = f"@loader_path/{rel_to_fw}/{rel}"
        subprocess.run(["install_name_tool", "-change", dep, new, f], check=True,
                       stderr=subprocess.DEVNULL)
        changed += 1

print(f"fix-bundle-deps: {changed} references rewritten in {len(files)} Mach-O files, {errors} errors")
sys.exit(1 if errors else 0)
