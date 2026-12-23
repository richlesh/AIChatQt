// (c) 2026 Glowing Cat Software
#include "aichat/TrustStore.h"

#include "TrustStoreInternal.h"

#include <QCryptographicHash>
#include <QFile>
#include <QSslConfiguration>

namespace aichat {
namespace detail {

QSslCertificate parseCert(const QByteArray &der) {
    QSslCertificate c(der, QSsl::Der);
    if (c.isNull()) fail(QStringLiteral("Invalid X.509 certificate in keystore"));
    return c;
}

void addUnique(QList<QSslCertificate> &out, QSet<QByteArray> &seen, const QSslCertificate &c) {
    const QByteArray d = c.digest(QCryptographicHash::Sha256);
    if (seen.contains(d)) return;
    seen.insert(d);
    out.append(c);
}

}  // namespace detail

namespace {

using namespace detail;

bool isJksMagic(quint32 m) { return m == 0xFEEDFEED || m == 0xCECECECE; }

// JKS (0xFEEDFEED) and JCEKS (0xCECECECE). Like Java's trust manager factory, trusted certificate
// entries are trusted, and for private key entries only chain[0]; the rest of the chain is not.
void parseJks(const QByteArray &data, const QString &password, QList<QSslCertificate> &out) {
    if (data.size() < 12 + 20) fail(QStringLiteral("Unexpected end of keystore data"));
    Cursor c(data, data.size() - 20);
    const quint32 magic = c.u4();
    if (!isJksMagic(magic)) fail(msgInvalidFormat());
    const bool jceks = magic == 0xCECECECE;
    const quint32 version = c.u4();
    if (version != 1 && version != 2) fail(QStringLiteral("Unsupported keystore version"));
    const quint32 count = c.u4();

    QSet<QByteArray> seen;
    auto readCert = [&]() {
        if (version == 2) {
            const quint32 n = c.u2();
            if (c.bytes(n) != "X.509") fail(QStringLiteral("Unsupported certificate type"));
        }
        const quint32 len = c.u4();
        return parseCert(c.bytes(len));
    };
    for (quint32 i = 0; i < count; ++i) {
        const quint32 tag = c.u4();
        if (tag == 1) {  // private key entry
            c.skipUtf();
            c.skip(8);
            c.skip(c.u4());  // encrypted PKCS#8 key (length-prefixed in JKS and JCEKS alike)
            const quint32 chain = c.u4();
            for (quint32 k = 0; k < chain; ++k) {
                QSslCertificate cert = readCert();
                if (k == 0) addUnique(out, seen, cert);
            }
        } else if (tag == 2) {  // trusted certificate entry
            c.skipUtf();
            c.skip(8);
            addUnique(out, seen, readCert());
        } else if (tag == 3 && jceks) {  // secret key entry
            c.skipUtf();
            c.skip(8);
            SerialSkipper(c).skipStream();
        } else {
            fail(QStringLiteral("Unrecognized keystore entry: %1").arg(tag));
        }
    }
    if (c.remaining() != 0) fail(msgInvalidFormat());

    if (!password.isEmpty()) {  // Java skips the check for a null password
        QCryptographicHash h(QCryptographicHash::Sha1);
        QByteArray pw;
        for (QChar ch : password) {
            pw.append(static_cast<char>(ch.unicode() >> 8));
            pw.append(static_cast<char>(ch.unicode() & 0xFF));
        }
        h.addData(pw);
        h.addData(QByteArrayView("Mighty Aphrodite"));
        h.addData(QByteArrayView(data.constData(), data.size() - 20));
        if (h.result() != data.right(20)) fail(msgTampered());
    }
}

}  // namespace

TrustStore::Result TrustStore::load(const QString &path, const QString &password, const QString &type) {
    const QString t = type.trimmed().toUpper();
    if (t != "JKS" && t != "JCEKS" && t != "PKCS12" && t != "PKCS-12" && t != "PFX")
        return {{}, QStringLiteral("Unsupported keystore type: %1").arg(type)};
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {{}, QStringLiteral("Cannot read keystore %1: %2").arg(path, f.errorString())};
    const QByteArray data = f.readAll();
    f.close();
    Result r;
    try {
        if (data.size() < 4) fail(QStringLiteral("Unexpected end of keystore data"));
        const quint32 magic = (static_cast<quint32>(static_cast<quint8>(data[0])) << 24) |
                              (static_cast<quint32>(static_cast<quint8>(data[1])) << 16) |
                              (static_cast<quint32>(static_cast<quint8>(data[2])) << 8) |
                              static_cast<quint32>(static_cast<quint8>(data[3]));
        // Like the JDK's dual-format key stores, the real format is detected from the content.
        if (isJksMagic(magic)) parseJks(data, password, r.certificates);
        else if (static_cast<quint8>(data[0]) == 0x30) parsePkcs12(data, password, r.certificates);
        else fail(msgInvalidFormat());
    } catch (const StoreError &e) {
        return {{}, e.text()};
    }
    return r;
}

bool TrustStore::installAsDefault(const QList<QSslCertificate> &certs) {
    if (certs.isEmpty()) return false;
    QSslConfiguration cfg = QSslConfiguration::defaultConfiguration();
    cfg.setCaCertificates(certs);
    QSslConfiguration::setDefaultConfiguration(cfg);
    return true;
}

}  // namespace aichat
