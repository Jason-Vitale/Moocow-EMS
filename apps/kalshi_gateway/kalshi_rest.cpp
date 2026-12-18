#include "kalshi_rest.hpp"

#include <curl/curl.h>

#include <chrono>
#include <stdexcept>

namespace Moocow::Kalshi
{

namespace
{
std::size_t onBody(char *data, std::size_t size, std::size_t n, void *user)
{
    static_cast<std::string *>(user)->append(data, size * n);
    return size * n;
}

struct CurlGlobal
{
    CurlGlobal() { curl_global_init(CURL_GLOBAL_DEFAULT); }
    ~CurlGlobal() { curl_global_cleanup(); }
};
} // namespace

std::uint64_t unixMillis()
{
    using namespace std::chrono;
    return static_cast<std::uint64_t>(
        duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count());
}

RestClient::RestClient(std::string baseUrl, std::string keyId, Signer signer)
    : m_baseUrl(std::move(baseUrl)), m_keyId(std::move(keyId)), m_signer(std::move(signer))
{
    static CurlGlobal global;

    while (!m_baseUrl.empty() && m_baseUrl.back() == '/')
        m_baseUrl.pop_back();
    constexpr std::string_view suffix = "/trade-api/v2";
    if (m_baseUrl.ends_with(suffix))
        m_baseUrl.resize(m_baseUrl.size() - suffix.size());

    m_curl = curl_easy_init();
    if (!m_curl)
        throw std::runtime_error("curl_easy_init failed");

    curl_easy_setopt(m_curl, CURLOPT_WRITEFUNCTION, onBody);
    curl_easy_setopt(m_curl, CURLOPT_TCP_NODELAY, 1L);
    curl_easy_setopt(m_curl, CURLOPT_TCP_KEEPALIVE, 1L);
    curl_easy_setopt(m_curl, CURLOPT_HTTP_VERSION, CURL_HTTP_VERSION_2TLS);
    curl_easy_setopt(m_curl, CURLOPT_CONNECTTIMEOUT_MS, 5000L);
    curl_easy_setopt(m_curl, CURLOPT_TIMEOUT_MS, 5000L);
    curl_easy_setopt(m_curl, CURLOPT_NOSIGNAL, 1L);
}

RestClient::~RestClient()
{
    if (m_curl)
        curl_easy_cleanup(m_curl);
}

Response RestClient::request(std::string_view method, std::string_view path, std::string_view query,
                             std::string_view body)
{
    Response resp;

    std::string url = m_baseUrl;
    url += path;
    if (!query.empty())
    {
        url += '?';
        url += query;
    }

    const std::uint64_t ts = unixMillis();
    const std::string sig = m_signer.sign(ts, method, path);

    const std::string keyHdr = "KALSHI-ACCESS-KEY: " + m_keyId;
    const std::string tsHdr = "KALSHI-ACCESS-TIMESTAMP: " + std::to_string(ts);
    const std::string sigHdr = "KALSHI-ACCESS-SIGNATURE: " + sig;

    curl_slist *headers = nullptr;
    headers = curl_slist_append(headers, keyHdr.c_str());
    headers = curl_slist_append(headers, tsHdr.c_str());
    headers = curl_slist_append(headers, sigHdr.c_str());
    headers = curl_slist_append(headers, "Content-Type: application/json");
    headers = curl_slist_append(headers, "Accept: application/json");

    const std::string methodStr(method);
    curl_easy_setopt(m_curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(m_curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(m_curl, CURLOPT_WRITEDATA, &resp.body);

    if (method == "GET")
    {
        curl_easy_setopt(m_curl, CURLOPT_CUSTOMREQUEST, nullptr);
        curl_easy_setopt(m_curl, CURLOPT_HTTPGET, 1L);
    }
    else
    {
        curl_easy_setopt(m_curl, CURLOPT_CUSTOMREQUEST, methodStr.c_str());
        curl_easy_setopt(m_curl, CURLOPT_POSTFIELDS, body.data());
        curl_easy_setopt(m_curl, CURLOPT_POSTFIELDSIZE, static_cast<long>(body.size()));
    }

    const CURLcode rc = curl_easy_perform(m_curl);
    if (rc != CURLE_OK)
        resp.error = curl_easy_strerror(rc);
    else
        curl_easy_getinfo(m_curl, CURLINFO_RESPONSE_CODE, &resp.status);

    // Reset per-request options so the next GET doesn't carry this body.
    curl_easy_setopt(m_curl, CURLOPT_HTTPHEADER, nullptr);
    curl_easy_setopt(m_curl, CURLOPT_POSTFIELDS, nullptr);
    curl_easy_setopt(m_curl, CURLOPT_POSTFIELDSIZE, -1L);
    curl_slist_free_all(headers);
    return resp;
}

std::optional<std::string> RestClient::connect()
{
    // Signed call: proves the key id and private key match, and leaves the
    // connection open for the first order.
    Response r = request("GET", "/trade-api/v2/portfolio/balance");
    if (!r.error.empty())
        return "cannot reach Kalshi: " + r.error;
    if (!r.ok())
        return "Kalshi refused the API key (HTTP " + std::to_string(r.status) + "): " + r.body;
    return std::nullopt;
}

} // namespace Moocow::Kalshi
