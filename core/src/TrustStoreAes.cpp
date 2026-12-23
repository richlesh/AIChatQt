// (c) 2026 Glowing Cat Software
#include "TrustStoreAes.h"

#include <array>
#include <cstdint>
#include <vector>

namespace aichat::detail {
namespace {

struct Tables {
    std::array<uint8_t, 256> sbox{};
    std::array<uint8_t, 256> inv{};
    Tables() {
        // Generate the S-box from the GF(2^8) inverse plus the FIPS-197 affine transform.
        uint8_t p = 1, q = 1;
        do {
            p = static_cast<uint8_t>(p ^ (p << 1) ^ ((p & 0x80) ? 0x1B : 0));  // p *= 3
            q = static_cast<uint8_t>(q ^ (q << 1));                            // q /= 3
            q = static_cast<uint8_t>(q ^ (q << 2));
            q = static_cast<uint8_t>(q ^ (q << 4));
            if (q & 0x80) q ^= 0x09;
            auto rotl = [](uint8_t v, int s) { return static_cast<uint8_t>((v << s) | (v >> (8 - s))); };
            uint8_t x = static_cast<uint8_t>(q ^ rotl(q, 1) ^ rotl(q, 2) ^ rotl(q, 3) ^ rotl(q, 4));
            sbox[p] = static_cast<uint8_t>(x ^ 0x63);
        } while (p != 1);
        sbox[0] = 0x63;
        for (int i = 0; i < 256; ++i) inv[sbox[static_cast<size_t>(i)]] = static_cast<uint8_t>(i);
    }
};

const Tables &tables() {
    static const Tables t;
    return t;
}

uint8_t xtime(uint8_t x) { return static_cast<uint8_t>((x << 1) ^ ((x & 0x80) ? 0x1B : 0)); }

uint8_t mul(uint8_t a, uint8_t b) {
    uint8_t r = 0;
    while (b) {
        if (b & 1) r ^= a;
        a = xtime(a);
        b >>= 1;
    }
    return r;
}

// Expanded key: (rounds + 1) * 16 bytes.
std::vector<uint8_t> expandKey(const QByteArray &key, int *rounds) {
    const int nk = static_cast<int>(key.size() / 4);
    *rounds = nk + 6;
    const int total = 4 * (*rounds + 1);
    std::vector<uint8_t> w(static_cast<size_t>(total) * 4);
    for (int i = 0; i < nk * 4; ++i) w[static_cast<size_t>(i)] = static_cast<uint8_t>(key[i]);
    uint8_t rcon = 1;
    for (int i = nk; i < total; ++i) {
        uint8_t t[4];
        for (int j = 0; j < 4; ++j) t[j] = w[static_cast<size_t>((i - 1) * 4 + j)];
        if (i % nk == 0) {
            uint8_t tmp = t[0];
            t[0] = static_cast<uint8_t>(tables().sbox[t[1]] ^ rcon);
            t[1] = tables().sbox[t[2]];
            t[2] = tables().sbox[t[3]];
            t[3] = tables().sbox[tmp];
            rcon = xtime(rcon);
        } else if (nk > 6 && i % nk == 4) {
            for (auto &b : t) b = tables().sbox[b];
        }
        for (int j = 0; j < 4; ++j)
            w[static_cast<size_t>(i * 4 + j)] = static_cast<uint8_t>(w[static_cast<size_t>((i - nk) * 4 + j)] ^ t[j]);
    }
    return w;
}

void decryptBlock(const std::vector<uint8_t> &w, int rounds, const uint8_t *in, uint8_t *out) {
    uint8_t s[16];
    for (int i = 0; i < 16; ++i) s[i] = static_cast<uint8_t>(in[i] ^ w[static_cast<size_t>(rounds * 16 + i)]);
    for (int r = rounds - 1; r >= 0; --r) {
        // InvShiftRows (state is column-major: s[col*4 + row])
        uint8_t t[16];
        for (int c = 0; c < 4; ++c)
            for (int row = 0; row < 4; ++row) t[((c + row) % 4) * 4 + row] = s[c * 4 + row];
        for (int i = 0; i < 16; ++i)  // InvSubBytes + AddRoundKey
            s[i] = static_cast<uint8_t>(tables().inv[t[i]] ^ w[static_cast<size_t>(r * 16 + i)]);
        if (r > 0) {  // InvMixColumns
            for (int c = 0; c < 4; ++c) {
                uint8_t *col = s + c * 4;
                uint8_t a0 = col[0], a1 = col[1], a2 = col[2], a3 = col[3];
                col[0] = static_cast<uint8_t>(mul(a0, 14) ^ mul(a1, 11) ^ mul(a2, 13) ^ mul(a3, 9));
                col[1] = static_cast<uint8_t>(mul(a0, 9) ^ mul(a1, 14) ^ mul(a2, 11) ^ mul(a3, 13));
                col[2] = static_cast<uint8_t>(mul(a0, 13) ^ mul(a1, 9) ^ mul(a2, 14) ^ mul(a3, 11));
                col[3] = static_cast<uint8_t>(mul(a0, 11) ^ mul(a1, 13) ^ mul(a2, 9) ^ mul(a3, 14));
            }
        }
    }
    for (int i = 0; i < 16; ++i) out[i] = s[i];
}

bool validKey(const QByteArray &key) { return key.size() == 16 || key.size() == 24 || key.size() == 32; }

}  // namespace

bool aesEcbDecryptBlock(const QByteArray &key, const QByteArray &block, QByteArray *plain) {
    if (!validKey(key) || block.size() != 16) return false;
    int rounds = 0;
    auto w = expandKey(key, &rounds);
    plain->resize(16);
    decryptBlock(w, rounds, reinterpret_cast<const uint8_t *>(block.constData()),
                 reinterpret_cast<uint8_t *>(plain->data()));
    return true;
}

bool aesCbcDecrypt(const QByteArray &key, const QByteArray &iv, const QByteArray &cipher, QByteArray *plain) {
    if (!validKey(key) || iv.size() != 16 || cipher.isEmpty() || cipher.size() % 16 != 0) return false;
    int rounds = 0;
    auto w = expandKey(key, &rounds);
    plain->resize(cipher.size());
    const auto *c = reinterpret_cast<const uint8_t *>(cipher.constData());
    auto *p = reinterpret_cast<uint8_t *>(plain->data());
    const uint8_t *prev = reinterpret_cast<const uint8_t *>(iv.constData());
    for (qsizetype off = 0; off < cipher.size(); off += 16) {
        decryptBlock(w, rounds, c + off, p + off);
        for (int i = 0; i < 16; ++i) p[off + i] = static_cast<uint8_t>(p[off + i] ^ prev[i]);
        prev = c + off;
    }
    return true;
}

bool pkcs7Unpad(QByteArray *data) {
    if (data->isEmpty() || data->size() % 16 != 0) return false;
    const int pad = static_cast<uint8_t>(data->back());
    if (pad < 1 || pad > 16 || pad > data->size()) return false;
    for (int i = 0; i < pad; ++i)
        if (static_cast<uint8_t>((*data)[data->size() - 1 - i]) != pad) return false;
    data->chop(pad);
    return true;
}

}  // namespace aichat::detail
