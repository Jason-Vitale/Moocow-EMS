#pragma once

// Stands in for Kalshi when no API key is set: every order rests unfilled and
// every cancel succeeds. Lets the whole pipeline run (and be benchmarked)
// without touching the network.

#include "kalshi_codec.hpp"
#include "kalshi_rest.hpp"

#include <cstdint>
#include <string>

namespace Moocow::Kalshi
{

class SimVenue final : public Venue
{
  public:
    Response request(std::string_view method, std::string_view path, std::string_view,
                     std::string_view body) override
    {
        Response r;
        if (method == "POST" && path == kCreateOrderPath)
        {
            const auto count = jsonField(body, "count").value_or("0");
            const auto clientId = jsonField(body, "client_order_id").value_or("");
            r.status = 201;
            r.body = R"({"order_id":"sim-)" + std::to_string(++m_seq) + R"(","client_order_id":")" +
                     std::string(clientId) + R"(","fill_count":"0.00","remaining_count":")" +
                     std::string(count) + R"(.00","ts_ms":0})";
            return r;
        }
        if (method == "DELETE" && path.starts_with(kCancelOrderPathPrefix))
        {
            r.status = 200;
            r.body = R"({"order_id":")" + std::string(path.substr(kCancelOrderPathPrefix.size())) +
                     R"(","reduced_by":"0.00","ts_ms":0})";
            return r;
        }
        r.status = 404;
        r.body = R"({"code":"not_found","message":"sim venue"})";
        return r;
    }

  private:
    std::uint64_t m_seq = 0;
};

} // namespace Moocow::Kalshi
