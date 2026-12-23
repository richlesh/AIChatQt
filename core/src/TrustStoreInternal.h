// (c) 2026 Glowing Cat Software
// Private helpers shared by TrustStore.cpp (JKS/JCEKS) and TrustStorePkcs12.cpp.
#pragma once
#include <QByteArray>
#include <QList>
#include <QPair>
#include <QSet>
#include <QSslCertificate>
#include <QString>

#include <stdexcept>

namespace aichat::detail {

struct StoreError : std::runtime_error {
    explicit StoreError(const QString &m) : std::runtime_error(m.toStdString()) {}
    QString text() const { return QString::fromUtf8(what()); }
};

[[noreturn]] inline void fail(const QString &m) { throw StoreError(m); }

// Java's wording; kept in one place so i18n can be added later.
inline QString msgTampered() { return QStringLiteral("Keystore was tampered with, or password was incorrect"); }
inline QString msgBadPkcs12Password() { return QStringLiteral("keystore password was incorrect"); }
inline QString msgInvalidFormat() { return QStringLiteral("Invalid keystore format"); }

QSslCertificate parseCert(const QByteArray &der);
void addUnique(QList<QSslCertificate> &out, QSet<QByteArray> &seen, const QSslCertificate &c);

/// PKCS12 parser (TrustStorePkcs12.cpp). Throws StoreError.
void parsePkcs12(const QByteArray &data, const QString &password, QList<QSslCertificate> &out);

class Cursor {
public:
    explicit Cursor(const QByteArray &d, qsizetype end = -1) : d_(d), end_(end < 0 ? d.size() : end) {}
    qsizetype remaining() const { return end_ - pos_; }
    void need(qsizetype n) const {
        if (n < 0 || n > remaining()) fail(QStringLiteral("Unexpected end of keystore data"));
    }
    quint8 u1() { need(1); return static_cast<quint8>(d_[pos_++]); }
    quint32 u2() { const quint32 a = u1(); const quint32 b = u1(); return (a << 8) | b; }
    quint32 u4() { const quint32 a = u2(); const quint32 b = u2(); return (a << 16) | b; }
    void skip(qsizetype n) { need(n); pos_ += n; }
    QByteArray bytes(qsizetype n) { need(n); QByteArray r = d_.mid(pos_, n); pos_ += n; return r; }
    void skipUtf() { skip(u2()); }
private:
    const QByteArray &d_;
    qsizetype end_;
    qsizetype pos_ = 0;
};

/// Skips one Java serialization stream (ObjectOutputStream) holding a single object. Needed because
/// JCEKS stores private/secret keys as serialized SealedObjects without a length prefix.
class SerialSkipper {
public:
    explicit SerialSkipper(Cursor &c) : c_(c) {}
    void skipStream() {
        if (c_.u2() != 0xACED) fail(QStringLiteral("Unsupported JCEKS entry: bad serialization header"));
        c_.u2();  // stream version
        readObject(0);
    }

private:
    enum : quint8 { Null = 0x70, Ref = 0x71, ClassDescTc = 0x72, Obj = 0x73, Str = 0x74, Arr = 0x75, Cls = 0x76,
                    Block = 0x77, End = 0x78, Reset = 0x79, BlockLong = 0x7A, LongStr = 0x7C, Proxy = 0x7D,
                    EnumTc = 0x7E };
    struct Desc { QString name; quint8 flags = 0; QList<char> fields; int super = -1; };

    [[noreturn]] void bad() { fail(QStringLiteral("Unsupported JCEKS entry: unreadable serialized key")); }
    void newHandle(int desc) { handles_.append(desc); }
    QString utf() { quint32 n = c_.u2(); return QString::fromLatin1(c_.bytes(n)); }

    int readClassDesc(int depth) {
        if (depth > 64) bad();
        const quint8 tc = c_.u1();
        if (tc == Null) return -1;
        if (tc == Ref) {
            const quint32 h = c_.u4() - 0x7E0000;
            if (h >= static_cast<quint32>(handles_.size())) bad();
            return handles_[static_cast<qsizetype>(h)];
        }
        if (tc != ClassDescTc && tc != Proxy) bad();
        const int idx = static_cast<int>(descs_.size());
        descs_.append(Desc{});
        newHandle(idx);
        if (tc == ClassDescTc) {
            descs_[idx].name = utf();
            c_.skip(8);  // serialVersionUID
            descs_[idx].flags = c_.u1();
            const quint32 n = c_.u2();
            for (quint32 i = 0; i < n; ++i) {
                const char t = static_cast<char>(c_.u1());
                utf();
                if (t == 'L' || t == '[') readObject(depth + 1);  // class name string
                descs_[idx].fields.append(t);
            }
        } else {
            const quint32 n = c_.u4();
            for (quint32 i = 0; i < n; ++i) utf();
        }
        skipAnnotation(depth + 1);
        const int sup = readClassDesc(depth + 1);
        descs_[idx].super = sup;
        return idx;
    }

    void skipAnnotation(int depth) {
        for (;;) {
            if (depth > 64) bad();
            const quint8 tc = c_.u1();
            if (tc == End) return;
            if (tc == Block) { c_.skip(c_.u1()); continue; }
            if (tc == BlockLong) { c_.skip(c_.u4()); continue; }
            readObjectTc(tc, depth + 1);
        }
    }

    void readObject(int depth) { readObjectTc(c_.u1(), depth); }

    void readValue(char t, int depth) {
        switch (t) {
        case 'B': case 'Z': c_.skip(1); break;
        case 'C': case 'S': c_.skip(2); break;
        case 'I': case 'F': c_.skip(4); break;
        case 'J': case 'D': c_.skip(8); break;
        case 'L': case '[': readObject(depth + 1); break;
        default: bad();
        }
    }

    void readObjectTc(quint8 tc, int depth) {
        if (depth > 64) bad();
        switch (tc) {
        case Null: return;
        case Ref: c_.u4(); return;
        case Str: newHandle(-1); c_.skip(c_.u2()); return;
        case LongStr: {
            newHandle(-1);
            const quint32 hi = c_.u4();
            const quint32 lo = c_.u4();
            if (hi) bad();
            c_.skip(lo);
            return;
        }
        case Reset: handles_.clear(); return;
        case Cls: readClassDesc(depth + 1); newHandle(-1); return;
        case EnumTc: readClassDesc(depth + 1); newHandle(-1); readObject(depth + 1); return;
        case Arr: {
            const int d = readClassDesc(depth + 1);
            newHandle(-1);
            const quint32 n = c_.u4();
            if (d < 0 || descs_[d].name.size() < 2) bad();
            const char t = descs_[d].name.at(1).toLatin1();
            for (quint32 i = 0; i < n; ++i) readValue(t, depth + 1);
            return;
        }
        case Obj: {
            const int d = readClassDesc(depth + 1);
            newHandle(-1);
            if (d < 0) bad();
            QList<int> chain;
            for (int x = d; x >= 0; x = descs_[x].super) {
                chain.prepend(x);
                if (chain.size() > 64) bad();
            }
            for (int x : chain) {
                const Desc &ds = descs_[x];
                if (ds.flags & 0x04) {  // externalizable: only the block-data form is skippable
                    if (!(ds.flags & 0x08)) bad();
                    skipAnnotation(depth + 1);
                    continue;
                }
                for (char f : ds.fields) readValue(f, depth + 1);
                if (ds.flags & 0x01) skipAnnotation(depth + 1);  // has writeObject method
            }
            return;
        }
        default: bad();
        }
    }

    Cursor &c_;
    QList<int> handles_;
    QList<Desc> descs_;
};

}  // namespace aichat::detail
