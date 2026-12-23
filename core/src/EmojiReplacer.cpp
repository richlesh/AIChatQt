#include "aichat/EmojiReplacer.h"
#include "TextTables.h"

#include <algorithm>
#include <QStringList>

namespace aichat {

namespace {

const char kTwemojiBase[] = "https://cdn.jsdelivr.net/gh/twitter/twemoji@14.0.2/assets/svg/";
const char kGithubEmojiBase[] = "https://github.githubassets.com/images/icons/emoji/unicode/";

bool inSet(const char32_t *set, int count, char32_t cp)
{
    return std::binary_search(set, set + count, cp);
}

bool inEmojiDefault(char32_t cp) { return inSet(texttables::kEmojiDefaultBmp, texttables::kEmojiDefaultBmpCount, cp); }
bool inTextDefault(char32_t cp) { return inSet(texttables::kTextDefaultBmp, texttables::kTextDefaultBmpCount, cp); }

// Java String.codePointAt: an unpaired surrogate is returned as itself.
char32_t codePointAt(const QString &s, int i, int &width)
{
    const QChar c = s.at(i);
    if (c.isHighSurrogate() && i + 1 < s.size() && s.at(i + 1).isLowSurrogate()) {
        width = 2;
        return QChar::surrogateToUcs4(c, s.at(i + 1));
    }
    width = 1;
    return c.unicode();
}

void appendCodePoint(QString &s, char32_t cp)
{
    if (cp > 0xFFFF) {
        s.append(QChar(QChar::highSurrogate(cp)));
        s.append(QChar(QChar::lowSurrogate(cp)));
    } else {
        s.append(QChar(static_cast<char16_t>(cp)));
    }
}

QString hex(char32_t cp) { return QString::number(cp, 16); }  // lower case, like Integer.toHexString

bool isNonBmpEmoji(char32_t cp)
{
    return (cp >= 0x1F000 && cp <= 0x1FAFF) || (cp >= 0x1F1E6 && cp <= 0x1F1FF) || (cp >= 0x1FC00 && cp <= 0x1FFFD);
}

bool startsEmojiSequence(char32_t cp, bool nextIsFe0f)
{
    if (cp > 0xFFFF) return isNonBmpEmoji(cp);
    if (inEmojiDefault(cp)) return true;
    return nextIsFe0f && inTextDefault(cp);
}

bool isEmojiBaseCodePoint(char32_t cp)
{
    if (cp > 0xFFFF) return isNonBmpEmoji(cp);
    return inEmojiDefault(cp) || inTextDefault(cp);
}

QString escapeAttr(const QString &s)
{
    QString escaped = s;
    escaped.replace('&', QLatin1String("&amp;")).replace('"', QLatin1String("&quot;"))
           .replace('<', QLatin1String("&lt;")).replace('>', QLatin1String("&gt;"));
    QString sb;
    sb.reserve(escaped.size() + 16);
    for (int i = 0; i < escaped.size();) {
        int w = 1;
        const char32_t cp = codePointAt(escaped, i, w);
        if (cp < 0x80) sb.append(QChar(static_cast<char16_t>(cp)));
        else sb.append(QLatin1String("&#x")).append(hex(cp)).append(';');
        i += w;
    }
    return sb;
}

QString githubCodePoints(const QString &twemojiFilename)
{
    QString sb;
    const QStringList parts = twemojiFilename.split('-');
    for (const QString &part : parts) {
        if (part.isEmpty() || part == QLatin1String("200d") || part == QLatin1String("fe0f") || part == QLatin1String("fe0e"))
            continue;
        if (!sb.isEmpty()) sb.append('-');
        sb.append(part);
    }
    return sb;
}

} // namespace

QString EmojiReplacer::replaceEmoji(const QString &html)
{
    if (html.isEmpty()) return html;

    QString result;
    result.reserve(html.size());
    int i = 0;
    while (i < html.size()) {
        int cpWidth = 1;
        const char32_t cp = codePointAt(html, i, cpWidth);
        const bool nextIsFe0f = i + cpWidth < html.size() && html.at(i + cpWidth) == QChar(0xFE0F);

        if (!startsEmojiSequence(cp, nextIsFe0f)) {
            appendCodePoint(result, cp);
            i += cpWidth;
            continue;
        }

        QString alt;
        QString codePoints;
        int pos = i;
        appendCodePoint(alt, cp);
        codePoints.append(hex(cp));
        pos += cpWidth;
        if (pos < html.size() && html.at(pos) == QChar(0xFE0F)) {
            alt.append(QChar(0xFE0F));
            codePoints.append(QLatin1String("-fe0f"));
            pos++;
        }

        while (pos < html.size()) {
            int nWidth = 1;
            const char32_t ncp = codePointAt(html, pos, nWidth);
            const bool isJoinerOrModifier =
                ncp == 0x200D || ncp == 0xFE0F || ncp == 0xFE0E || ncp == 0x20E3
                || (ncp >= 0x1F3FB && ncp <= 0x1F3FF) || (ncp >= 0xE0020 && ncp <= 0xE007F)
                || (ncp >= 0x1F1E6 && ncp <= 0x1F1FF);
            const bool afterZwj = codePoints.endsWith(QLatin1String("200d"));
            if (isJoinerOrModifier || (afterZwj && isEmojiBaseCodePoint(ncp))) {
                appendCodePoint(alt, ncp);
                codePoints.append('-').append(hex(ncp));
                pos += nWidth;
            } else {
                break;
            }
        }

        const QString filename = codePoints;
        QString stripped = filename;
        stripped.replace(QLatin1String("-fe0f"), QString());
        const QString primary = filename.contains(QLatin1String("200d")) ? filename : stripped;

        QStringList fallbacks;
        const QString base = QString::fromLatin1(kTwemojiBase);
        const QString twemojiStripped = base + stripped + QLatin1String(".svg");
        if (twemojiStripped != base + primary + QLatin1String(".svg")) fallbacks.append(twemojiStripped);
        const QString githubName = githubCodePoints(filename);
        if (!githubName.isEmpty())
            fallbacks.append(QString::fromLatin1(kGithubEmojiBase) + githubName + QLatin1String(".png"));

        result.append(QLatin1String("<img src=\"")).append(base).append(primary).append(QLatin1String(".svg\""))
              .append(QLatin1String(" alt=\"")).append(escapeAttr(alt)).append('"')
              .append(QLatin1String(" class=\"emoji\"")).append(QLatin1String(" draggable=\"false\""));
        if (!fallbacks.isEmpty()) {
            result.append(QLatin1String(" data-fallbacks=\"")).append(escapeAttr(fallbacks.join('|'))).append('"')
                  .append(QLatin1String(" onerror=\"emojiFallback(this)\""));
        }
        result.append('>');
        i = pos;
    }
    return result;
}

QString EmojiReplacer::emojiCss()
{
    return QString::fromUtf8(texttables::emojiCss());
}

QString EmojiReplacer::emojiFallbackScript()
{
    return QStringLiteral(
        "function emojiFallback(img){"
        "var a=img.getAttribute('data-fallbacks')||'';"
        "var f=a.length?a.split('|'):[];"
        "if(f.length){img.src=f.shift();img.setAttribute('data-fallbacks',f.join('|'));}"
        "else{img.onerror=null;}"
        "}");
}

} // namespace aichat
