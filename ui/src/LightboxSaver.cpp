// (c) 2026 Glowing Cat Software
#include "aichat/ui/LightboxSaver.h"

#include "aichat/ui/UiStrings.h"

#include <QDir>
#include <memory>
#include <QFile>
#include <QFileDialog>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include <QWidget>

namespace aichat::ui {

namespace {

constexpr qint64 kMaxDownloadBytes = 200LL * 1024 * 1024;

QString stripQuery(const QString &url) {
    int end = url.size();
    const int q = url.indexOf(QLatin1Char('?'));
    const int h = url.indexOf(QLatin1Char('#'));
    if (q >= 0) end = qMin(end, q);
    if (h >= 0) end = qMin(end, h);
    return url.left(end);
}

QString extensionFor(const QString &mime) {
    if (mime == QLatin1String("image/jpeg") || mime == QLatin1String("image/jpg")) return QStringLiteral("jpg");
    if (mime == QLatin1String("image/svg+xml")) return QStringLiteral("svg");
    if (mime == QLatin1String("image/gif")) return QStringLiteral("gif");
    if (mime == QLatin1String("image/webp")) return QStringLiteral("webp");
    if (mime == QLatin1String("image/bmp")) return QStringLiteral("bmp");
    return QStringLiteral("png");
}

QString percentDecode(const QString &s) {
    // Java: URLDecoder.decode(s.replace("+", "%2B")): '+' stays '+'.
    QString t = s;
    t.replace(QLatin1Char('+'), QStringLiteral("%2B"));
    return QUrl::fromPercentEncoding(t.toUtf8());
}

void download(QWidget *parent, const QString &url, const QString &target) {
    auto *nam = new QNetworkAccessManager;
    QNetworkRequest req{QUrl(url)};
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Mozilla/5.0 (PurplePlatypus)"));
    req.setTransferTimeout(60000);
    QNetworkReply *reply = nam->get(req);
    auto *file = new QSaveFile(target, reply);
    const bool opened = file->open(QIODevice::WriteOnly);
    auto fail = [parent](const QString &why) {
        QMessageBox::warning(parent, strings::lightboxSaveTitle(), strings::lightboxSaveFailed(why));
    };
    if (!opened) {
        fail(file->errorString());
        reply->abort();
        reply->deleteLater();
        nam->deleteLater();
        return;
    }
    auto total = std::make_shared<qint64>(0);
    auto failed = std::make_shared<QString>();
    QObject::connect(reply, &QNetworkReply::readyRead, reply, [reply, file, total, failed]() {
        const QByteArray chunk = reply->readAll();
        *total += chunk.size();
        if (*total > kMaxDownloadBytes) {
            *failed = QStringLiteral("The image is too large.");
            reply->abort();
            return;
        }
        file->write(chunk);
    });
    QObject::connect(reply, &QNetworkReply::finished, reply, [reply, file, nam, failed, fail]() {
        QString err = *failed;
        if (err.isEmpty() && reply->error() != QNetworkReply::NoError) err = reply->errorString();
        if (err.isEmpty()) {
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (status / 100 != 2) err = QStringLiteral("HTTP %1").arg(status);
        }
        if (err.isEmpty()) {
            file->write(reply->readAll());
            if (!file->commit()) err = file->errorString();
        } else {
            file->cancelWriting();
        }
        if (!err.isEmpty()) fail(err);
        reply->deleteLater();
        nam->deleteLater();
    });
}

}  // namespace

QByteArray LightboxSaver::decodeDataUrl(const QString &url, bool *ok) {
    if (ok) *ok = false;
    const int comma = url.indexOf(QLatin1Char(','));
    if (comma < 0) return {};
    const QString meta = url.mid(5, comma - 5).toLower();
    const QString payload = url.mid(comma + 1);
    if (ok) *ok = true;
    if (meta.endsWith(QLatin1String(";base64")))
        return QByteArray::fromBase64(payload.toLatin1(), QByteArray::Base64Encoding | QByteArray::IgnoreBase64DecodingErrors);
    return percentDecode(payload).toUtf8();
}

QString LightboxSaver::sanitize(const QString &name, const QString &fallback) {
    if (name.isNull()) return fallback;
    static const QRegularExpression bad(QStringLiteral("[\\\\/:*?\"<>|\\x{0000}-\\x{001F}\\x{007F}]"));
    QString s = name;
    s.replace(bad, QStringLiteral("_"));
    s = s.trimmed();
    static const QRegularExpression leadingDots(QStringLiteral("^\\.+"));
    s.remove(leadingDots);
    if (s.size() > 120) s.truncate(120);
    return s.isEmpty() ? fallback : s;
}

QString LightboxSaver::withExtension(const QString &name, const QString &ext) {
    const QString lower = name.toLower();
    if (lower.endsWith(QLatin1Char('.') + ext) || (ext == QLatin1String("jpg") && lower.endsWith(QLatin1String(".jpeg"))))
        return name;
    static const QRegularExpression imgExt(QStringLiteral("\\.(png|jpe?g|gif|svg|webp|bmp)$"),
                                           QRegularExpression::CaseInsensitiveOption);
    QString base = name;
    base.remove(imgExt);
    return base + QLatin1Char('.') + ext;
}

QString LightboxSaver::fileNameFor(const QString &url, const QString &suggested) {
    const QString lower = url.toLower();
    if (lower.startsWith(QLatin1String("data:"))) {
        const int end = lower.indexOf(QLatin1Char(';'));
        const int comma = lower.indexOf(QLatin1Char(','));
        const int stop = (end > 0 && end < comma) ? end : qMax(5, comma);
        const QString mime = lower.mid(5, stop - 5);
        return withExtension(sanitize(suggested, QStringLiteral("image")), extensionFor(mime));
    }
    const QString path = stripQuery(url);
    const int slash = path.lastIndexOf(QLatin1Char('/'));
    const QString last = percentDecode(slash >= 0 ? path.mid(slash + 1) : path);
    const QString name = sanitize(last, QString());
    if (name.isEmpty() || !name.contains(QLatin1Char('.')))
        return withExtension(sanitize(suggested, name.isEmpty() ? QStringLiteral("image") : name), QStringLiteral("png"));
    return name;
}

bool LightboxSaver::write(const QString &kind, const QString &data, const QString &targetPath, QString *error) {
    auto fail = [error](const QString &why) {
        if (error) *error = why;
        return false;
    };
    QByteArray bytes;
    if (kind == kindSvg()) {
        const QString svg = data.startsWith(QLatin1String("<?xml"))
                                ? data
                                : QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n") + data;
        bytes = svg.toUtf8();
    } else {
        const QString lower = data.toLower();
        if (lower.startsWith(QLatin1String("data:"))) {
            bool ok = false;
            bytes = decodeDataUrl(data, &ok);
            if (!ok) return fail(QStringLiteral("Malformed data URL"));
        } else if (lower.startsWith(QLatin1String("file:"))) {
            const QString src = QUrl(stripQuery(data)).toLocalFile();
            QFile in(src);
            if (src.isEmpty() || !in.open(QIODevice::ReadOnly)) return fail(src + QStringLiteral(": cannot read"));
            bytes = in.readAll();
        } else {
            return fail(QStringLiteral("Unsupported image address: ") + data);
        }
    }
    QSaveFile out(targetPath);
    if (!out.open(QIODevice::WriteOnly)) return fail(out.errorString());
    out.write(bytes);
    if (!out.commit()) return fail(out.errorString());
    return true;
}

void LightboxSaver::save(QWidget *parent, const QString &kind, const QString &data, const QString &suggestedName) {
    if (data.isEmpty()) return;
    const QString name = kind == kindSvg() ? withExtension(sanitize(suggestedName, QStringLiteral("diagram")), QStringLiteral("svg"))
                                           : fileNameFor(data, suggestedName);
    QString dir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (dir.isEmpty() || !QDir(dir).exists()) dir = QDir::homePath();
    const QString target =
        QFileDialog::getSaveFileName(parent, strings::lightboxSaveTitle(), QDir(dir).filePath(name));
    if (target.isEmpty()) return;
    const QString lower = data.toLower();
    if (kind != kindSvg() && (lower.startsWith(QLatin1String("http://")) || lower.startsWith(QLatin1String("https://")))) {
        download(parent, data, target);
        return;
    }
    QString err;
    if (!write(kind, data, target, &err))
        QMessageBox::warning(parent, strings::lightboxSaveTitle(), strings::lightboxSaveFailed(err));
}

}  // namespace aichat::ui
