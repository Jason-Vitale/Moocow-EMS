#pragma once

// Signs Kalshi REST requests.
//
// Kalshi wants three headers on every authenticated request:
//   KALSHI-ACCESS-KEY        the API key id
//   KALSHI-ACCESS-TIMESTAMP  unix time in milliseconds
//   KALSHI-ACCESS-SIGNATURE  base64(sign(timestamp + METHOD + path))
// The path includes /trade-api/v2 and leaves out any query string.
// RSA keys sign with RSA-PSS / SHA-256 (salt = digest length). Ed25519 keys sign
// the message as is, and are much faster, so prefer Ed25519 for trading keys.

#include <openssl/evp.h>

#include <cstdint>
#include <string>
#include <string_view>

namespace Moocow::Kalshi
{

class Signer
{
  public:
    // Loads a PEM private key (RSA or Ed25519). Throws on failure.
    static Signer fromPemFile(const std::string &path);
    static Signer fromPem(std::string_view pem);

    ~Signer();
    Signer(Signer &&other) noexcept;
    Signer &operator=(Signer &&other) noexcept;
    Signer(const Signer &) = delete;
    Signer &operator=(const Signer &) = delete;

    // base64 signature over timestamp + method + path
    std::string sign(std::uint64_t timestampMs, std::string_view method,
                     std::string_view path) const;

    bool isEd25519() const noexcept;

  private:
    explicit Signer(EVP_PKEY *key) : m_key(key) {}
    EVP_PKEY *m_key = nullptr;
};

std::string base64Encode(const unsigned char *data, std::size_t len);

} // namespace Moocow::Kalshi
