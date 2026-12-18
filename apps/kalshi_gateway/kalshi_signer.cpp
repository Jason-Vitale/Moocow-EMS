#include "kalshi_signer.hpp"

#include <openssl/bio.h>
#include <openssl/err.h>
#include <openssl/pem.h>
#include <openssl/rsa.h>

#include <fstream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace Moocow::Kalshi
{

namespace
{
std::string opensslError(const char *what)
{
    char buf[256];
    ERR_error_string_n(ERR_get_error(), buf, sizeof(buf));
    return std::string(what) + ": " + buf;
}

struct MdCtxDeleter
{
    void operator()(EVP_MD_CTX *c) const { EVP_MD_CTX_free(c); }
};
} // namespace

Signer Signer::fromPemFile(const std::string &path)
{
    std::ifstream in(path);
    if (!in)
        throw std::runtime_error("Kalshi signer: cannot open key file " + path);
    std::stringstream ss;
    ss << in.rdbuf();
    return fromPem(ss.str());
}

Signer Signer::fromPem(std::string_view pem)
{
    BIO *bio = BIO_new_mem_buf(pem.data(), static_cast<int>(pem.size()));
    if (!bio)
        throw std::runtime_error(opensslError("BIO_new_mem_buf"));
    EVP_PKEY *key = PEM_read_bio_PrivateKey(bio, nullptr, nullptr, nullptr);
    BIO_free(bio);
    if (!key)
        throw std::runtime_error(opensslError("Kalshi signer: bad private key"));
    const int id = EVP_PKEY_get_base_id(key);
    if (id != EVP_PKEY_RSA && id != EVP_PKEY_ED25519)
    {
        EVP_PKEY_free(key);
        throw std::runtime_error("Kalshi signer: key must be RSA or Ed25519");
    }
    return Signer(key);
}

Signer::~Signer()
{
    EVP_PKEY_free(m_key);
}

Signer::Signer(Signer &&other) noexcept : m_key(other.m_key)
{
    other.m_key = nullptr;
}

Signer &Signer::operator=(Signer &&other) noexcept
{
    if (this != &other)
    {
        EVP_PKEY_free(m_key);
        m_key = other.m_key;
        other.m_key = nullptr;
    }
    return *this;
}

bool Signer::isEd25519() const noexcept
{
    return EVP_PKEY_get_base_id(m_key) == EVP_PKEY_ED25519;
}

std::string Signer::sign(std::uint64_t timestampMs, std::string_view method,
                         std::string_view path) const
{
    std::string msg = std::to_string(timestampMs);
    msg += method;
    msg += path;

    std::unique_ptr<EVP_MD_CTX, MdCtxDeleter> ctx(EVP_MD_CTX_new());
    if (!ctx)
        throw std::runtime_error(opensslError("EVP_MD_CTX_new"));

    EVP_PKEY_CTX *pctx = nullptr;
    const EVP_MD *md = isEd25519() ? nullptr : EVP_sha256();
    if (EVP_DigestSignInit(ctx.get(), &pctx, md, nullptr, m_key) != 1)
        throw std::runtime_error(opensslError("EVP_DigestSignInit"));

    if (!isEd25519())
    {
        if (EVP_PKEY_CTX_set_rsa_padding(pctx, RSA_PKCS1_PSS_PADDING) != 1 ||
            EVP_PKEY_CTX_set_rsa_pss_saltlen(pctx, RSA_PSS_SALTLEN_DIGEST) != 1 ||
            EVP_PKEY_CTX_set_rsa_mgf1_md(pctx, EVP_sha256()) != 1)
            throw std::runtime_error(opensslError("RSA-PSS setup"));
    }

    std::size_t sigLen = 0;
    const auto *data = reinterpret_cast<const unsigned char *>(msg.data());
    if (EVP_DigestSign(ctx.get(), nullptr, &sigLen, data, msg.size()) != 1)
        throw std::runtime_error(opensslError("EVP_DigestSign (size)"));
    std::vector<unsigned char> sig(sigLen);
    if (EVP_DigestSign(ctx.get(), sig.data(), &sigLen, data, msg.size()) != 1)
        throw std::runtime_error(opensslError("EVP_DigestSign"));

    return base64Encode(sig.data(), sigLen);
}

std::string base64Encode(const unsigned char *data, std::size_t len)
{
    std::string out(4 * ((len + 2) / 3), '\0');
    const int n =
        EVP_EncodeBlock(reinterpret_cast<unsigned char *>(out.data()), data, static_cast<int>(len));
    out.resize(static_cast<std::size_t>(n));
    return out;
}

} // namespace Moocow::Kalshi
