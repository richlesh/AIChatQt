# Stage 0 platform proof results

| Target | Qt | Source | Result | Notes |
|--------|----|--------|--------|-------|
| macOS arm64 | 6.11.1 | Homebrew `qt` (includes qtwebengine) | PASS (local, 2026-12-23) | highlight, MathJax, Mermaid, bridge echo all true. Needed `QTWEBENGINE_CHROMIUM_FLAGS=--no-sandbox` only inside the Kiro agent sandbox (renderer was killed without it). TLS backend: OpenSSL. |
| Linux x64 | - | distro `qt6-webengine-dev` (ubuntu-24.04) | NOT RUN | workflow written, needs GitHub repo |
| Linux arm64 | - | distro `qt6-webengine-dev` (ubuntu-24.04-arm) | NOT RUN | same |
| Windows x64 | 6.8.3 | install-qt-action | NOT RUN | same |
| Windows arm64 | 6.8.3 | install-qt-action cross-compiled kit | NOT RUN | unknown whether kit has qtwebengine |
