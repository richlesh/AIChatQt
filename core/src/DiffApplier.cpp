#include "aichat/DiffApplier.h"

#include <QRegularExpression>
#include <QStringList>
#include <algorithm>
#include <vector>

namespace aichat {

namespace {

enum class OpType { Context, Remove, Add };

struct Operation {
    OpType type;
    QString content;
};

struct Hunk {
    int originalStart = 0;
    int originalCount = 0;
    int newStart = 0;
    int newCount = 0;
    std::vector<Operation> operations;
};

// Java String.split("\n", -1)
QStringList splitKeepEmpty(const QString &s)
{
    return s.split('\n', Qt::KeepEmptyParts);
}

// Java String.split("\n") (limit 0): trailing empty strings removed; no match -> [s].
QStringList splitDropTrailing(const QString &s)
{
    if (!s.contains('\n')) return QStringList{s};
    QStringList parts = s.split('\n', Qt::KeepEmptyParts);
    while (!parts.isEmpty() && parts.last().isEmpty()) parts.removeLast();
    return parts;
}

// Java Character.isWhitespace for a BMP char.
bool isJavaWhitespace(char16_t c)
{
    if ((c >= 0x09 && c <= 0x0D) || (c >= 0x1C && c <= 0x1F)) return true;
    switch (c) {
    case 0x20: case 0x1680: case 0x2028: case 0x2029: case 0x205F: case 0x3000: return true;
    default: break;
    }
    return c >= 0x2000 && c <= 0x200A && c != 0x2007;
}

// Java String.stripTrailing
QString stripTrailing(const QString &s)
{
    int n = s.size();
    while (n > 0 && isJavaWhitespace(s.at(n - 1).unicode())) --n;
    return s.left(n);
}

int parseJavaInt(const QString &digits)
{
    qint64 v = 0;
    for (QChar c : digits) {
        v = v * 10 + (c.unicode() - '0');
        if (v > 2147483647LL) throw DiffError(QStringLiteral("For input string: \"%1\"").arg(digits));
    }
    return static_cast<int>(v);
}

const QRegularExpression &hunkPattern()
{
    static const QRegularExpression re(QStringLiteral("^@@\\s+-(\\d+)(?:,(\\d+))?\\s+\\+(\\d+)(?:,(\\d+))?\\s+@@"));
    return re;
}

std::vector<Hunk> parseFreeformDiff(const QStringList &lines)
{
    Hunk hunk;
    hunk.originalStart = 1;
    bool hasChanges = false;
    for (const QString &line : lines) {
        if (line.startsWith(QLatin1String("---")) || line.startsWith(QLatin1String("+++"))) continue;
        if (line.startsWith('-')) {
            hunk.operations.push_back({OpType::Remove, line.mid(1)});
            hunk.originalCount++;
            hasChanges = true;
        } else if (line.startsWith('+')) {
            hunk.operations.push_back({OpType::Add, line.mid(1)});
            hunk.newCount++;
            hasChanges = true;
        } else if (line.startsWith(' ')) {
            hunk.operations.push_back({OpType::Context, line.mid(1)});
            hunk.originalCount++;
            hunk.newCount++;
        } else if (!line.isEmpty()) {
            hunk.operations.push_back({OpType::Context, line});
            hunk.originalCount++;
            hunk.newCount++;
        }
    }
    std::vector<Hunk> hunks;
    if (hasChanges) hunks.push_back(std::move(hunk));
    return hunks;
}

std::vector<Hunk> parseHunks(const QString &diff)
{
    std::vector<Hunk> hunks;
    const QStringList lines = splitDropTrailing(diff);
    int i = 0;
    const int n = lines.size();
    const QRegularExpression &re = hunkPattern();

    while (i < n) {
        const QString &line = lines.at(i);
        if (line.startsWith(QLatin1String("---")) || line.startsWith(QLatin1String("+++"))) {
            i++;
            continue;
        }
        const QRegularExpressionMatch m = re.match(line);
        if (m.hasMatch()) {
            Hunk hunk;
            hunk.originalStart = parseJavaInt(m.captured(1));
            hunk.originalCount = m.capturedStart(2) >= 0 ? parseJavaInt(m.captured(2)) : 1;
            hunk.newStart = parseJavaInt(m.captured(3));
            hunk.newCount = m.capturedStart(4) >= 0 ? parseJavaInt(m.captured(4)) : 1;
            i++;
            while (i < n) {
                const QString &hl = lines.at(i);
                if (re.match(hl).hasMatch()) break;
                if (hl.startsWith(QLatin1String("---")) || hl.startsWith(QLatin1String("+++"))) break;
                if (hl.startsWith('-')) hunk.operations.push_back({OpType::Remove, hl.mid(1)});
                else if (hl.startsWith('+')) hunk.operations.push_back({OpType::Add, hl.mid(1)});
                else if (hl.startsWith(' ')) hunk.operations.push_back({OpType::Context, hl.mid(1)});
                else if (hl.isEmpty()) hunk.operations.push_back({OpType::Context, QString()});
                else hunk.operations.push_back({OpType::Context, hl});
                i++;
            }
            hunks.push_back(std::move(hunk));
        } else {
            i++;
        }
    }
    if (hunks.empty()) hunks = parseFreeformDiff(lines);
    return hunks;
}

bool matchesAt(const std::vector<QString> &lines, int pos, const std::vector<QString> &matchLines)
{
    if (pos < 0 || pos + static_cast<int>(matchLines.size()) > static_cast<int>(lines.size())) return false;
    for (size_t i = 0; i < matchLines.size(); ++i) {
        if (stripTrailing(lines[pos + i]) != stripTrailing(matchLines[i])) return false;
    }
    return true;
}

int clampPos(int v, int size)
{
    return std::max(0, std::min(v, size));
}

int findHunkPosition(const std::vector<QString> &lines, const Hunk &hunk, int suggestedStart)
{
    std::vector<QString> matchLines;
    for (const Operation &op : hunk.operations) {
        if (op.type == OpType::Context || op.type == OpType::Remove) {
            matchLines.push_back(op.content);
            if (matchLines.size() >= 3) break;
        }
    }
    const int size = static_cast<int>(lines.size());
    if (matchLines.empty()) return clampPos(suggestedStart, size);
    if (matchesAt(lines, suggestedStart, matchLines)) return suggestedStart;
    for (int offset = 1; offset <= 50; ++offset) {
        if (suggestedStart - offset >= 0 && matchesAt(lines, suggestedStart - offset, matchLines))
            return suggestedStart - offset;
        if (suggestedStart + offset < size && matchesAt(lines, suggestedStart + offset, matchLines))
            return suggestedStart + offset;
    }
    return clampPos(suggestedStart, size);
}

void applyHunk(std::vector<QString> &result, const Hunk &hunk)
{
    const int startIdx = hunk.originalStart - 1;
    const int matchIdx = findHunkPosition(result, hunk, startIdx);
    int pos = matchIdx;
    std::vector<QString> newLines;
    for (const Operation &op : hunk.operations) {
        switch (op.type) {
        case OpType::Context:
            if (pos < static_cast<int>(result.size())) { newLines.push_back(result[pos]); pos++; }
            break;
        case OpType::Remove:
            if (pos < static_cast<int>(result.size())) pos++;
            break;
        case OpType::Add:
            newLines.push_back(op.content);
            break;
        }
    }
    const int removeFrom = matchIdx;
    const int removeTo = pos;
    if (removeFrom >= 0 && removeTo <= static_cast<int>(result.size())) {
        result.erase(result.begin() + removeFrom, result.begin() + removeTo);
        result.insert(result.begin() + removeFrom, newLines.begin(), newLines.end());
    }
}

} // namespace

QString DiffApplier::apply(const QString &original, const QString &diff)
{
    const QStringList originalLines = splitKeepEmpty(original);
    std::vector<Hunk> hunks = parseHunks(diff);
    std::vector<QString> result(originalLines.begin(), originalLines.end());
    std::stable_sort(hunks.begin(), hunks.end(),
                     [](const Hunk &a, const Hunk &b) { return a.originalStart > b.originalStart; });
    for (const Hunk &h : hunks) applyHunk(result, h);
    QString out;
    for (size_t i = 0; i < result.size(); ++i) {
        if (i) out += '\n';
        out += result[i];
    }
    return out;
}

QList<DiffApplier::ChangePreview> DiffApplier::previewReplacements(const QString &diff)
{
    QList<ChangePreview> previews;
    const std::vector<Hunk> hunks = parseHunks(diff);
    for (const Hunk &hunk : hunks) {
        QString sb;
        ChangePreview p;
        for (const Operation &op : hunk.operations) {
            switch (op.type) {
            case OpType::Context:
                sb += op.content + '\n';
                p.lines.append({LineKind::Context, op.content});
                break;
            case OpType::Add:
                sb += op.content + '\n';
                p.lines.append({LineKind::Added, op.content});
                p.added++;
                break;
            case OpType::Remove:
                p.removed++;
                break;
            }
        }
        if (sb.endsWith('\n')) sb.chop(1);
        p.replacement = sb;
        if (p.added == 0 && p.removed == 0) continue;
        previews.append(std::move(p));
    }
    return previews;
}

} // namespace aichat
