// (c) 2026 Glowing Cat Software
#pragma once
#include <QList>
#include <QSslCertificate>
#include <QString>

namespace aichat {

/// Reads the trusted certificates of a Java keystore (JKS, JCEKS, PKCS12). Fixed interface:
/// Stage 2 fills in the implementation in TrustStore.cpp.
class TrustStore {
public:
    struct Result {
        QList<QSslCertificate> certificates;
        QString error;  ///< empty on success
        bool ok() const { return error.isEmpty(); }
    };

    /// type: "JKS", "JCEKS", "PKCS12" (case-insensitive; Java's default is JKS). When a password is
    /// given and the format has an integrity check, it is verified (failure = error).
    static Result load(const QString &path, const QString &password, const QString &type);

    /// Replace the default CA set (QSslConfiguration::defaultConfiguration) with `certs`, as Java's
    /// javax.net.ssl.trustStore does. Returns false if certs is empty (nothing changed).
    static bool installAsDefault(const QList<QSslCertificate> &certs);
};

}  // namespace aichat
