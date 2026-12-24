// (c) 2026 Glowing Cat Software
#pragma once
#include "aichat/SymbolReplacer.h"

#include <optional>

namespace aichat::ui {

/// Glyph outlines from QRawFont/QPainterPath: the Qt counterpart of the AWT outlines that
/// SymbolReplacer.java uses. Needs a QGuiApplication (fonts).
class QtGlyphProvider {
public:
    /// Outline of the code point at 100 px, y-down, relative to the baseline origin; nullopt when
    /// no installed font has the glyph.
    static std::optional<SymbolReplacer::GlyphOutline> outline(char32_t codePoint);
    /// Installs outline() into SymbolReplacer once per process.
    static void install();
};

}  // namespace aichat::ui
