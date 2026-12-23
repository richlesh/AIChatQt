# AIChatQt

C++20 / Qt 6 port of AIChat (the Glowing Cat reusable AI chat panel). See `PLAN.md`.

Targets: Linux x64/arm64, macOS arm64, Windows x64/arm64. AGPL-3.0-or-later.

## Stage 0 status

`webengine-proof` checks QtWebEngine + QWebChannel + highlight.js + MathJax + Mermaid:

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$(brew --prefix qt)"
cmake --build build
./build/webengine-proof --selftest      # prints a JSON report, exit 0 = all checks pass
```

Results per target are in `PLATFORM_PROOF.md`; CI on `main` runs the proof on all targets.
