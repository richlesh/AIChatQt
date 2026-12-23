#include "aichat/SymbolReplacer.h"
#include "TextTables.h"

#include <QHash>
#include <QLocale>
#include <QMutex>
#include <QMutexLocker>
#include <algorithm>
#include <cmath>

namespace aichat {

namespace {

QMutex &mutex() { static QMutex m; return m; }
SymbolReplacer::GlyphProvider &provider() { static SymbolReplacer::GlyphProvider p; return p; }
QHash<char32_t, QString> &cache() { static QHash<char32_t, QString> c; return c; }

// Java's String.format(Locale.US, "%.<prec>f", v): HALF_UP rounding applied to the shortest
// round-trip decimal representation of the double (not its exact binary value).
QString javaFixed(double v, int prec)
{
    if (std::isnan(v)) return QStringLiteral("NaN");
    if (std::isinf(v)) return v < 0 ? QStringLiteral("-Infinity") : QStringLiteral("Infinity");
    const bool neg = std::signbit(v);
    const double a = std::fabs(v);
    QString digits = QStringLiteral("0");
    if (a != 0.0) {
        const QString e = QString::number(a, 'e', QLocale::FloatingPointShortest);  // d.ddde+XX
        const int ePos = e.indexOf('e');
        QString mant = e.left(ePos);
        const int exp10 = e.mid(ePos + 1).toInt();
        mant.remove('.');
        const int n = mant.size();
        const int shift = exp10 - (n - 1) + prec;  // scaled integer = digits * 10^shift
        if (shift >= 0) {
            digits = mant + QString(shift, '0');
        } else {
            const int drop = -shift;
            if (drop > n) {
                digits = QStringLiteral("0");
            } else {
                QString kept = mant.left(n - drop);
                const bool up = mant.at(n - drop).digitValue() >= 5;
                if (kept.isEmpty()) kept = QStringLiteral("0");
                if (up) {
                    int i = kept.size() - 1;
                    while (i >= 0) {
                        if (kept[i] == '9') { kept[i] = '0'; --i; }
                        else { kept[i] = QChar(kept[i].unicode() + 1); break; }
                    }
                    if (i < 0) kept.prepend('1');
                }
                digits = kept;
            }
        }
    }
    // strip leading zeros, then pad so there is at least one integer digit
    int lead = 0;
    while (lead < digits.size() - 1 && digits[lead] == '0') ++lead;
    digits = digits.mid(lead);
    if (digits.size() < prec + 1) digits.prepend(QString(prec + 1 - digits.size(), '0'));
    QString r = digits.left(digits.size() - prec);
    if (prec > 0) r += '.' + digits.right(prec);
    return neg ? '-' + r : r;
}

QString urlEncodeSvg(const QString &svg)
{
    QString sb;
    sb.reserve(svg.size() + 32);
    for (QChar c : svg) {
        switch (c.unicode()) {
        case '"': sb += QLatin1String("%22"); break;
        case '#': sb += QLatin1String("%23"); break;
        case '%': sb += QLatin1String("%25"); break;
        case '<': sb += QLatin1String("%3C"); break;
        case '>': sb += QLatin1String("%3E"); break;
        case '&': sb += QLatin1String("%26"); break;
        case '\n': case '\r': case '\t': case ' ': sb += QLatin1String("%20"); break;
        default: sb += c; break;
        }
    }
    return sb;
}

QString htmlEscape(const QString &s)
{
    QString r = s;
    r.replace('&', QLatin1String("&amp;")).replace('"', QLatin1String("&quot;"))
     .replace('<', QLatin1String("&lt;")).replace('>', QLatin1String("&gt;"));
    return r;
}

int coordCount(SymbolReplacer::GlyphSegment::Type t)
{
    switch (t) {
    case SymbolReplacer::GlyphSegment::MoveTo:
    case SymbolReplacer::GlyphSegment::LineTo: return 2;
    case SymbolReplacer::GlyphSegment::QuadTo: return 4;
    case SymbolReplacer::GlyphSegment::CubicTo: return 6;
    default: return 0;
    }
}

} // namespace

bool SymbolReplacer::isHandled(char32_t cp)
{
    const char32_t *b = texttables::kSymbolCodePoints;
    return std::find(b, b + texttables::kSymbolCodePointsCount, cp) != b + texttables::kSymbolCodePointsCount;
}

void SymbolReplacer::setGlyphProvider(GlyphProvider p)
{
    QMutexLocker lock(&mutex());
    provider() = std::move(p);
    cache().clear();
}

QString SymbolReplacer::symbolCss()
{
    return QString::fromUtf8(texttables::symbolsCss());
}

QString SymbolReplacer::buildSvg(char32_t codePoint, const GlyphOutline &outline)
{
    // Bounds of the outline (control-point bounds; Java used Path2D.Float.getBounds2D, floats).
    bool any = false;
    float x1 = 0, y1 = 0, x2 = 0, y2 = 0;
    for (const GlyphSegment &s : outline.segments) {
        const int n = coordCount(s.type);
        for (int k = 0; k < n; k += 2) {
            const float x = static_cast<float>(s.c[k]);
            const float y = static_cast<float>(s.c[k + 1]);
            if (!any) { x1 = x2 = x; y1 = y2 = y; any = true; }
            else { x1 = std::min(x1, x); x2 = std::max(x2, x); y1 = std::min(y1, y); y2 = std::max(y2, y); }
        }
    }
    if (!any) return QString();
    const double bx = x1, by = y1;
    const double w = static_cast<float>(x2 - x1);
    const double h = static_cast<float>(y2 - y1);
    if (w <= 0 || h <= 0) return QString();

    const double side = std::max(w, h);
    const double padX = (side - w) / 2.0;
    const double padY = (side - h) / 2.0;
    const double dx = -bx + padX;
    const double dy = -by + padY;

    QString path;
    for (const GlyphSegment &s : outline.segments) {
        auto X = [&](int i) { return javaFixed(s.c[i] + dx, 2); };
        auto Y = [&](int i) { return javaFixed(s.c[i] + dy, 2); };
        switch (s.type) {
        case GlyphSegment::MoveTo: path += 'M' + X(0) + ' ' + Y(1) + ' '; break;
        case GlyphSegment::LineTo: path += 'L' + X(0) + ' ' + Y(1) + ' '; break;
        case GlyphSegment::QuadTo: path += 'Q' + X(0) + ' ' + Y(1) + ' ' + X(2) + ' ' + Y(3) + ' '; break;
        case GlyphSegment::CubicTo:
            path += 'C' + X(0) + ' ' + Y(1) + ' ' + X(2) + ' ' + Y(3) + ' ' + X(4) + ' ' + Y(5) + ' ';
            break;
        case GlyphSegment::Close: path += QLatin1String("Z "); break;
        }
    }
    path = path.trimmed();
    if (path.isEmpty()) return QString();

    QString text;
    if (codePoint > 0xFFFF) {
        text.append(QChar(QChar::highSurrogate(codePoint)));
        text.append(QChar(QChar::lowSurrogate(codePoint)));
    } else {
        text.append(QChar(static_cast<char16_t>(codePoint)));
    }
    const QString alt = htmlEscape(text);

    const QString svgDoc = QStringLiteral("<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 ")
        + javaFixed(side, 2) + ' ' + javaFixed(side, 2) + QStringLiteral("\"><path d=\"") + path
        + QStringLiteral("\" fill=\"black\"/></svg>");
    const QString dataUri = QStringLiteral("data:image/svg+xml,") + urlEncodeSvg(svgDoc);
    const QString sideEm = javaFixed(side / outline.emSize, 3);
    return QStringLiteral("<img class=\"kbd-symbol\" role=\"img\" alt=\"") + alt + QStringLiteral("\" aria-label=\"")
        + alt + QStringLiteral("\" src=\"") + dataUri + QStringLiteral("\" style=\"height:") + sideEm
        + QStringLiteral("em;width:") + sideEm + QStringLiteral("em;vertical-align:middle;display:inline-block\"/>");
}

QString SymbolReplacer::replaceSymbols(const QString &html)
{
    if (html.isEmpty()) return html;

    bool any = false;
    for (QChar c : html) {
        if (isHandled(c.unicode())) { any = true; break; }
    }
    if (!any) return html;

    QString out;
    out.reserve(html.size() + 64);
    bool inTag = false;
    for (QChar c : html) {
        if (c == '<') { inTag = true; out += c; continue; }
        if (c == '>') { inTag = false; out += c; continue; }
        if (!inTag && isHandled(c.unicode())) {
            QString svg;
            {
                QMutexLocker lock(&mutex());
                auto it = cache().constFind(c.unicode());
                if (it != cache().constEnd()) {
                    svg = *it;
                } else {
                    if (provider()) {
                        const auto outline = provider()(c.unicode());
                        if (outline) svg = buildSvg(c.unicode(), *outline);
                    }
                    cache().insert(c.unicode(), svg);
                }
            }
            if (!svg.isEmpty()) { out += svg; continue; }
        }
        out += c;
    }
    return out;
}

} // namespace aichat
