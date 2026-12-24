// (c) 2026 Glowing Cat Software
#include "../src/TrustStoreAes.h"
#include "MockHttpServer.h"
#include "aichat/ConfigPaths.h"
#include "aichat/GenericVendorConfig.h"
#include "aichat/HttpClient.h"
#include "aichat/TrustStore.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSslConfiguration>
#include <QTemporaryDir>
#include <QSslKey>
#include <QSslSocket>
#include <QTcpServer>
#include <QtTest>

using namespace aichat;

namespace {

const QString kPw = QStringLiteral("changeit");

QString fx(const QString &name) {
    const QString p = QFINDTESTDATA("data/truststore/" + name);
    return p;
}

QByteArray readAll(const QString &name) {
    QFile f(fx(name));
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

QByteArray sha256Of(const QSslCertificate &c) { return c.digest(QCryptographicHash::Sha256); }

QByteArray sha256Der(const QString &derFile) { return QCryptographicHash::hash(readAll(derFile), QCryptographicHash::Sha256); }

QSet<QByteArray> digests(const QList<QSslCertificate> &l) {
    QSet<QByteArray> s;
    for (const auto &c : l) s.insert(sha256Of(c));
    return s;
}

QSet<QByteArray> expected(const QStringList &ders) {
    QSet<QByteArray> s;
    for (const auto &d : ders) s.insert(sha256Der(d));
    return s;
}

// Minimal HTTPS responder on the test thread (HttpClient::send spins an event loop on the same thread).
class TlsServer : public QTcpServer {
public:
    QSslKey key;
    QSslCertificate cert;
    QList<QSslCertificate> chain;
    QByteArray response = "HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\nok";
protected:
    void incomingConnection(qintptr fd) override {
        auto *s = new QSslSocket(this);
        s->setSocketDescriptor(fd);
        s->setLocalCertificate(cert);
        s->setPrivateKey(key);
        connect(s, &QSslSocket::readyRead, s, [this, s] {
            if (!s->peek(4).startsWith("GET")) return;
            if (!s->readAll().contains("\r\n\r\n")) return;
            s->write(response);
            s->disconnectFromHost();
        });
        connect(s, &QSslSocket::disconnected, s, &QObject::deleteLater);
        s->startServerEncryption();
    }
};

}  // namespace

class TrustStoreTest : public QObject {
    Q_OBJECT
private slots:
    void aesFips197Vectors() {
        auto hex = [](const char *h) { return QByteArray::fromHex(h); };
        QByteArray out;
        const QByteArray pt = hex("00112233445566778899aabbccddeeff");
        QVERIFY(detail::aesEcbDecryptBlock(hex("000102030405060708090a0b0c0d0e0f"), hex("69c4e0d86a7b0430d8cdb78070b4c55a"), &out));
        QCOMPARE(out, pt);
        QVERIFY(detail::aesEcbDecryptBlock(hex("000102030405060708090a0b0c0d0e0f1011121314151617"), hex("dda97ca4864cdfe06eaf70a0ec0d7191"), &out));
        QCOMPARE(out, pt);
        QVERIFY(detail::aesEcbDecryptBlock(hex("000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f"), hex("8ea2b7ca516745bfeafc49904b496089"), &out));
        QCOMPARE(out, pt);
    }

    void aesCbcSp80038aVectors() {
        auto hex = [](const char *h) { return QByteArray::fromHex(h); };
        const QByteArray iv = hex("000102030405060708090a0b0c0d0e0f");
        const QByteArray pt = hex("6bc1bee22e409f96e93d7e117393172a" "ae2d8a571e03ac9c9eb76fac45af8e51");
        QByteArray out;
        QVERIFY(detail::aesCbcDecrypt(hex("2b7e151628aed2a6abf7158809cf4f3c"), iv,
                                      hex("7649abac8119b246cee98e9b12e9197d" "5086cb9b507219ee95db113a917678b2"), &out));
        QCOMPARE(out, pt);
        QVERIFY(detail::aesCbcDecrypt(hex("603deb1015ca71be2b73aef0857d77811f352c073b6108d72d9810a30914dff4"), iv,
                                      hex("f58c4c04d6e5f1ba779eabfb5f7bfbd6" "9cfc4e967edb808d679f777bc6702c7d"), &out));
        QCOMPARE(out, pt);
        QVERIFY(!detail::aesCbcDecrypt(QByteArray(5, 'k'), iv, QByteArray(16, 'c'), &out));
        QByteArray padded = QByteArray("abc") + QByteArray(13, char(13));
        QVERIFY(detail::pkcs7Unpad(&padded));
        QCOMPARE(padded, QByteArray("abc"));
        QByteArray bad = QByteArray(15, 'a') + char(2);
        QVERIFY(!detail::pkcs7Unpad(&bad));
    }

