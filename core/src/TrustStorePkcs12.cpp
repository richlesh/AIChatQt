// (c) 2026 Glowing Cat Software
// Minimal PKCS12 reader for trust stores: DER walker, PKCS12 KDF / PBKDF2 / PBMAC1 MAC check, PBES2+AES-CBC.
#include "TrustStoreAes.h"
#include "TrustStoreInternal.h"

#include <QCryptographicHash>
#include <QMessageAuthenticationCode>
#include <QPasswordDigestor>

#include <optional>

namespace aichat::detail {
namespace {

QString badStructure() { return QStringLiteral("Invalid PKCS12 structure"); }
QString unsupportedEnc(const QString &oid) { return QStringLiteral("unsupported PKCS12 encryption %1").arg(oid); }

struct Tlv {
    quint8 tag = 0;
    QByteArray content;
};

class Der {
public:
    explicit Der(const QByteArray &d) : d_(d) {}
    bool atEnd() const { return pos_ >= d_.size(); }
    Tlv next() {
        if (atEnd()) fail(badStructure());
        Tlv t;
        t.tag = static_cast<quint8>(d_[pos_++]);
        if ((t.tag & 0x1F) == 0x1F || pos_ >= d_.size()) fail(badStructure());
        const quint8 l = static_cast<quint8>(d_[pos_++]);
        qsizetype len = l;
        if (l & 0x80) {
            const int n = l & 0x7F;
            if (n == 0) fail(QStringLiteral("Unsupported PKCS12 encoding (indefinite length)"));
            if (n > 4 || pos_ + n > d_.size()) fail(badStructure());
            len = 0;
            for (int i = 0; i < n; ++i) len = (len << 8) | static_cast<quint8>(d_[pos_++]);
        }
        if (len < 0 || len > d_.size() - pos_) fail(badStructure());
        t.content = d_.mid(pos_, len);
        pos_ += len;
        return t;
    }
    Tlv expect(quint8 tag) {
        Tlv t = next();
        if (t.tag != tag) fail(badStructure());
        return t;
    }

private:
    const QByteArray &d_;
    qsizetype pos_ = 0;
};

constexpr quint8 kSeq = 0x30, kSet = 0x31, kOid = 0x06, kInt = 0x02, kOct = 0x04, kCtx0 = 0xA0;

QString oidString(const QByteArray &b) {
    if (b.isEmpty()) return {};
    const quint8 first = static_cast<quint8>(b[0]);
    QString s = QString::number(first / 40) + '.' + QString::number(first % 40);
    quint64 v = 0;
    for (qsizetype i = 1; i < b.size(); ++i) {
        const quint8 x = static_cast<quint8>(b[i]);
        v = (v << 7) | (x & 0x7F);
        if (!(x & 0x80)) { s += '.' + QString::number(v); v = 0; }
    }
    return s;
}

qint64 intValue(const QByteArray &b) {
    qint64 v = 0;
    for (char ch : b) v = (v << 8) | static_cast<quint8>(ch);
    return v;
}

// OCTET STRING value, tolerating the constructed (BER) form.
QByteArray octets(const Tlv &t) {
    if (t.tag == kOct) return t.content;
    if (t.tag == (kOct | 0x20)) {
        QByteArray all;
        Der d(t.content);
        while (!d.atEnd()) all += octets(d.next());
        return all;
    }
    fail(badStructure());
}

struct HashInfo { QCryptographicHash::Algorithm alg; int outLen; int block; };

std::optional<HashInfo> hashForDigestOid(const QString &o) {
    if (o == "1.3.14.3.2.26") return HashInfo{QCryptographicHash::Sha1, 20, 64};
    if (o == "2.16.840.1.101.3.4.2.4") return HashInfo{QCryptographicHash::Sha224, 28, 64};
    if (o == "2.16.840.1.101.3.4.2.1") return HashInfo{QCryptographicHash::Sha256, 32, 64};
    if (o == "2.16.840.1.101.3.4.2.2") return HashInfo{QCryptographicHash::Sha384, 48, 128};
    if (o == "2.16.840.1.101.3.4.2.3") return HashInfo{QCryptographicHash::Sha512, 64, 128};
    return std::nullopt;
}

std::optional<HashInfo> hashForHmacOid(const QString &o) {
    if (o == "1.2.840.113549.2.7") return hashForDigestOid("1.3.14.3.2.26");
    if (o == "1.2.840.113549.2.8") return hashForDigestOid("2.16.840.1.101.3.4.2.4");
    if (o == "1.2.840.113549.2.9") return hashForDigestOid("2.16.840.1.101.3.4.2.1");
    if (o == "1.2.840.113549.2.10") return hashForDigestOid("2.16.840.1.101.3.4.2.2");
    if (o == "1.2.840.113549.2.11") return hashForDigestOid("2.16.840.1.101.3.4.2.3");
    return std::nullopt;
}

// RFC 7292 appendix B.2. id: 1 = encryption key, 2 = IV, 3 = MAC key.
QByteArray pkcs12Kdf(const HashInfo &h, const QByteArray &pwBmp, const QByteArray &salt, int iterations, int id, int n) {
    const int u = h.outLen, v = h.block;
    auto stretch = [v](const QByteArray &s) {
        if (s.isEmpty()) return QByteArray();
        const qsizetype len = v * ((s.size() + v - 1) / v);
        QByteArray r;
        while (r.size() < len) r += s;
        r.truncate(len);
        return r;
    };
    QByteArray I = stretch(salt) + stretch(pwBmp);
    const QByteArray D(v, static_cast<char>(id));
    QByteArray out;
    const int c = (n + u - 1) / u;
    for (int i = 0; i < c; ++i) {
        QByteArray A = D + I;
        for (int r = 0; r < iterations; ++r) A = QCryptographicHash::hash(A, h.alg);
        out += A;
        if (i + 1 == c) break;
        QByteArray B;
        while (B.size() < v) B += A;
        B.truncate(v);
        for (qsizetype j = 0; j < I.size(); j += v) {
            int carry = 1;
            for (int k = v - 1; k >= 0; --k) {
                const int sum = static_cast<quint8>(I[j + k]) + static_cast<quint8>(B[k]) + carry;
                I[j + k] = static_cast<char>(sum & 0xFF);
                carry = sum >> 8;
            }
        }
    }
    out.truncate(n);
    return out;
}

QByteArray bmpPassword(const QString &pw) {
    QByteArray r;
    for (QChar ch : pw) {
        r.append(static_cast<char>(ch.unicode() >> 8));
        r.append(static_cast<char>(ch.unicode() & 0xFF));
    }
    r.append(char(0));
    r.append(char(0));
    return r;
}

struct Pbkdf2Params {
    QByteArray salt;
    int iterations = 0;
    int keyLength = 0;
    HashInfo prf{QCryptographicHash::Sha1, 20, 64};
};

Pbkdf2Params parsePbkdf2(const QByteArray &algIdContent) {
    Der d(algIdContent);
    const QString kdfOid = oidString(d.expect(kOid).content);
    if (kdfOid != "1.2.840.113549.1.5.12") fail(unsupportedEnc(kdfOid));
    Tlv params = d.expect(kSeq);
    Der p(params.content);
    Pbkdf2Params r;
    Tlv saltTlv = p.next();
    if (saltTlv.tag != kOct) fail(unsupportedEnc(QStringLiteral("PBKDF2 salt source")));
    r.salt = saltTlv.content;
    const qint64 it = intValue(p.expect(kInt).content);
    if (it < 1 || it > 100000000) fail(badStructure());
    r.iterations = static_cast<int>(it);
    while (!p.atEnd()) {
        Tlv t = p.next();
        if (t.tag == kInt) {
            r.keyLength = static_cast<int>(intValue(t.content));
        } else if (t.tag == kSeq) {
            Der a(t.content);
            const QString o = oidString(a.expect(kOid).content);
            auto h = hashForHmacOid(o);
            if (!h) fail(unsupportedEnc(o));
            r.prf = *h;
        }
    }
    return r;
}

QByteArray pbkdf2(const Pbkdf2Params &p, const QByteArray &pw, int keyLen) {
    return QPasswordDigestor::deriveKeyPbkdf2(p.prf.alg, pw, p.salt, static_cast<quint64>(p.iterations),
                                              static_cast<quint64>(keyLen));
}

// EncryptedContentInfo of a PKCS#7 encryptedData; PBES2 with AES-CBC only (what current JDKs write).
QByteArray decryptContent(const QByteArray &eciContent, const QString &password) {
    Der d(eciContent);
    d.expect(kOid);  // contentType
    Tlv alg = d.expect(kSeq);
    Tlv enc = d.next();
    QByteArray cipher;
    if (enc.tag == 0x80) cipher = enc.content;
    else if (enc.tag == 0xA0) cipher = octets(Tlv{kOct | 0x20, enc.content});
    else fail(badStructure());

    Der a(alg.content);
    const QString algOid = oidString(a.expect(kOid).content);
    if (algOid != "1.2.840.113549.1.5.13") fail(unsupportedEnc(algOid));  // legacy RC2/3DES PBE: unsupported
    Tlv params = a.expect(kSeq);
    Der p(params.content);
    Tlv kdf = p.expect(kSeq);
    Tlv scheme = p.expect(kSeq);
    const Pbkdf2Params kp = parsePbkdf2(kdf.content);
    Der s(scheme.content);
    const QString encOid = oidString(s.expect(kOid).content);
    int keyLen = 0;
    if (encOid == "2.16.840.1.101.3.4.1.2") keyLen = 16;
    else if (encOid == "2.16.840.1.101.3.4.1.22") keyLen = 24;
    else if (encOid == "2.16.840.1.101.3.4.1.42") keyLen = 32;
    else fail(unsupportedEnc(encOid));
    const QByteArray iv = s.expect(kOct).content;
    if (kp.keyLength && kp.keyLength != keyLen) fail(badStructure());
    const QByteArray key = pbkdf2(kp, password.toUtf8(), keyLen);
    QByteArray plain;
    if (!aesCbcDecrypt(key, iv, cipher, &plain) || !pkcs7Unpad(&plain)) fail(msgBadPkcs12Password());
    return plain;
}

struct P12Cert {
    QByteArray der;
    QByteArray localKeyId;
    bool trusted = false;
};

void parseSafeContents(const QByteArray &sc, QList<P12Cert> &certs, QList<QByteArray> &keyIds) {
    Der outer(sc);
    Tlv bags = outer.expect(kSeq);  // SafeContents ::= SEQUENCE OF SafeBag
    Der d(bags.content);
    while (!d.atEnd()) {
        Tlv bag = d.expect(kSeq);
        Der b(bag.content);
        const QString bagId = oidString(b.expect(kOid).content);
        Tlv value = b.expect(kCtx0);
        QByteArray localKey;
        bool trusted = false;
        if (!b.atEnd()) {
            Tlv attrs = b.expect(kSet);
            Der ad(attrs.content);
            while (!ad.atEnd()) {
                Tlv attr = ad.expect(kSeq);
                Der at(attr.content);
                const QString id = oidString(at.expect(kOid).content);
                Tlv vals = at.expect(kSet);
                if (id == "1.2.840.113549.1.9.21") {  // localKeyID
                    Der vd(vals.content);
                    if (!vd.atEnd()) localKey = octets(vd.next());
                } else if (id == "2.16.840.1.113894.746875.1.1") {  // Oracle trusted key usage
                    trusted = true;
                }
            }
        }
        if (bagId == "1.2.840.113549.1.12.10.1.3") {  // certBag
            Der cv(value.content);
            Tlv cb = cv.expect(kSeq);
            Der c(cb.content);
            if (oidString(c.expect(kOid).content) != "1.2.840.113549.1.9.22.1") continue;  // not X.509
            Tlv inner = c.expect(kCtx0);
            Der iv(inner.content);
            certs.append({octets(iv.next()), localKey, trusted});
        } else if (bagId == "1.2.840.113549.1.12.10.1.1" || bagId == "1.2.840.113549.1.12.10.1.2") {
            if (!localKey.isEmpty()) keyIds.append(localKey);  // (shrouded) key bag: never decrypted
        }
    }
}

void verifyMac(const Tlv &mac, const QByteArray &authSafeData, const QString &password) {
    Der m(mac.content);
    Tlv digestInfo = m.expect(kSeq);
    const QByteArray macSalt = m.expect(kOct).content;
    qint64 iters = 1;
    if (!m.atEnd()) iters = intValue(m.expect(kInt).content);
    if (iters < 1 || iters > 100000000) fail(badStructure());
    Der di(digestInfo.content);
    Tlv macAlg = di.expect(kSeq);
    const QByteArray expected = di.expect(kOct).content;
    Der ma(macAlg.content);
    const QString macOid = oidString(ma.expect(kOid).content);
    QByteArray computed;
    if (macOid == "1.2.840.113549.1.5.14") {  // PBMAC1 (RFC 9579)
        Tlv pm = ma.expect(kSeq);
        Der pd(pm.content);
        Tlv kdf = pd.expect(kSeq);
        Tlv scheme = pd.expect(kSeq);
        const Pbkdf2Params kp = parsePbkdf2(kdf.content);
        Der sd(scheme.content);
        const QString hmacOid = oidString(sd.expect(kOid).content);
        auto h = hashForHmacOid(hmacOid);
        if (!h) fail(QStringLiteral("unsupported PKCS12 MAC %1").arg(hmacOid));
        const int keyLen = kp.keyLength ? kp.keyLength : h->outLen;
        computed = QMessageAuthenticationCode::hash(authSafeData, pbkdf2(kp, password.toUtf8(), keyLen), h->alg);
    } else {
        auto h = hashForDigestOid(macOid);
        if (!h) fail(QStringLiteral("unsupported PKCS12 MAC %1").arg(macOid));
        const QByteArray key = pkcs12Kdf(*h, bmpPassword(password), macSalt, static_cast<int>(iters), 3, h->outLen);
        computed = QMessageAuthenticationCode::hash(authSafeData, key, h->alg);
    }
    if (computed != expected) fail(msgBadPkcs12Password());
}

}  // namespace

void parsePkcs12(const QByteArray &data, const QString &password, QList<QSslCertificate> &out) {
    Der top(data);
    Tlv pfx = top.expect(kSeq);
    Der p(pfx.content);
    if (intValue(p.expect(kInt).content) != 3) fail(QStringLiteral("Unsupported PKCS12 version"));
    Tlv authSafe = p.expect(kSeq);
    Der as(authSafe.content);
    if (oidString(as.expect(kOid).content) != "1.2.840.113549.1.7.1")
        fail(QStringLiteral("unsupported PKCS12 authSafe (only the data content type is supported)"));
    Tlv ctx = as.expect(kCtx0);
    Der cd(ctx.content);
    const QByteArray authSafeData = octets(cd.next());

    // Integrity check only with a password (Java skips it for a null password); no MAC = nothing to check.
    if (!p.atEnd()) {
        Tlv mac = p.expect(kSeq);
        if (!password.isEmpty()) verifyMac(mac, authSafeData, password);
    }

    QList<P12Cert> certs;
    QList<QByteArray> keyIds;
    Der safe(authSafeData);
    Tlv seq = safe.expect(kSeq);
    Der infos(seq.content);
    while (!infos.atEnd()) {
        Tlv ci = infos.expect(kSeq);
        Der c(ci.content);
        const QString type = oidString(c.expect(kOid).content);
        Tlv body = c.expect(kCtx0);
        Der bd(body.content);
        if (type == "1.2.840.113549.1.7.1") {
            parseSafeContents(octets(bd.next()), certs, keyIds);
        } else if (type == "1.2.840.113549.1.7.6") {
            Tlv ed = bd.expect(kSeq);
            Der e(ed.content);
            e.expect(kInt);
            Tlv eci = e.expect(kSeq);
            parseSafeContents(decryptContent(eci.content, password), certs, keyIds);
        } else {
            fail(QStringLiteral("unsupported PKCS12 content type %1").arg(type));
        }
    }

    // Java trusts certificates carrying the trusted-key-usage attribute and, via TrustStoreUtil, the
    // first cert of each private key entry's chain (the one with the key's localKeyID). Other certs
    // (chain members, plain certBags without the attribute) are ignored.
    QSet<QByteArray> seen;
    for (const P12Cert &c : certs) {
        const bool keyCert = !c.localKeyId.isEmpty() && keyIds.contains(c.localKeyId);
        if (c.trusted || keyCert) addUnique(out, seen, parseCert(c.der));
    }
}

}  // namespace aichat::detail
