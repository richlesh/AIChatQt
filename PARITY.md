# Parity checklist (AIChat 1.13.8 to AIChatQt)

Stage 7 status. "done" = ported, tested, and checked by an independent line-by-line audit against the
Java source (reports: four audits A-D, 2026-12-23). Remaining known differences are listed per row.

| # | Area | Status | Known differences |
|---|------|--------|-------------------|
| 1 | Vendors | done | C++ clients also implement listModels() |
| 2 | OpenAI client | done | live-tested: Ollama (llama3.2:3b, qwen2.5:14b) |
| 3 | Anthropic client | done | base URL fixed in the factory (as Java) |
| 4 | Generic YAML vendor + TrustStore | done | 57 Java golden cases. YAML 1.2 scalars (yaml-cpp) vs SnakeYAML 1.1; legacy RC2/3DES PKCS12 refused; a configured but unloadable store fails closed like Java and reports lastTrustStoreError() |
| 5 | Agent loop and six tools | done | web tools follow redirects (max 5, never https to http) and cap downloads at 3 MiB like Java; run_command uses $SHELL; lenient tool-argument parsing |
| 6 | Folder sandbox | done | Windows: junctions resolved with GetFinalPathNameByHandleW, \\?\ and \\.\ prefixes refused (tested on Windows CI) |
| 7 | Diff edits, Accept/Reject, full replacement, scoped requests | done | a second Accept is a no-op (Java could apply twice) |
| 8 | Rendering | done | 138 Markdown cases byte-identical; page JS, CSS and assets identical to Java |
| 9 | Plain-text fallback view | done | also switches automatically when the WebEngine renderer dies or the first load fails |
| 10 | Emoji and symbol replacers | done | glyph outlines from QRawFont (font order may differ from AWT) |
| 11 | RAG (embeddings + BM25) | done | live-tested with Ollama nomic-embed-text; own cache format; indexing on a worker thread |
| 12 | Preferences and settings dialog | done | real Java ai-settings.json round-trips byte for byte; dialog keeps the saved model when a fetch fails (Java blanked it) |
| 13 | Config files and permissions | done | Windows owner-only DACL tested on Windows CI |
| 14 | Debug dumps | done | |
| 15 | Status line | done | numbers always use comma grouping |
| 16 | Input UX | done | Send disabled while busy; Tab inserts a tab; only the user's send forces scroll-to-bottom; "Thinking..." hidden while a tool awaits approval |
| 17 | i18n (7 languages) | done | all 66 Java keys translated; French lone-apostrophe texts kept (Java's MessageFormat dropped them) |
| 18 | Misc (links, save image, colors) | done | links limited to http, https, mailto |

Not verified: real Developer ID signing and notarization (no secrets on this repo yet); Windows arm64 only under x64
emulation.

macOS bundle note: QtWebEngineProcess creates an empty QtWebEngineCore.framework/Versions/Resources at start-up
(Chromium's default DIR_LOCALES lookup runs before Qt's path overrides), which breaks codesign verification.
AIChatPanel removes it at start-up and on quit (aichat::ui::WebEngineBundleGuard), so the bundle is intact whenever
the app is not running.
