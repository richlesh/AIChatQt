# Parity checklist (AIChat 1.13.8 to AIChatQt)

Status: todo / wip / done. Rows match section 1 of PLAN.md. "done" means ported with tests;
manual checks against real vendors and on every target are Stage 7.

| # | Area | Status |
|---|------|--------|
| 1 | Vendors | done (Stage 1: VendorRegistry, LLMClientFactory) |
| 2 | OpenAI client | done (Stage 1; Responses API switch as Java) |
| 3 | Anthropic client | done (Stage 1) |
| 4 | Generic YAML vendor (incl. TrustStore JKS/JCEKS/PKCS12) | done (Stage 2; 57 Java golden cases; keystores end-to-end over HTTPS) |
| 5 | Agent loop and six tools | done in core (Stage 1); UI tool cards wired (Stage 3) |
| 6 | Folder sandbox | done (Stage 1); Windows-specific paths untested on Windows |
| 7 | Diff edits, Accept/Reject, full replacement, scoped requests | done (Stage 3 ChatSession); Accept verified end-to-end through the web page |
| 8 | Rendering (Markdown, highlight, math, mermaid, emoji, callouts, collapse, lightbox) | done (Stage 3; 138 Markdown cases byte-identical to Java) |
| 9 | Plain-text fallback view | done (Stage 3; AICHAT_NO_WEBENGINE=1 forces it) |
| 10 | Emoji and symbol replacers | done (Stage 1); symbol glyph outlines need a GUI GlyphProvider (todo) |
| 11 | RAG (embeddings + BM25) | done (Stage 2) |
| 12 | Preferences and settings dialog | file done (Stage 1); dialog todo (Stage 4) |
| 13 | Config files and permissions | done (Stage 1); Windows ACL untested on Windows |
| 14 | Debug dumps | done (Stage 3) |
| 15 | Status line | done (Stage 3) |
| 16 | Input UX | done (Stage 3) |
| 17 | i18n (7 languages) | todo (Stage 6) |
| 18 | Misc (links, save image, colors) | done (Stage 3) |