    void trustedCertsFromEachStoreType_data() {
        QTest::addColumn<QString>("file");
        QTest::addColumn<QString>("type");
        QTest::newRow("jks") << "trust.jks" << "JKS";
        QTest::newRow("jceks") << "trust.jceks" << "JCEKS";
        QTest::newRow("jks lowercase type") << "trust.jks" << "jks";
        QTest::newRow("pkcs12 encrypted+mac") << "trust.p12" << "PKCS12";
        QTest::newRow("pkcs12 no protection") << "trust-plain.p12" << "PKCS12";
    }
    void trustedCertsFromEachStoreType() {
        QFETCH(QString, file);
        QFETCH(QString, type);
        const auto r = TrustStore::load(fx(file), kPw, type);
        QVERIFY2(r.ok(), qPrintable(r.error));
        QCOMPARE(r.certificates.size(), 2);
        QCOMPARE(digests(r.certificates), expected({"ca.der", "other.der"}));
    }

    void noPasswordSkipsIntegrityCheck_data() {
        QTest::addColumn<QString>("file");
        QTest::newRow("jks") << "trust.jks";
        QTest::newRow("jceks") << "trust.jceks";
        QTest::newRow("pkcs12 mac") << "trust-plain.p12";
    }
    void noPasswordSkipsIntegrityCheck() {
        QFETCH(QString, file);
        const auto r = TrustStore::load(fx(file), QString(), "JKS");
        QVERIFY2(r.ok(), qPrintable(r.error));
        QCOMPARE(r.certificates.size(), 2);
    }

    void keyEntriesTrustOnlyChainHead_data() {
        QTest::addColumn<QString>("file");
        QTest::addColumn<QString>("type");
        QTest::newRow("jks") << "mixed.jks" << "JKS";
        QTest::newRow("jceks") << "mixed.jceks" << "JCEKS";
        QTest::newRow("pkcs12") << "mixed.p12" << "PKCS12";
    }
    void keyEntriesTrustOnlyChainHead() {
        // Java's trust manager trusts trustedCertEntry certs plus chain[0] of key entries.
        QFETCH(QString, file);
        QFETCH(QString, type);
        const auto r = TrustStore::load(fx(file), kPw, type);
        QVERIFY2(r.ok(), qPrintable(r.error));
        QCOMPARE(digests(r.certificates), expected({"ca.der", "key.der"}));
    }

    void serverStoreTrustsOnlyLeaf() {
        const auto r = TrustStore::load(fx("server.p12"), kPw, "PKCS12");
        QVERIFY2(r.ok(), qPrintable(r.error));
        QCOMPARE(r.certificates.size(), 1);
        QCOMPARE(r.certificates[0].subjectInfo(QSslCertificate::CommonName), QStringList{"localhost"});
    }

    void wrongPasswordFails_data() {
        QTest::addColumn<QString>("file");
        QTest::addColumn<QString>("message");
        QTest::newRow("jks") << "trust.jks" << "Keystore was tampered with, or password was incorrect";
        QTest::newRow("jceks") << "trust.jceks" << "Keystore was tampered with, or password was incorrect";
        QTest::newRow("pkcs12 mac") << "trust.p12" << "keystore password was incorrect";
    }
    void wrongPasswordFails() {
        QFETCH(QString, file);
        QFETCH(QString, message);
        const auto r = TrustStore::load(fx(file), "wrong", "PKCS12");
        QVERIFY(!r.ok());
        QVERIFY(r.certificates.isEmpty());
        QCOMPARE(r.error, message);
    }

    void tamperedByteFails_data() {
        QTest::addColumn<QString>("file");
        QTest::newRow("jks") << "trust.jks";
        QTest::newRow("jceks") << "trust.jceks";
        QTest::newRow("pkcs12") << "trust.p12";
    }
    void tamperedByteFails() {
        QFETCH(QString, file);
        QTemporaryDir dir;
        const QByteArray orig = readAll(file);
        QVERIFY(!orig.isEmpty());
        // Flip a byte inside a certificate body (about 3/4 in) so the structure stays parseable
        // where possible; the integrity check or the parser must still reject it.
        for (int where : {int(orig.size() * 3 / 4), int(orig.size() - 5)}) {
            QByteArray t = orig;
            t[where] = static_cast<char>(t[where] ^ 0x01);
            const QString p = dir.filePath("t.bin");
            QFile f(p);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            f.write(t);
            f.close();
            const auto r = TrustStore::load(p, kPw, "JKS");
            QVERIFY2(!r.ok(), qPrintable(file + " at " + QString::number(where)));
            QVERIFY(r.certificates.isEmpty());
        }
    }

