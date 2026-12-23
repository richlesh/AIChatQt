// (c) 2026 Glowing Cat Software
#pragma once

#include <QList>
#include <QString>

namespace aichat {
namespace chathtml {

struct AutolinkSpan {
    enum Kind { Text, Url, Email };
    int begin = 0;
    int end = 0;   ///< exclusive
    Kind kind = Text;
};

/// Splits `input` into plain-text and link spans (URL and EMAIL types), like
/// LinkExtractor.extractSpans of nibor autolink 0.11.0 as used by commonmark-ext-autolink.
QList<AutolinkSpan> autolinkSpans(const QString &input);

}  // namespace chathtml
}  // namespace aichat
