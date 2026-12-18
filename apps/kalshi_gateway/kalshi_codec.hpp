#pragma once

// Turns our wire messages into Kalshi REST requests, and Kalshi responses back
// into fields we can put on the wire. No I/O here, so all of it is unit tested.
//
// Kalshi API used: Create Order V2, POST /trade-api/v2/portfolio/events/orders
//   ticker, side ("bid" | "ask" on the YES book), count (contracts, string),
//   price (YES price in dollars, string), time_in_force, self_trade_prevention_type,
//   client_order_id
// and Cancel Order V2, DELETE /trade-api/v2/portfolio/events/orders/{order_id}

#include <moocow/messages.hpp>

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace Moocow::Kalshi
{

inline constexpr std::string_view kApiPrefix = "/trade-api/v2";
inline constexpr std::string_view kCreateOrderPath = "/trade-api/v2/portfolio/events/orders";
inline constexpr std::string_view kCancelOrderPathPrefix = "/trade-api/v2/portfolio/events/orders/";

// V2 orders only trade the YES book. Buying NO at p is the same as selling YES
// at (1 - p), and selling NO at p is buying YES at (1 - p).
struct YesLeg
{
    std::string_view side; // "bid" or "ask"
    Price yes_price;       // ticks of $0.0001
};

constexpr YesLeg toYesLeg(Side side, Outcome outcome, Price price)
{
    const bool buyYes = (side == Side::Buy) == (outcome == Outcome::Yes);
    const Price yesPrice =
        outcome == Outcome::Yes ? price : static_cast<Price>(kPriceTicksPerDollar - price);
    return {buyYes ? "bid" : "ask", yesPrice};
}

static_assert(toYesLeg(Side::Buy, Outcome::Yes, 5600).side == "bid");
static_assert(toYesLeg(Side::Buy, Outcome::No, 3000).side == "ask");
static_assert(toYesLeg(Side::Buy, Outcome::No, 3000).yes_price == 7000);
static_assert(toYesLeg(Side::Sell, Outcome::No, 3000).side == "bid");

constexpr std::optional<std::string_view> toTimeInForce(Tif tif)
{
    switch (tif)
    {
    case Tif::GTC:
        return "good_till_canceled";
    case Tif::IOC:
        return "immediate_or_cancel";
    case Tif::FOK:
        return "fill_or_kill";
    case Tif::Day: // Kalshi has no day order. Could be GTC + expiration_time later.
        break;
    }
    return std::nullopt;
}

// "0.5600" for 5600 ticks. Always 4 decimals, which Kalshi accepts.
inline std::string formatPrice(Price ticks)
{
    char buf[8] = {'0', '.', '0', '0', '0', '0', '0', 0};
    const unsigned whole = ticks / kPriceTicksPerDollar;
    unsigned frac = ticks % kPriceTicksPerDollar;
    buf[0] = static_cast<char>('0' + whole);
    for (int i = 5; i >= 2; --i)
    {
        buf[i] = static_cast<char>('0' + frac % 10);
        frac /= 10;
    }
    return std::string(buf, 6);
}

// The client_order_id we send is our OrderId in decimal, so acks and fills
// can be matched back without a lookup table.
inline std::string toClientOrderId(OrderId id)
{
    char buf[24];
    auto [end, ec] = std::to_chars(buf, buf + sizeof(buf), id);
    return std::string(buf, end);
}

inline std::optional<OrderId> fromClientOrderId(std::string_view s)
{
    OrderId id{};
    auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), id);
    if (ec != std::errc{} || ptr != s.data() + s.size())
        return std::nullopt;
    return id;
}

struct EncodeResult
{
    std::string body;      // empty on reject
    RejectReason reason{}; // set when body is empty
};

