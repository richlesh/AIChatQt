// (c) 2026 Glowing Cat Software
// STUB: replaced by the Stage 2 implementation.
#include "aichat/TrustStore.h"

#include <QSslConfiguration>

namespace aichat {

TrustStore::Result TrustStore::load(const QString &, const QString &, const QString &) {
    return {{}, QStringLiteral("TrustStore support not implemented")};
}

bool TrustStore::installAsDefault(const QList<QSslCertificate> &certs) {
    if (certs.isEmpty()) return false;
    QSslConfiguration cfg = QSslConfiguration::defaultConfiguration();
    cfg.setCaCertificates(certs);
    QSslConfiguration::setDefaultConfiguration(cfg);
    return true;
}

}  // namespace aichat
