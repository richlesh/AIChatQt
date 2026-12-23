// (c) 2026 Glowing Cat Software
#include "ResponseProcessor.h"

#include <QRegularExpression>

namespace aichat::detail {

QString trimJava(const QString &s) {
    int b = 0, e = s.size();
    while (b < e && s.at(b).unicode() <= 0x20) ++b;
    while (e > b && s.at(e - 1).unicode() <= 0x20) --e;
    return s.mid(b, e - b);
}

QString normalizeNewlines(const QString &s) {
    QString r = s;
    r.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    r.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    return r;
}

QString unwrapNestedCodeFences(const QString &text) {
    static const QRegularExpression re(
        QStringLiteral("^(`{4,}|~{3,})[ \\t]*(?:markdown|md)?[ \\t]*\\n"      // outer opening fence
                       "(```[^`\\n]*\\n(?:(?!```)[^\\n]*\\n)*```)[ \\t]*\\n"  // one inner code block
                       "\\1[ \\t]*$"),                                        // matching outer close
        QRegularExpression::MultilineOption);
    QString out;
    qsizetype last = 0;
    auto it = re.globalMatch(text);
    while (it.hasNext()) {
        const auto m = it.next();
        out += text.mid(last, m.capturedStart() - last);
        out += m.captured(2);
        last = m.capturedEnd();
    }
    out += text.mid(last);
    return out;
}

static bool restIsBlank(const QString &text, int from) {
    for (int i = from; i < text.size(); ++i)
        if (text.at(i).unicode() > 0x20) return false;
    return true;
}

int findClosingFence(const QString &text, int blockStart) {
    int blockEnd = -1;
    int searchFrom = blockStart;
    const QString target = QStringLiteral("\n```");
    while (searchFrom < text.size()) {
        const int candidate = text.indexOf(target, searchFrom);
        if (candidate < 0) break;
        const int afterFence = candidate + 4;
        if (afterFence >= text.size()) {
            blockEnd = candidate;
        } else {
            const QChar next = text.at(afterFence);
            if (next == QLatin1Char('\n') || restIsBlank(text, afterFence)) blockEnd = candidate;
        }
        searchFrom = candidate + 4;
    }
    return blockEnd;
}

int findClosingFenceExact(const QString &text, int blockStart, const QString &fence) {
    const QString target = QLatin1Char('\n') + fence;
    int searchFrom = blockStart;
    while (searchFrom < text.size()) {
        const int candidate = text.indexOf(target, searchFrom);
        if (candidate < 0) break;
        const int afterFence = candidate + target.size();
        if (afterFence < text.size() && text.at(afterFence) == QLatin1Char('`')) {
            searchFrom = afterFence;
            continue;
        }
        if (afterFence >= text.size() || text.at(afterFence) == QLatin1Char('\n') || restIsBlank(text, afterFence))
            return candidate;
        searchFrom = afterFence;
    }
    return -1;
}

ParsedResponse parseResponse(const QString &responseIn, const QString &contentType) {
    ParsedResponse out;
    QString response = responseIn;
    QString normalized = normalizeNewlines(response);
    if (contentType != QLatin1String("text") && contentType != QLatin1String("markdown")) {
        const QString unwrapped = unwrapNestedCodeFences(normalized);
        if (unwrapped != normalized) {
            normalized = unwrapped;
            response = unwrapped;
        }
    }
    out.response = response;

    // ```fulltext block (3 or more backticks): full source replacement
    int fulltextStart = -1;
    int fulltextFenceLen = 0;
    {
        int idx = 0;
        while (idx < normalized.size()) {
            idx = normalized.indexOf(QStringLiteral("```"), idx);
            if (idx < 0) break;
            const int fenceStart = idx;
            while (idx < normalized.size() && normalized.at(idx) == QLatin1Char('`')) ++idx;
            const int fenceLen = idx - fenceStart;
            if (normalized.mid(idx, 9) == QLatin1String("fulltext\n")) {
                fulltextStart = fenceStart;
                fulltextFenceLen = fenceLen;
                break;
            }
        }
    }
    if (fulltextStart >= 0) {
        const int blockStart = normalized.indexOf(QLatin1Char('\n'), fulltextStart) + 1;
        const QString closingFence(fulltextFenceLen, QLatin1Char('`'));
        const int blockEnd = findClosingFenceExact(normalized, blockStart, closingFence);
        if (blockEnd > blockStart) {
            out.newSource = normalized.mid(blockStart, blockEnd - blockStart);
            QString explanation = trimJava(normalized.left(fulltextStart));
            int fenceEndPos = normalized.indexOf(QLatin1Char('\n'), blockEnd + 1);
            if (fenceEndPos < 0) fenceEndPos = blockEnd + fulltextFenceLen + 1;
            if (fenceEndPos < normalized.size()) {
                const QString after = trimJava(normalized.mid(fenceEndPos));
                if (!after.isEmpty()) explanation += (explanation.isEmpty() ? QString() : QStringLiteral("\n")) + after;
            }
            out.kind = ParsedResponse::Kind::FullReplacement;
            out.explanation = explanation;
            return out;
        }
    }

    // ```diff block (preferred format for changes)
    const int diffStart = normalized.indexOf(QStringLiteral("```diff\n"));
    if (diffStart >= 0) {
        const int blockStart = normalized.indexOf(QLatin1Char('\n'), diffStart) + 1;
        const int blockEnd = findClosingFence(normalized, blockStart);
        if (blockEnd > blockStart) {
            out.diff = normalized.mid(blockStart, blockEnd - blockStart);
            QString explanation = trimJava(normalized.left(diffStart));
            int fenceEndPos = normalized.indexOf(QLatin1Char('\n'), blockEnd + 1);
            if (fenceEndPos < 0) fenceEndPos = blockEnd + 4;
            if (fenceEndPos < normalized.size()) {
                const QString after = trimJava(normalized.mid(fenceEndPos));
                if (!after.isEmpty()) explanation += (explanation.isEmpty() ? QString() : QStringLiteral("\n")) + after;
            }
            out.kind = ParsedResponse::Kind::Diff;
            out.explanation = explanation;
            return out;
        }
    }
    out.kind = ParsedResponse::Kind::Plain;
    return out;
}

}  // namespace aichat::detail
