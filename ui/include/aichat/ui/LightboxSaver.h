// (c) 2026 Glowing Cat Software
#pragma once
#include <QByteArray>
#include <QString>

class QWidget;

namespace aichat::ui {

/// Saves the image shown in the lightbox (lightbox.js) to a file the user picks. Port of
/// LightboxSaver.java. Images can be data:, file: or http(s): URLs; Mermaid diagrams arrive as
/// SVG markup.
class LightboxSaver {
public:
    static QString kindUrl() { return QStringLiteral("url"); }
    static QString kindSvg() { return QStringLiteral("svg"); }

    /// Asks where to save (QFileDialog) and writes the file. Downloads run asynchronously.
    static void save(QWidget *parent, const QString &kind, const QString &data, const QString &suggestedName);

    /// Writes data: / file: images and SVG markup synchronously. Returns false and sets *error on failure.
    /// http(s) addresses are not handled here (see save()); they report "Unsupported" in *error.
    static bool write(const QString &kind, const QString &data, const QString &targetPath, QString *error);

    static QByteArray decodeDataUrl(const QString &url, bool *ok = nullptr);
    static QString fileNameFor(const QString &url, const QString &suggested);
    /// A safe file name from `name`, or `fallback` when nothing usable is left.
    static QString sanitize(const QString &name, const QString &fallback);
    static QString withExtension(const QString &name, const QString &ext);
};

}  // namespace aichat::ui