    void truncatedFilesFailWithoutCrashing_data() {
        QTest::addColumn<QString>("file");
        QTest::newRow("jks") << "trust.jks";
        QTest::newRow("jceks") << "mixed.jceks";
        QTest::newRow("pkcs12") << "trust.p12";
        QTest::newRow("pkcs12 plain") << "mixed.p12";
    }
    void truncatedFilesFailWithoutCrashing() {
        QFETCH(QString, file);
        QTemporaryDir dir;
        const QByteArray orig = readAll(file);
        const QString p = dir.filePath("t.bin");
        for (int len : {0, 1, 3, 4, 11, 12, 30, int(orig.size() / 2), int(orig.size() - 1)}) {
            QFile f(p);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            f.write(orig.left(len));
            f.close();
            for (const QString &pw : {kPw, QString()}) {
                const auto r = TrustStore::load(p, pw, "JKS");
                QVERIFY2(!r.ok(), qPrintable(file + " len " + QString::number(len)));
                QVERIFY(r.certificates.isEmpty());
            }
        }
    }

    void badInputs() {
        QVERIFY(!TrustStore::load(QDir(QFileInfo(fx("generate.sh")).path()).filePath("missing.jks"), kPw, "JKS").ok());
        QVERIFY(!TrustStore::load(fx("trust.jks"), kPw, "BKS").ok());
        QVERIFY(!TrustStore::load(fx("generate.sh"), kPw, "JKS").ok());
    }

    void jceksSecretKeyEntriesAreSkipped() {
        // Secret keys are serialized SealedObjects without a length prefix; skipping must stay in sync.
        for (const QString &pw : {kPw, QString()}) {
            const auto r = TrustStore::load(fx("secret.jceks"), pw, "JCEKS");
            QVERIFY2(r.ok(), qPrintable(r.error));
            QCOMPARE(digests(r.certificates), expected({"ca.der"}));
        }
    }

    void installAsDefaultSemantics() {
        QVERIFY(!TrustStore::installAsDefault({}));
    }


    // Loads the fixture TLS identity into `server`; skips when the TLS backend cannot.
    bool loadServer(TlsServer &server) {
        QFile p12(fx("server.p12"));
        if (!p12.open(QIODevice::ReadOnly)) return false;
        QSslKey key;
        QSslCertificate cert;
        QList<QSslCertificate> extra;
        if (!QSslCertificate::importPkcs12(&p12, &key, &cert, &extra, kPw.toUtf8()) || key.isNull() || cert.isNull())
            return false;
        server.key = key;
        server.cert = cert;
        return server.listen(QHostAddress::LocalHost, 0);
    }

    void unloadableTrustStoreFailsClosed() {
        if (!QSslSocket::supportsSsl()) QSKIP("TLS backend not available in this environment");
        TlsServer server;
        if (!loadServer(server)) QSKIP("TLS backend cannot import the PKCS12 server identity");
        HttpRequest req;
        req.url = QUrl(QString("https://127.0.0.1:%1/").arg(server.serverPort()));
        req.timeoutMs = 15000;

        QTemporaryDir home;
        (void)GenericVendorConfig::defaultYaml();
        ConfigPaths::setHomeOverride(home.path());
        const QSslConfiguration saved = QSslConfiguration::defaultConfiguration();

        // Start from a trusting configuration (fixture CA installed) so that a fail-closed result is visible.
        const auto trust = TrustStore::load(fx("trust.jks"), kPw, "JKS");
        QVERIFY2(trust.ok(), qPrintable(trust.error));
        QVERIFY(TrustStore::installAsDefault(trust.certificates));
        QCOMPARE(makeDefaultHttpClient()->send(req).status, 200);

        // Wrong password: Java's SSLContext would fail every handshake; so do we.
        QVERIFY(GenericVendorConfig::saveYamlString("TrustStore:\n  Path: " + fx("trust.p12") + "\n  Password: wrong\n  Type: PKCS12\n"));
        QVERIFY(!GenericVendorConfig::applyTrustStore());
        QVERIFY(!GenericVendorConfig::lastTrustStoreError().isEmpty());
        QVERIFY(QSslConfiguration::defaultConfiguration().caCertificates().isEmpty());
        const auto failed = makeDefaultHttpClient()->send(req);
        QVERIFY2(failed.status == 0 && !failed.error.isEmpty(), "HTTPS must fail with an unusable trust store");

        // A missing file is ignored (nothing installed, no error text).
        QVERIFY(GenericVendorConfig::saveYamlString("TrustStore:\n  Path: " + home.path() + "/nope.jks\n  Password: x\n"));
        QVERIFY(!GenericVendorConfig::applyTrustStore());
        QVERIFY(GenericVendorConfig::lastTrustStoreError().isEmpty());

        // A good store clears the error and works.
        QVERIFY(GenericVendorConfig::saveYamlString("TrustStore:\n  Path: " + fx("trust.jks") + "\n  Password: changeit\n"));
        QVERIFY(GenericVendorConfig::applyTrustStore());
        QVERIFY(GenericVendorConfig::lastTrustStoreError().isEmpty());
        QCOMPARE(makeDefaultHttpClient()->send(req).status, 200);

        QSslConfiguration::setDefaultConfiguration(saved);
        ConfigPaths::setHomeOverride(QString());
    }

