# AIChatQt: Plan

C++20 / Qt 6 port of `AIChat` (Java 21, Swing + JavaFX WebView, v1.13.8, ~8,500 lines in
`com.glowingcat.aichat`). It replaces the earlier Rust/Slint plan (folder renamed from
`AIChatRust`).

Targets: Linux x64 and arm64, macOS arm64, Windows x64 and arm64.
License: AGPL-3.0-or-later (confirm). Qt used under LGPLv3, dynamically linked.
Status: PLAN ONLY. Nothing built. Commits stay local; no pushes.

Decisions made with the owner:
- WebEngine is bundled with the app on every target (accepted ~150 MB cost).
- Java keystores (the Generic vendor's `TrustStore`) are supported, see D5.
- Build, packaging and signing workflows are reused from Joshua (Qt 6, CMake), see section 4.

## 1. What AIChat is (from the source)

A reusable chat panel embedded by Java apps (PurplePlatypus, LayoutLynx) as a git
submodule. A host supplies a `DocumentEditor`, system prompt, content type, `ChatColors`,
optional context providers, a `DocumentRetriever` (RAG over the host's docs) and a
"prompt nag" callback (registration reminder every 10th message). `AIChatPanel`
(2,053 lines) does the rest.

Parity checklist (becomes `PARITY.md`, one tracked row each):

| # | Area | Java source | Behavior |
|---|------|-------------|----------|
| 1 | Vendors | `VendorRegistry`, `ai_vendors.yml`, `LLMClientFactory` | 18 vendors: 15 OpenAI-compatible, native Anthropic, Generic OpenAI API (custom endpoint), Generic (YAML). Default OpenAI / gpt-4o. |
| 2 | OpenAI client | `OpenAIClient` | Chat, model listing, tool calls, tool-unsupported detection. |
| 3 | Anthropic client | `AnthropicClient` | Native API, tool use, up to 128,000 output tokens. |
| 4 | Generic YAML vendor | `GenericVendorConfig`, `GenericClient`, `GenericVendorDialog`, `generic_vendor.yml`, `config/*.yml` | `${AUTH_TOKEN} ${MODEL} ${PROMPT} ${MESSAGES} ${MESSAGES_NO_SYSTEM} ${SYSTEM_PROMPT} ${GUID}`; single-shot / multi-turn; `Response.ContentPath`; Models; Embedding; Auth token exchange with cache; TrustStore. Example configs copied to `~/Desktop/AI Config Examples`. Plain chat only. |
| 5 | Agent loop | `AIChatPanel`, `AgentTools`, `AgentMessage` | 25-step cap; `web_search` (Brave, Tavily), `web_fetch` (30,000 chars), `list_directory` (500), `read_file` (60,000), `write_file` (asks), `run_command` (asks, 120 s, 20,000 chars). Allow / Always / Deny cards. |
| 6 | Sandbox | `AgentTools`, `ConfigPaths` | Working folder only; `..` and symlink escapes refused; `~/.config/glowingcat`, `~/.ssh`, `~/.aws`, `~/.gnupg`, `~/Library/Keychains` always refused. Set Directory. |
| 7 | Document edits | `DiffApplier`, `DocumentEditor`, `RichTextSelection` | Unified-diff proposals with per-change preview (+n/-m), Accept / Reject, Diff Error; full replacement applies at once; scoped requests. |
| 8 | Rendering | `MarkdownExtras`, `WebViewHelper`, `WebResources`, css/js | CommonMark + GFM tables, strike, task lists, autolink; highlight.js (+ cpusim64 and codegen grammars, GlowingCat themes); MathJax (`$`, `$$`, `\(`, `\[`); Mermaid; emoji shortcodes; `~sub~` `^sup^`; GitHub callouts; code blocks > 15 lines collapsed; copy buttons; lightbox with save; light/dark. |
| 9 | Fallback view | `AIChatPanel` | Plain-text view if the web view cannot start. |
| 10 | Text replacers | `EmojiReplacer`, `SymbolReplacer` | Shortcodes and symbols. |
| 11 | RAG | `DocumentRetriever`, `EmbeddingClient`, `EmbeddingIndex`, `KeywordIndex`, `DocumentChunk` | Index host docs once, cached; per-vendor embeddings with auto-pick of another server model; BM25 fallback with one-time notices (Ollama `nomic-embed-text` hint); rebuilt on app update. |
| 12 | Preferences | `AIChatPreferences`, `AIChatPreferencesDialog` | `~/.config/glowingcat/ai-settings.json` (vendor, model, key, endpoint, search provider and per-provider keys, fonts, 4 colors); model list fetched 0.5 s after key typing; Get API key link. |
| 13 | Config files | `ConfigPaths` | `~/.config/glowingcat/` mode 700, files 600; legacy `~/.glowingcat-ai-settings.json` migration. |
| 14 | Debug dumps | `AIChatPanel` | `glowingcat-ai-system-prompt.md`, `-prompt.md`, `-response.md`. |
| 15 | Status line | `AIChatPanel` | `Document: N bytes`, `System: N  RAG: N`, `Folder: ...`, truncation label at 20,000. |
| 16 | Input UX | `AIChatPanel` | Enter sends, Shift+Enter newline, Send, Clear (new GUID), Thinking... with cancel. |
| 17 | i18n | `AIChatMessages*.properties` | en, de, fr, it, ja, es, zh. |
| 18 | Misc | `BrowserLauncher`, `LightboxSaver`, `ChatColors` | Open links; save images/diagrams; colors from host. |

## 2. Key decisions

**D1. Chat view = `QWebEngineView`.** It loads the existing `ai_chat.css`,
`ai_chat_dark.css`, `highlight.min.js`, `tex-svg.js`, `mermaid.min.js`, `lightbox.js`,
`emoji.css`, `symbols.css` and the highlight themes unchanged, from Qt resources. The Java
`ChatBridge` (accept/reject, copy, save image, tool decision, cancel, open link,
code-block expand state) becomes a `QWebChannel` object. The fallback view (row 9) is a
`QTextBrowser`, used if WebEngine fails to initialize or is missing at runtime.

**D2. WebEngine availability per target (biggest risk, verified in Stage 0). WebEngine is
bundled with the app.**
Qt WebEngine does not ship for every Qt binary on every platform:
- macOS arm64, Windows x64: supported.
- Windows arm64: supported only in recent Qt 6 releases (verify the exact minimum version
  and MSVC arm64 toolchain; may need a build from the Qt installer's arm64 kit).
- Linux arm64: not in every official installer; distro packages (`qt6-webengine-dev`) or a
  self-built Qt are the likely routes. Linux x64 is the same via distro or installer.
STAGE 0 RESULT (see `PLATFORM_PROOF.md`): WebEngine works on Linux x64/arm64, macOS arm64
and Windows x64. Qt's prebuilt Windows arm64 kits have no WebEngine; interim plan is to ship
the x64 build to Windows arm64 (runs under emulation, proven), with a native option later
(WebView2 behind the `ChatView` interface, or Qt built from source).
Original Stage 0 intent: Stage 0 builds a hello-world WebEngine + QWebChannel app on all five targets and records
the exact Qt version and source per target. Starting points from Joshua's workflows: Windows
uses `jurplel/install-qt-action@v4` with Qt 6.8.3, arch `win64_msvc2022_64` (x64) and
`win64_msvc2022_arm64_cross_compiled` (arm64, built on the x64 runner, so not runnable
there); add `modules: qtwebengine qtwebchannel qtpositioning` and confirm the arm64
cross-compiled kit offers qtwebengine. macOS uses Homebrew `qt@6` on `macos-15` (check that
it includes QtWebEngine). Linux there uses distro `qt6-base-dev` on `ubuntu-22.04`, whose
Qt (6.2) is too old for this; use `ubuntu-24.04` / `ubuntu-24.04-arm` with
`qt6-webengine-dev`, or install-qt-action's Linux kits (including `linux_gcc_arm64`). Gate: pick one Qt 6 LTS (target 6.8 or newer)
that works on all five, or record the targets that need the fallback view.
If a target cannot have WebEngine, its fallback is `QTextBrowser` with server-side HTML
(`cmark-gfm` output, no highlight/MathJax/Mermaid), which matches row 9 behavior.

**D3. Shape.** CMake project, C++20:
- `aichat-core` (static library, QtCore + QtNetwork only, no GUI): vendors, clients, agent
  loop, tools, diff, RAG, preferences, Generic YAML. Unit-testable headless.
- `aichat-ui` (Qt Widgets + WebEngineWidgets): `AIChatPanel` (a `QWidget`), dialogs,
  `ChatBridge`.
- `aichat-app`: standalone host (simple editor + panel); test bed.
- `aichat-cli`: headless chat and tool harness.
Host apps embed `aichat-ui` through an abstract `DocumentEditor` and builder, mirroring
the Java `AIChatPanel.builder()`. The Java apps cannot load this; only C++/Qt hosts can.

**D4. Compatibility.** Same `~/.config/glowingcat/ai-settings.json`, `generic.yml`, same
field names, so Java and C++ apps share settings. On Windows the config path is still
`%USERPROFILE%\.config\glowingcat` (what the Java code resolves via `user.home`).
Owner-only permissions: POSIX modes on Linux/macOS; on Windows set a protected DACL for
the current user (Java silently skips this on non-POSIX; parity or better).

**D5. Networking and Java keystores.** `QNetworkAccessManager` (Qt Network; TLS backend is
Schannel on Windows, SecureTransport on macOS, OpenSSL on Linux; check availability per
Qt build in Stage 0). Requests run on worker threads or async signals; cancel aborts the
reply. No streaming (Java has none).

Java `TrustStore` support (`GenericVendorConfig.applyTrustStore`): the YAML keys are
`Path` (leading `~` expanded), `Password`, `Type` (default `JKS`). Java sets
`javax.net.ssl.trustStore*`, which REPLACES the JVM's default trusted roots, applies only
if the file exists, silently ignores errors, and needs a restart. The C++ port reads the
same YAML and does the same: on success `QSslConfiguration::setCaCertificates()` with only
the store's certificates, applied at startup (and, as an improvement, on config save).
Reading the stores:
- `JKS` (and `JCEKS`): small hand-written parser. Layout is magic `0xFEEDFEED` (JCEKS
  `0xCECECECE`), version, entry count, then entries; tag 2 = trusted certificate (alias,
  timestamp, cert type, DER bytes), which needs no decryption. Private-key entries (tag 1)
  are skipped, since the store is only used for trust. Verify the trailing SHA-1 integrity
  digest when a password is given (Java does).
- `PKCS12`: `QSslCertificate::importPkcs12()` or OpenSSL directly. Java stores trusted
  certs as certificate bags with a trusted-key-usage attribute; if Qt's importer drops
  them, parse the PKCS#12 with OpenSSL's `PKCS12_parse` / `PKCS12_get_...` equivalents.
- Tests use stores generated with `keytool` (JKS, PKCS12, JCEKS) in the repo, with a mock
  HTTPS server using a private CA to prove the replace-the-roots behavior.
Client certificates (private-key entries) are not part of Java's current use here and are
out of scope.

**D6. Libraries.** Qt 6 (Core, Network, Widgets, WebEngineWidgets, WebChannel, LinguistTools);
`cmark-gfm` (tables, strikethrough, tasklist, autolink: same extensions as the Java
commonmark setup); `yaml-cpp`; Qt JSON for JSON; hand-written BM25 and diff port (the Java
files are 139 and 348 lines). Dependencies via vcpkg or CPM, pinned; all must build on the
five targets. i18n: convert the seven `.properties` files to `.ts` with a script.

**D7. Streaming, keychain, tool-call changes.** Out of scope for parity; later ideas.

## 3. Stages

**Stage 0: Scaffold and platform proof.** CMake (copy Joshua's layout: `CMakeLists.txt`,
`CMakePresets.json`, `Info.plist.in`, AUTOMOC/AUTORCC, `.qrc` resources), CI matrix by
copying Joshua's three workflows (`build-cpp-linux.yml`, `build-cpp-mac.yml`,
`build-cpp-windows.yml`), license, `PARITY.md`. WebEngine hello-world per D2. Gate: Qt version
and sourcing decided; every target builds and launches.

**Stage 1: Core, no GUI.**
1. `ConfigPaths`, `Preferences` (JSON compatible, legacy migration, permissions, Windows
   DACL).
2. `VendorRegistry` (embed `ai_vendors.yml`), `LLMClient` interface, OpenAI and Anthropic
   clients, model listing, tool-unsupported detection.
3. `AgentMessage`, agent loop (25-step cap), `AgentTools` and the path sandbox. Test
   symlink and `..` escapes, and Windows specifics (drive letters, junctions, UNC paths,
   case-insensitive and 8.3 names, `cmd.exe` vs `/bin/sh` for `run_command`, 120 s kill of
   the process tree).
4. `DiffApplier` port plus preview model; emoji and symbol replacers.
5. Tests (Qt Test or Catch2) against a mock HTTP server; golden tests that run the same
   diffs and inputs through the Java classes and compare outputs.
Gate: `aichat-cli` completes a tool-using chat on OpenAI-compatible and Anthropic.

**Stage 2: Generic YAML vendor and RAG.** `GenericVendorConfig` (variables, auth token
cache, TrustStore, ContentPath evaluator), bundled example configs. `EmbeddingClient`,
`EmbeddingIndex`, `KeywordIndex`, `DocumentRetriever`, cache and rebuild-on-version,
fallback notices. Gate: the five shipped example configs build requests identical to Java's.

**Stage 3: Panel UI.** `AIChatPanel` with the web view and `QWebChannel` bridge; message
HTML generation (port of `MarkdownExtras`: callouts, sub/sup, emoji, math delimiters,
mermaid blocks, collapse over 15 lines); input box, Send/Clear, Thinking with cancel,
status line; tool cards; Accept/Reject change cards and Diff Error; copy, lightbox and
save image; light/dark; host colors and fonts; plain-text fallback view.

**Stage 4: Dialogs.** AI Settings (vendor, model list with 0.5 s debounce, key, endpoint,
web search provider and keys, appearance with color pickers), Generic vendor YAML editor
with Reset to Defaults, Set Directory, Indexing window.

**Stage 5: Host app and embedding API.** `aichat-app` with open/save, document context and
truncation at 20,000, scoped "Improve Writing" style request, prompt-nag callback,
menus. Write the embedding guide.

**Stage 6: i18n, packaging, docs.**
- Seven languages.
- Packaging, adapted from Joshua (details in section 4): macOS `macdeployqt`, Developer ID
  signing, DMG, notarization; Windows `windeployqt` (x64) or manual copy (arm64), NSIS
  installer, Azure Artifact Signing; Linux deb and rpm for x64 and arm64. WebEngine needs
  extra handling in each, also in section 4.
- `UserGuide.textbundle` adapted from the existing shared AIChat section.
- Third-party notices (Qt, Chromium via WebEngine, cmark-gfm, yaml-cpp, highlight.js,
  MathJax, Mermaid).

**Stage 7: Verification.** Walk every `PARITY.md` row on every target; manual vendor matrix
including Ollama; settings round-trip between Java and C++ apps; clean build and tests in CI
on all five targets.

Parallelism: after Stage 0, agents in separate git worktrees can take Stage 1, Stage 2
(against Stage 1's interfaces) and Stage 3 (against a fake core). I merge them and remove
the worktrees.

## 4. Reuse from Joshua (Qt 6, `Glowing Cat Projects/Joshua`)

Read from `.github/workflows/build-cpp-*.yml` and `CMakeLists.txt`:

- **Triggers/tagging:** `release: published` or `workflow_dispatch` with a `tag` input;
  tag/version resolved with the leading `v` stripped; version patched into
  `project(... VERSION x.y.z` with `sed`; a "create release if missing" step that tolerates
  parallel matrix jobs; assets uploaded with `gh release upload --clobber`.
- **License salt:** the workflows overwrite `src/License.cpp` with `LICENSE_SALT` from the
  `LICENSE_SALT` secret. Reuse `LicenseDialog`, `LicenseValidator`, `License`, `SplashScreen`
  for AIChatQt's license dialog and registration reminder.
- **macOS:** matrix `arm64` on `macos-15` (Joshua also builds x64 on `macos-15-intel`;
  AIChatQt needs arm64 only). Import Developer ID cert from `APPLE_CERTIFICATE_BASE64` /
  `APPLE_CERTIFICATE_PASSWORD` into a temp keychain; `macdeployqt -always-overwrite
  -no-strip`; sign every framework, dylib and executable inside the bundle with
  `codesign --force --options runtime --timestamp`, then the app with `--deep`; build a
  styled DMG (`hdiutil`, Finder AppleScript layout); sign the DMG; notarize with
  `xcrun notarytool` using `APPLE_API_KEY_ID`, `APPLE_API_ISSUER`, `APPLE_API_KEY` secrets;
  `stapler staple`. Team ID is set in the workflow.
  **Changes for AIChatQt:** Joshua deletes `QtNetwork`, `QtPdf`, `QtQml*`, `QtQuick*` and
  `QtOpenGL` frameworks. AIChatQt must keep QtNetwork and, for WebEngine, keep QtQml,
  QtQuick, QtPdf, QtOpenGL and the rest it depends on. Sign
  `QtWebEngineCore.framework/Helpers/QtWebEngineProcess.app` (hardened runtime, with the
  JIT/unsigned-executable-memory entitlements that Chromium needs, via an entitlements
  file) before signing the outer app; plain `|| true` on signing errors, as Joshua does,
  is not acceptable here: fail the job.
- **Windows:** matrix `x64` and `arm64` on `windows-latest`; `ilammy/msvc-dev-cmd` style
  setup with `amd64` / `amd64_arm64`; Ninja build; `windeployqt` for x64; for arm64 Joshua
  copies DLLs and plugins by hand (host `windeployqt` cannot target arm64). AIChatQt must
  additionally copy `QtWebEngineProcess.exe`, `Qt6WebEngineCore.dll`, `qtwebengine_*.pak`,
  `icudtl.dat`, `v8_context_snapshot.bin`, locales and `QtWebChannel`, `QtNetwork`,
  `QtPositioning` DLLs. VC++ redistributable copied from the matching `Redist\MSVC` arch
  folder; NSIS installer (`choco install nsis`) producing
  `<App>-<version>-<arch>-Setup.exe`; signed with `azure/artifact-signing-action@v1`
  after `azure/login@v2`, using `AZURE_CLIENT_ID`, `AZURE_TENANT_ID`,
  `AZURE_SUBSCRIPTION_ID`, `AZURE_SIGNING_ENDPOINT`, `AZURE_SIGNING_ACCOUNT_NAME`,
  `AZURE_SIGNING_CERTIFICATE_PROFILE_NAME`; SHA256 digests, Microsoft RFC3161 timestamp.
- **Linux:** matrix `x64` / `arm64` on native runners; `.deb` through `dpkg-deb --build` with
  a `.desktop` file and icon; `.rpm` through `rpmbuild` with a hand-written spec. No signing.
  AIChatQt packages (or depends on) Qt WebEngine and ships `QtWebEngineProcess` plus
  resources, and documents the sandbox requirement.
- **Secrets needed from you, not yet verified present for this repo:** all of the above
  (Apple cert and notarization, Azure signing, license salt) must be added as secrets on the
  new GitHub repository. Workflows run only after that repo exists; none were run.

## 5. Risks and open questions

1. WebEngine on Windows arm64 and Linux arm64 (D2): the plan depends on Stage 0's result.
2. Bundle size: WebEngine adds roughly 150 MB per platform (accepted).
3. Linux sandboxing: Chromium's sandbox can fail in containers or on some kernels;
   document the `QTWEBENGINE_DISABLE_SANDBOX` escape hatch only as a last resort.
4. PKCS12 trusted-cert import fidelity with Qt (D5); fall back to OpenSSL if needed.
5. macOS notarization of Chromium helper processes needs entitlements; first notarization
   is likely to need a round or two of fixes.
6. `AIChatComparison.md` in the Glowing Cat Projects folder may hold related notes; not read.
7. Details to confirm from source when each stage starts: exact system prompt text,
   diff-vs-full-replacement detection, "Always" approval scope, prompt nag counter,
   per-vendor model-list rules.
8. Real-API testing needs your keys; CI uses mock servers only.
9. Confirm streaming stays out of scope.
