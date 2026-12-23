// (c) 2026 Glowing Cat Software
// Private helpers of ChatSession: the text analysis of AIChatPanel.processResponse (fence handling,
// full replacement / diff detection). Pure functions, no Qt event loop needed.
#pragma once
#include <QString>

namespace aichat::detail {

/// Java String.trim(): strips every leading/trailing char <= U+0020 (not Unicode whitespace).
QString trimJava(const QString &s);

/// "\r\n" and "\r" become "\n".
QString normalizeNewlines(const QString &s);

/// Drops a markdown fence (4+ backticks or 3+ tildes, optionally labeled markdown/md) whose only
/// content is one inner ```lang block. Java: AIChatPanel.unwrapNestedCodeFences.
QString unwrapNestedCodeFences(const QString &text);

/// Index of the last "\n```" after blockStart that ends a line, or -1. Java: findClosingFence.
int findClosingFence(const QString &text, int blockStart);

/// Index of the "\n" before a closing fence of exactly `fence` backticks, or -1.
int findClosingFenceExact(const QString &text, int blockStart, const QString &fence);

struct ParsedResponse {
    enum class Kind { Plain, FullReplacement, Diff };
    Kind kind = Kind::Plain;
    QString response;     ///< the (possibly unwrapped) response text, for Plain
    QString newSource;    ///< FullReplacement: the new document text
    QString explanation;  ///< FullReplacement / Diff: text around the block, may be empty
    QString diff;         ///< Diff: the unified diff
};

/// Java processResponse analysis. contentType other than "text"/"markdown" unwraps nested fences first.
ParsedResponse parseResponse(const QString &response, const QString &contentType);

}  // namespace aichat::detail
