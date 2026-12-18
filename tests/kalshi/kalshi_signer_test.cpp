#include <gtest/gtest.h>
#include <kalshi_signer.hpp>

#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rsa.h>

#include <memory>
#include <string>
#include <vector>

using namespace Moocow::Kalshi;

namespace
{
struct KeyPair
{
    std::string privatePem;
    EVP_PKEY *key = nullptr; // kept to verify with
    ~KeyPair() { EVP_PKEY_free(key); }
};

std::unique_ptr<KeyPair> makeKey(const char *type)
{
    auto kp = std::make_unique<KeyPair>();
    kp->key = std::string_view(type) == "RSA" ? EVP_RSA_gen(2048)
                                              : EVP_PKEY_Q_keygen(nullptr, nullptr, "ED25519");
    BIO *bio = BIO_new(BIO_s_mem());
    PEM_write_bio_PrivateKey(bio, kp->key, nullptr, nullptr, 0, nullptr, nullptr);
    char *data = nullptr;
    long len = BIO_get_mem_data(bio, &data);
    kp->privatePem.assign(data, static_cast<std::size_t>(len));
    BIO_free(bio);
    return kp;
}

std::vector<unsigned char> base64Decode(const std::string &s)
{
    std::vector<unsigned char> out(s.size());
    int n = EVP_DecodeBlock(out.data(), reinterpret_cast<const unsigned char *>(s.data()),
                            static_cast<int>(s.size()));
    std::size_t pad = 0;
    if (!s.empty() && s.back() == '=')
        ++pad;
    if (s.size() > 1 && s[s.size() - 2] == '=')
        ++pad;
    out.resize(static_cast<std::size_t>(n) - pad);
    return out;
}

bool verify(EVP_PKEY *key, const std::string &msg, const std::string &sigB64, bool rsa)
{
    auto sig = base64Decode(sigB64);
    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    EVP_PKEY_CTX *pctx = nullptr;
    EVP_DigestVerifyInit(ctx, &pctx, rsa ? EVP_sha256() : nullptr, nullptr, key);
    if (rsa)
    {
        EVP_PKEY_CTX_set_rsa_padding(pctx, RSA_PKCS1_PSS_PADDING);
        EVP_PKEY_CTX_set_rsa_pss_saltlen(pctx, RSA_PSS_SALTLEN_DIGEST);
        EVP_PKEY_CTX_set_rsa_mgf1_md(pctx, EVP_sha256());
    }
    const int ok =
        EVP_DigestVerify(ctx, sig.data(), sig.size(),
                         reinterpret_cast<const unsigned char *>(msg.data()), msg.size());
    EVP_MD_CTX_free(ctx);
    return ok == 1;
}
} // namespace

TEST(KalshiSigner, Base64)
{
    const unsigned char d[] = {'M', 'a', 'n'};
    EXPECT_EQ(base64Encode(d, 3), "TWFu");
    EXPECT_EQ(base64Encode(d, 2), "TWE=");
    EXPECT_EQ(base64Encode(d, 1), "TQ==");
}

TEST(KalshiSigner, RsaPssSignatureVerifies)
{
    auto kp = makeKey("RSA");
    auto signer = Signer::fromPem(kp->privatePem);
    EXPECT_FALSE(signer.isEd25519());

    const std::string sig =
        signer.sign(1703123456789, "POST", "/trade-api/v2/portfolio/events/orders");
    EXPECT_TRUE(
        verify(kp->key, "1703123456789POST/trade-api/v2/portfolio/events/orders", sig, true));
    EXPECT_FALSE(
        verify(kp->key, "1703123456789GET/trade-api/v2/portfolio/events/orders", sig, true));
}

TEST(KalshiSigner, Ed25519SignatureVerifies)
{
    auto kp = makeKey("ED25519");
    auto signer = Signer::fromPem(kp->privatePem);
    EXPECT_TRUE(signer.isEd25519());

    const std::string sig = signer.sign(1703123456789, "GET", "/trade-api/v2/portfolio/balance");
    EXPECT_TRUE(verify(kp->key, "1703123456789GET/trade-api/v2/portfolio/balance", sig, false));
}

TEST(KalshiSigner, RejectsGarbageKey)
{
    EXPECT_THROW(Signer::fromPem("not a key"), std::runtime_error);
}
