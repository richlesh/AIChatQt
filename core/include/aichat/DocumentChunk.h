// (c) 2026 Glowing Cat Software
#pragma once
#include <QString>

namespace aichat {

/// A chunk of document text with its source label (Java record DocumentChunk).
struct DocumentChunk {
    QString source;
    QString text;
    bool operator==(const DocumentChunk &o) const { return source == o.source && text == o.text; }
};

}  // namespace aichat
