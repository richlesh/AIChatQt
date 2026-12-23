// Port of DiffApplier.java: applies unified-diff patches to text.
#pragma once

#include <QList>
#include <QString>
#include <stdexcept>

namespace aichat {

/// Thrown when a diff cannot be applied (Java: DiffApplier.DiffException). Also thrown for a
/// hunk header number that overflows int (Java: NumberFormatException, same message).
class DiffError : public std::runtime_error {
public:
    explicit DiffError(const QString &message)
        : std::runtime_error(message.toUtf8().constData()), m_message(message) {}
    QString message() const { return m_message; }
private:
    QString m_message;
};

class DiffApplier {
public:
    /// Applies a unified diff (hunks with @@ headers; file headers optional; falls back to a
    /// header-less freeform diff). Matching is by context at the suggested line, then within
    /// +/-50 lines, ignoring trailing whitespace; otherwise the header position is used.
    static QString apply(const QString &original, const QString &diff);

    enum class LineKind { Added, Context };

    struct PreviewLine {
        LineKind kind = LineKind::Context;
        QString text;
    };

    /// One hunk's post-change text (context + added lines, removed omitted).
    struct ChangePreview {
        QString replacement;
        QList<PreviewLine> lines;
        int added = 0;
        int removed = 0;
    };

    /// One preview per hunk that adds or removes something, in document order.
    static QList<ChangePreview> previewReplacements(const QString &diff);
};

} // namespace aichat
