// Port of SymbolReplacer.java: keyboard-symbol glyphs (⌘ ⇧ ⌥ ...) as data-URI SVG images.
//
// Java builds the SVG from AWT font glyph outlines. aichat-core is headless (no QtGui), so the
// outline comes from a pluggable GlyphProvider that the GUI layer installs (e.g. from
// QRawFont/QPainterPath). Without a provider (or when it returns nothing) text is unchanged,
// which is what Java does when no font can display a symbol.
#pragma once

#include <QList>
#include <QString>
#include <functional>
#include <optional>

namespace aichat {

class SymbolReplacer {
public:
    struct GlyphSegment {
        enum Type { MoveTo = 0, LineTo = 1, QuadTo = 2, CubicTo = 3, Close = 4 };  // = java.awt PathIterator
        Type type = MoveTo;
        double c[6] = {0, 0, 0, 0, 0, 0};
    };

    /// A glyph outline in y-down coordinates (SVG/Java2D convention), at the font's size.
    struct GlyphOutline {
        QList<GlyphSegment> segments;
        double emSize = 100.0;  // font size the outline was taken at (Java: 100pt)
    };

    using GlyphProvider = std::function<std::optional<GlyphOutline>(char32_t codePoint)>;

    /// Installs the outline source and clears the SVG cache. Pass {} to remove.
    static void setGlyphProvider(GlyphProvider provider);

    /// Replaces handled symbols in text content (never inside <...>) with <img> SVG markup.
    static QString replaceSymbols(const QString &html);
    /// CSS for the symbol images (text of symbols.css).
    static QString symbolCss();

    /// True if the code point is one of the handled symbols.
    static bool isHandled(char32_t codePoint);
    /// Builds the <img> markup for an outline; empty if the outline is degenerate.
    static QString buildSvg(char32_t codePoint, const GlyphOutline &outline);
};

} // namespace aichat
