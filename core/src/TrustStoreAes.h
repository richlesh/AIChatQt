// (c) 2026 Glowing Cat Software
// Private helper for TrustStore: AES decryption (128/192/256-bit keys), used for PKCS12 PBES2 bags.
#pragma once
#include <QByteArray>

namespace aichat::detail {

/// AES-CBC decryption without padding removal. key must be 16, 24 or 32 bytes, iv 16 bytes and the
/// ciphertext a non-empty multiple of 16 bytes. Returns false on bad sizes.
bool aesCbcDecrypt(const QByteArray &key, const QByteArray &iv, const QByteArray &cipher, QByteArray *plain);

/// Single-block ECB decryption (exposed for the FIPS-197 test vectors).
bool aesEcbDecryptBlock(const QByteArray &key, const QByteArray &block, QByteArray *plain);

/// Strips PKCS#7 padding. Returns false when the padding is invalid.
bool pkcs7Unpad(QByteArray *data);

}  // namespace aichat::detail
