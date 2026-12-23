// Port of EmojiReplacer.java: replaces emoji with Twemoji <img> tags.
#pragma once

#include <QString>

namespace aichat {

class EmojiReplacer {
public:
    /// Replaces emoji code points/sequences in an HTML string with <img> tags.
    static QString replaceEmoji(const QString &html);
    /// CSS for the emoji images (text of emoji.css).
    static QString emojiCss();
    /// JavaScript implementing the image fallback chain (embed once per page).
    static QString emojiFallbackScript();
};

} // namespace aichat
