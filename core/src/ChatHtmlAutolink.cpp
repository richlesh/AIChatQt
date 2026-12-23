// (c) 2026 Glowing Cat Software
// Port of org.nibor.autolink 0.11.0 (URL and EMAIL scanners, as configured by
// commonmark-ext-autolink 0.24.0) so that autolinking matches the Java chat exactly.
// cmark-gfm's own autolink extension differs (www. links, a fixed scheme list, trailing
// punctuation rules), so it is not used.
#include "ChatHtmlAutolink.h"

namespace aichat {
namespace chathtml {

namespace {

bool isAlpha(ushort c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }
bool isDigit(ushort c) { return c >= '0' && c <= '9'; }
bool isAlnum(ushort c) { return isAlpha(c) || isDigit(c); }
bool isNonAscii(ushort c) { return c >= 0x80; }

// Scanners.findUrlEnd
int findUrlEnd(const QString &input, int beginIndex) {
    int round = 0;
    int square = 0;
    int curly = 0;
    bool singleQuote = false;
    int last = -1;
    const int length = int(input.size());
    for (int i = beginIndex; i < length; ++i) {
        const ushort c = input.at(i).unicode();
        bool stop = false;
        if (c <= 0x20 || c == '"' || c == '<' || c == '>' || c == '`' || (c >= 0x7F && c <= 0x9F)) {
            stop = true;
        } else {
            switch (c) {
            case 0x00A0: case 0x2000: case 0x2001: case 0x2002: case 0x2003: case 0x2004: case 0x2005:
            case 0x2006: case 0x2007: case 0x2008: case 0x2009: case 0x200A: case 0x2028: case 0x2029:
            case 0x202F: case 0x205F: case 0x3000:
                stop = true;
                break;
            default:
                break;
            }
        }
        if (stop) break;
        switch (c) {
        case '?': case '!': case '.': case ',': case ':': case ';':
            break;
        case '/':
            if (last == i - 1) last = i;
            break;
        case '(':
            ++round;
            break;
        case ')':
            --round;
            if (round >= 0) last = i; else return last;
            break;
        case '[':
            ++square;
            break;
        case ']':
            --square;
            if (square >= 0) last = i; else return last;
            break;
        case '{':
            ++curly;
            break;
        case '}':
            --curly;
            if (curly >= 0) last = i; else return last;
            break;
        case '\'':
            singleQuote = !singleQuote;
            if (!singleQuote) last = i;
            break;
        default:
            last = i;
        }
    }
    return last;
}

struct Link {
    bool email = false;
    int begin = 0;
    int end = 0;   // exclusive
};

// UrlScanner
bool scanUrl(const QString &input, int triggerIndex, int rewindIndex, Link *out) {
    const int length = int(input.size());
    const int afterSlashSlash = triggerIndex + 3;
    if (afterSlashSlash >= length || input.at(triggerIndex + 1) != QLatin1Char('/') || input.at(triggerIndex + 2) != QLatin1Char('/'))
        return false;
    int first = -1;
    int digit = -1;
    for (int i = triggerIndex - 1; i >= rewindIndex; --i) {
        const ushort c = input.at(i).unicode();
        if (isAlpha(c)) {
            first = i;
        } else if (isDigit(c)) {
            digit = i;
        } else if (!(c == '+' || c == '-' || c == '.')) {
            break;
        }
    }
    if (first > 0 && first - 1 == digit) first = -1;
    if (first == -1) return false;
    const int last = findUrlEnd(input, afterSlashSlash);
    if (last == -1) return false;
    out->email = false;
    out->begin = first;
    out->end = last + 1;
    return true;
}

bool localAtomAllowed(ushort c) {
    if (isAlnum(c) || isNonAscii(c)) return true;
    switch (c) {
    case '!': case '#': case '$': case '%': case '&': case '\'': case '*': case '+': case '-': case '/': case '=':
    case '?': case '^': case '_': case '`': case '{': case '|': case '}': case '~':
        return true;
    default:
        return false;
    }
}

bool subDomainAllowed(ushort c) { return isAlnum(c) || isNonAscii(c); }

// EmailScanner (domainMustHaveDot = true)
bool scanEmail(const QString &input, int triggerIndex, int rewindIndex, Link *out) {
    int first = -1;
    bool atomBoundary = true;
    for (int i = triggerIndex - 1; i >= rewindIndex; --i) {
        const ushort c = input.at(i).unicode();
        if (localAtomAllowed(c)) {
            first = i;
            atomBoundary = false;
        } else if (c == '.') {
            if (atomBoundary) break;
            atomBoundary = true;
        } else {
            break;
        }
    }
    if (first == -1) return false;

    bool firstInSubDomain = true;
    bool canEndSubDomain = false;
    int firstDot = -1;
    int last = -1;
    for (int i = triggerIndex + 1; i < input.size(); ++i) {
        const ushort c = input.at(i).unicode();
        if (firstInSubDomain) {
            if (subDomainAllowed(c)) {
                last = i;
                firstInSubDomain = false;
                canEndSubDomain = true;
            } else {
                break;
            }
        } else {
            if (c == '.') {
                if (!canEndSubDomain) break;
                firstInSubDomain = true;
                if (firstDot == -1) firstDot = i;
            } else if (c == '-') {
                canEndSubDomain = false;
            } else if (subDomainAllowed(c)) {
                last = i;
                canEndSubDomain = true;
            } else {
                break;
            }
        }
    }
    if (firstDot == -1 || firstDot > last) return false;
    if (last == -1) return false;
    out->email = true;
    out->begin = first;
    out->end = last + 1;
    return true;
}

}  // namespace

QList<AutolinkSpan> autolinkSpans(const QString &input) {
    QList<AutolinkSpan> spans;
    const int length = int(input.size());
    int index = 0;
    int rewindIndex = 0;
    int textStart = 0;
    while (index < length) {
        const QChar t = input.at(index);
        Link link;
        bool found = false;
        if (t == QLatin1Char(':')) found = scanUrl(input, index, rewindIndex, &link);
        else if (t == QLatin1Char('@')) found = scanEmail(input, index, rewindIndex, &link);
        if (found) {
            if (link.begin > textStart) spans.append({textStart, link.begin, AutolinkSpan::Text});
            spans.append({link.begin, link.end, link.email ? AutolinkSpan::Email : AutolinkSpan::Url});
            index = link.end;
            rewindIndex = index;
            textStart = index;
        } else {
            ++index;
        }
    }
    if (textStart < length) spans.append({textStart, length, AutolinkSpan::Text});
    return spans;
}

}  // namespace chathtml
}  // namespace aichat
