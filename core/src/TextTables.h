// Internal: constant tables and resource text generated from the Java sources
// (see tests/golden/gen_text_tables.py). Not part of the public API.
#pragma once

namespace aichat::texttables {

extern const char32_t kEmojiDefaultBmp[];   // sorted
extern const int kEmojiDefaultBmpCount;
extern const char32_t kTextDefaultBmp[];    // sorted
extern const int kTextDefaultBmpCount;
extern const char32_t kSymbolCodePoints[];
extern const int kSymbolCodePointsCount;

const char *emojiCss();    // UTF-8 text of emoji.css
const char *symbolsCss();  // UTF-8 text of symbols.css

} // namespace aichat::texttables