    void blankPasswordIsNoPassword() {
        QTemporaryDir home;
        (void)GenericVendorConfig::defaultYaml();
        ConfigPaths::setHomeOverride(home.path());
        QVERIFY(GenericVendorConfig::saveYamlString("TrustStore:\n  Path: /x/y.jks\n  Password: \"   \"\n"));
        QVERIFY(GenericVendorConfig::trustStoreSettings().password.isEmpty());
        ConfigPaths::setHomeOverride(QString());
    }

    void httpsToHttpRedirectIsNotFollowed() {
        if (!QSslSocket::supportsSsl()) QSKIP("TLS backend not available in this environment");
        MockHttpServer plain;
        QVERIFY(plain.isListening());
        plain.setHandler([](const MockRequest &) { return MockReply{200, "plain", {}}; });
        TlsServer server;
        if (!loadServer(server)) QSKIP("TLS backend cannot import the PKCS12 server identity");
        server.response = "HTTP/1.1 302 Found\r\nLocation: " + plain.baseUrl().toUtf8()
                          + "/t\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
        const QSslConfiguration saved = QSslConfiguration::defaultConfiguration();
        const auto trust = TrustStore::load(fx("trust.jks"), kPw, "JKS");
        QVERIFY(TrustStore::installAsDefault(trust.certificates));
        HttpRequest req;
        req.url = QUrl(QString("https://127.0.0.1:%1/").arg(server.serverPort()));
        req.timeoutMs = 15000;
        req.followRedirects = true;
        const auto resp = makeDefaultHttpClient()->send(req);
        QSslConfiguration::setDefaultConfiguration(saved);
        QCOMPARE(resp.status, 302);                 // returned as is, like Java
        QCOMPARE(plain.requests().size(), 0);       // the http:// target was never contacted
    }

    void endToEndTrustStoreReplacesDefaultRoots() {
        if (!QSslSocket::supportsSsl()) QSKIP("TLS backend not available in this environment");

        QFile p12(fx("server.p12"));
        QVERIFY(p12.open(QIODevice::ReadOnly));
        TlsServer server;
        QSslKey key;
        QSslCertificate cert;
        QList<QSslCertificate> extra;
        if (!QSslCertificate::importPkcs12(&p12, &key, &cert, &extra, kPw.toUtf8()) || key.isNull() || cert.isNull())
            QSKIP("TLS backend cannot import the PKCS12 server identity");
        server.key = key;
        server.cert = cert;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));

        HttpRequest req;
        req.url = QUrl(QString("https://127.0.0.1:%1/").arg(server.serverPort()));
        req.timeoutMs = 15000;

        // Without the fixture CA the self-made leaf must be rejected.
        auto before = makeDefaultHttpClient()->send(req);
        QVERIFY2(!before.error.isEmpty() && before.status == 0, "expected a certificate error before installing the trust store");

        const auto trust = TrustStore::load(fx("trust.jks"), kPw, "JKS");
        QVERIFY2(trust.ok(), qPrintable(trust.error));
        const QSslConfiguration saved = QSslConfiguration::defaultConfiguration();
        QVERIFY(TrustStore::installAsDefault(trust.certificates));
        auto after = makeDefaultHttpClient()->send(req);
        QSslConfiguration::setDefaultConfiguration(saved);
        QVERIFY2(after.status != 0, qPrintable("handshake failed: " + after.error));
        QCOMPARE(after.status, 200);
        QCOMPARE(after.body, QByteArray("ok"));
    }
};

QTEST_GUILESS_MAIN(TrustStoreTest)
#include "test_truststore.moc"
