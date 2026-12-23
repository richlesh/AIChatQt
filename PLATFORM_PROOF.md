# Stage 0 platform proof results

Checks per target: highlight.js, MathJax (SVG), Mermaid, QWebChannel echo. Source: GitHub Actions run
of `.github/workflows/platform-proof.yml` on `main` (2026-12-23), reports uploaded as artifacts.

| Target | Qt | Source | Result | TLS backend |
|--------|----|--------|--------|-------------|
| macOS arm64 | 6.12.1 (runner), 6.11.1 (local) | Homebrew `qt` | PASS | openssl |
| Linux x64 | 6.4.2 | Ubuntu 24.04 `qt6-webengine-dev` | PASS | openssl |
| Linux arm64 | 6.4.2 | Ubuntu 24.04 arm `qt6-webengine-dev` | PASS | openssl |
| Windows x64 | 6.8.3 | install-qt-action (`win64_msvc2022_64` + qtwebengine) | PASS | openssl |
| Windows arm64 | 6.8.3 (x64 build) | same x64 build, run on `windows-11-arm` under x64 emulation | PASS (emulated, not native) | schannel |

## Findings

1. **No native Windows arm64 WebEngine from Qt's prebuilt kits.** `aqt list-qt` shows no
   `qtwebengine` module for `win64_msvc2022_arm64_cross_compiled` in 6.8.3, 6.10.1 or 6.11.1, and
   no native arm64 kit is listed. A native build needs Qt built from source (long, unproven) or
   a different web view (WebView2). Interim: ship the x64 build to Windows arm64 (runs under
   emulation, proven here).
2. **Linux Qt is 6.4.2 on Ubuntu 24.04** (distro package), while macOS and Windows use 6.8 to
   6.12. Code must build on Qt 6.4. Alternative: `linux_gcc_arm64` and x64 kits via
   install-qt-action include qtwebengine (aqt lists it for arm64 at 6.8.3).
3. **TLS backend differs by build**: Schannel appeared on the emulated Windows 11 run, OpenSSL
   on Windows Server x64 and elsewhere. The TrustStore code must be tested under both (custom
   CA sets via `QSslConfiguration` work with either, but check).
4. The Chromium sandbox needs `--no-sandbox` in CI containers and inside the Kiro agent sandbox.
   Shipped builds keep the sandbox on.
