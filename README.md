# AIChatQt

C++20 / Qt 6 port of AIChat (the Glowing Cat reusable AI chat panel). See `PLAN.md`.

Targets: Linux x64/arm64, macOS arm64, Windows x64/arm64. AGPL-3.0-or-later.

## Status

Stages 0-5 done: WebEngine proof, core library (clients, tools, agent, RAG), chat model/renderer/session,
the Qt UI (`aichat-ui`: panel, preferences and generic-vendor dialogs), and embedding support (install
package, `AIChatQt::core` / `AIChatQt::ui` targets, `examples/minimal-host`, CI). See [EMBEDDING.md](EMBEDDING.md)
for how to use it from another app, [PLAN.md](PLAN.md) and [PARITY.md](PARITY.md).

## Stage 0 status

`webengine-proof` checks QtWebEngine + QWebChannel + highlight.js + MathJax + Mermaid:

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$(brew --prefix qt)"
cmake --build build
./build/webengine-proof --selftest      # prints a JSON report, exit 0 = all checks pass
```

Results per target are in `PLATFORM_PROOF.md`; CI on `main` runs the proof on all targets.