// Build the JSON body for Create Order V2. Rejects what Kalshi can't take
// before it leaves the box.
inline EncodeResult encodeCreateOrder(const NewOrderMsg &msg, std::string_view ticker)
{
    if (msg.ord_type != OrdType::Limit)
        return {{}, RejectReason::NotSupported}; // V2 has no market orders: send a limit IOC
    if (msg.quantity == 0)
        return {{}, RejectReason::InvalidQty};
    if (msg.price == 0 || msg.price >= kPriceTicksPerDollar)
        return {{}, RejectReason::InvalidPrice};

    const auto tif = toTimeInForce(msg.tif);
    if (!tif)
        return {{}, RejectReason::NotSupported};

    const YesLeg leg = toYesLeg(msg.side, msg.outcome, msg.price);

    char qty[16];
    auto [qtyEnd, ec] = std::to_chars(qty, qty + sizeof(qty), msg.quantity);

    std::string body;
    body.reserve(256);
    body += R"({"ticker":")";
    body += ticker;
    body += R"(","side":")";
    body += leg.side;
    body += R"(","count":")";
    body.append(qty, qtyEnd);
    body += R"(","price":")";
    body += formatPrice(leg.yes_price);
    body += R"(","time_in_force":")";
    body += *tif;
    body += R"(","self_trade_prevention_type":"taker_at_cross","client_order_id":")";
    body += toClientOrderId(msg.identity);
    body += R"("})";
    return {std::move(body), {}};
}

// Reads one top-level field from a flat JSON object: a string's contents, or a
// number/bool as written. Good enough for Kalshi's order responses, which are
// flat, and avoids pulling in a JSON library for a handful of fields.
inline std::optional<std::string_view> jsonField(std::string_view json, std::string_view key)
{
    std::size_t pos = 0;
    while (true)
    {
        pos = json.find(key, pos);
        if (pos == std::string_view::npos)
            return std::nullopt;
        const bool quotedKey = pos > 0 && json[pos - 1] == '"' && pos + key.size() < json.size() &&
                               json[pos + key.size()] == '"';
        pos += key.size();
        if (!quotedKey)
            continue;
        ++pos; // closing quote
        while (pos < json.size() && (json[pos] == ' ' || json[pos] == ':'))
            ++pos;
        if (pos >= json.size())
            return std::nullopt;
        if (json[pos] == '"')
        {
            const std::size_t end = json.find('"', pos + 1);
            if (end == std::string_view::npos)
                return std::nullopt;
            return json.substr(pos + 1, end - pos - 1);
        }
        std::size_t end = pos;
        while (end < json.size() && json[end] != ',' && json[end] != '}' && json[end] != ' ')
            ++end;
        return json.substr(pos, end - pos);
    }
}

// "10.00" -> 10. Kalshi counts have two decimals; we trade whole contracts.
inline Qty parseCount(std::string_view s)
{
    Qty q{};
    std::from_chars(s.data(), s.data() + s.size(), q);
    return q;
}

// "0.5600" -> 5600
inline Price parsePrice(std::string_view s)
{
    unsigned whole = 0;
    auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), whole);
    unsigned frac = 0;
    int digits = 0;
    if (p < s.data() + s.size() && *p == '.')
    {
        for (++p; p < s.data() + s.size() && digits < 4; ++p, ++digits)
            frac = frac * 10 + static_cast<unsigned>(*p - '0');
    }
    for (; digits < 4; ++digits)
        frac *= 10;
    return static_cast<Price>(whole * kPriceTicksPerDollar + frac);
}

// Maps an HTTP error from Kalshi to our reject reasons.
inline RejectReason rejectReasonFor(long httpStatus, std::string_view body)
{
    const auto code = jsonField(body, "code").value_or("");
    if (code.find("price") != std::string_view::npos)
        return RejectReason::InvalidPrice;
    if (code.find("count") != std::string_view::npos ||
        code.find("quantity") != std::string_view::npos)
        return RejectReason::InvalidQty;
    if (code.find("duplicate") != std::string_view::npos)
        return RejectReason::Duplicate;
    if (code.find("insufficient") != std::string_view::npos)
        return RejectReason::RiskLimit;
    if (httpStatus == 404)
        return RejectReason::UnknownOrder;
    return RejectReason::VenueReject;
}

} // namespace Moocow::Kalshi
