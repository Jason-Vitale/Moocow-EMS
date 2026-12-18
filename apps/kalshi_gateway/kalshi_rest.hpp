#pragma once

// A blocking HTTPS client for the Kalshi REST API.
//
// One curl handle is reused for every request, so the TCP + TLS connection is
// opened once at startup and kept alive. That's the expensive part of a request
// (several round trips), and it's what an exchange gateway most needs to avoid
// doing per order.
//
// This is the basic version: one request at a time, and the gateway loop waits
// for each response. Later this can become non-blocking (curl multi, HTTP/2
// streams) or move to Kalshi's FIX gateway.

#include "kalshi_signer.hpp"

#include <optional>
#include <string>
#include <string_view>

typedef void CURL;
struct curl_slist;

namespace Moocow::Kalshi
{

struct Response
{
    long status = 0; // HTTP status, 0 when the request never got an answer
    std::string body;
    std::string error; // transport error from curl, if any

    bool ok() const { return status >= 200 && status < 300; }
};

// Anything that answers Kalshi REST calls: the real API, or the simulator.
class Venue
{
  public:
    virtual ~Venue() = default;
    virtual Response request(std::string_view method, std::string_view path,
                             std::string_view query = {}, std::string_view body = {}) = 0;
};

class RestClient final : public Venue
{
  public:
    // baseUrl is the host, e.g. https://external-api.demo.kalshi.co
    // (a trailing /trade-api/v2 is accepted and dropped).
    RestClient(std::string baseUrl, std::string keyId, Signer signer);
    ~RestClient();
    RestClient(const RestClient &) = delete;
    RestClient &operator=(const RestClient &) = delete;

    // path is the full API path, e.g. /trade-api/v2/portfolio/events/orders.
    // query (without '?') is appended to the URL but not signed, as Kalshi requires.
    Response request(std::string_view method, std::string_view path, std::string_view query = {},
                     std::string_view body = {}) override;

    // Opens the connection and checks the key works, so the first order doesn't
    // pay for the TLS handshake. Returns an error message on failure.
    std::optional<std::string> connect();

  private:
    std::string m_baseUrl;
    std::string m_keyId;
    Signer m_signer;
    CURL *m_curl = nullptr;
};

std::uint64_t unixMillis();

} // namespace Moocow::Kalshi
