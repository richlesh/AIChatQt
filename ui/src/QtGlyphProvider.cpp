// (c) 2026 Glowing Cat Software
#include "aichat/ui/QtGlyphProvider.h"

#include <QCoreApplication>
#include <QFont>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QPainterPath>
#include <QRawFont>
#include <QStringList>

namespace aichat::ui {

namespace {

constexpr double kEm = 100.0;

std::optional<SymbolReplacer::GlyphOutline> pathOf(const QRawFont &font, char32_t cp) {
    if (!font.isValid() || !font.supportsCharacter(cp)) return std::nullopt;
    const QList<quint32> glyphs = font.glyphIndexesForString(QString::fromUcs4(&cp, 1));
    if (glyphs.isEmpty() || glyphs.first() == 0) return std::nullopt;
    const QPainterPath path = font.pathForGlyph(glyphs.first());
    if (path.isEmpty()) return std::nullopt;

    SymbolReplacer::GlyphOutline out;
    out.emSize = kEm;
    for (int i = 0; i < path.elementCount(); ++i) {
        const QPainterPath::Element e = path.elementAt(i);
        SymbolReplacer::GlyphSegment s;
        switch (e.type) {
        case QPainterPath::MoveToElement:
            s.type = SymbolReplacer::GlyphSegment::MoveTo;
            s.c[0] = e.x;
            s.c[1] = e.y;
            break;
        case QPainterPath::LineToElement:
            s.type = SymbolReplacer::GlyphSegment::LineTo;
            s.c[0] = e.x;
            s.c[1] = e.y;
            break;
        case QPainterPath::CurveToElement: {
            if (i + 2 >= path.elementCount()) return out.segments.isEmpty() ? std::nullopt : std::optional(out);
            const QPainterPath::Element c2 = path.elementAt(i + 1);
            const QPainterPath::Element end = path.elementAt(i + 2);
            s.type = SymbolReplacer::GlyphSegment::CubicTo;
            s.c[0] = e.x;
            s.c[1] = e.y;
            s.c[2] = c2.x;
            s.c[3] = c2.y;
            s.c[4] = end.x;
            s.c[5] = end.y;
            i += 2;
            break;
        }
        default:
            continue;  // stray CurveToDataElement
        }
        out.segments.append(s);
        // QPainterPath closes implicitly by repeating the start point; close each sub-path
        // before the next MoveTo and at the end, as AWT outlines do.
        const bool lastOfSub = i + 1 >= path.elementCount()
                               || path.elementAt(i + 1).type == QPainterPath::MoveToElement;
        if (lastOfSub) {
            SymbolReplacer::GlyphSegment close;
            close.type = SymbolReplacer::GlyphSegment::Close;
            out.segments.append(close);
        }
    }
    if (out.segments.isEmpty()) return std::nullopt;
    return out;
}

}  // namespace

std::optional<SymbolReplacer::GlyphOutline> QtGlyphProvider::outline(char32_t cp) {
    if (!qobject_cast<QGuiApplication *>(QCoreApplication::instance())) return std::nullopt;
    auto tryFamily = [&](const QString &family) -> std::optional<SymbolReplacer::GlyphOutline> {
        QFont f(family);
        f.setPixelSize(int(kEm));
        f.setHintingPreference(QFont::PreferNoHinting);
        return pathOf(QRawFont::fromFont(f), cp);
    };
    if (auto r = tryFamily(QGuiApplication::font().family())) return r;
    static const QStringList preferred = {
        QStringLiteral("Helvetica Neue"), QStringLiteral("Segoe UI Symbol"), QStringLiteral("Apple Symbols"),
        QStringLiteral("Arial Unicode MS"), QStringLiteral("DejaVu Sans"), QStringLiteral("Noto Sans Symbols"),
        QStringLiteral("Noto Sans Symbols 2"), QStringLiteral("Menlo"), QStringLiteral("Segoe UI")};
    for (const QString &fam : preferred)
        if (auto r = tryFamily(fam)) return r;
    // Last resort: any installed family that has the glyph.
    for (const QString &fam : QFontDatabase::families(QFontDatabase::Any)) {
        if (auto r = tryFamily(fam)) return r;
    }
    return std::nullopt;
}

void QtGlyphProvider::install() {
    static bool done = false;
    if (done) return;
    done = true;
    SymbolReplacer::setGlyphProvider([](char32_t cp) { return QtGlyphProvider::outline(cp); });
}

}  // namespace aichat::ui
