#pragma once

// The gateway's order logic, kept apart from the shared-memory queues so it can
// be tested with a fake venue.
//
// In:  NewOrder, CancelOrder envelopes from the OM.
// Out: OrderAccepted, OrderRejected, Fill, OrderCancelled, CancelRejected back to the OM.

#include "instruments.hpp"
#include "kalshi_codec.hpp"
#include "kalshi_rest.hpp"

#include <moocow/messages.hpp>

#include <cstdint>
#include <iostream>
#include <string>
#include <unordered_map>

namespace Moocow::Kalshi
{

struct RiskLimits
{
    Qty max_order_qty = 1000; // fat-finger check, per order
};

template <class Emit> class OrderHandler
{
  public:
    OrderHandler(Venue &venue, const InstrumentMap &instruments, RiskLimits limits, Emit emit)
        : m_venue(venue), m_instruments(instruments), m_limits(limits), m_emit(std::move(emit))
    {
        m_live.reserve(4096);
    }

    void onMessage(const Envelope &in)
    {
        switch (in.type)
        {
        case MsgType::NewOrder:
            onNewOrder(in);
            break;
        case MsgType::CancelOrder:
            onCancelOrder(in);
            break;
        default:
            break;
        }
    }

    std::size_t liveOrders() const { return m_live.size(); }

  private:
    struct LiveOrder
    {
        std::string venue_order_id; // Kalshi's UUID, needed to cancel
        InstrumentId instrument;
        Outcome outcome;
        Qty leaves;
    };

    void onNewOrder(const Envelope &in)
    {
        const NewOrderMsg &msg = in.body.new_order;

        if (m_live.contains(msg.identity))
            return reject(in, msg.identity, RejectReason::Duplicate);

        if (msg.quantity > m_limits.max_order_qty)
            return reject(in, msg.identity, RejectReason::RiskLimit);

        const auto ticker = m_instruments.ticker(msg.instrument);
        if (!ticker)
            return reject(in, msg.identity, RejectReason::NotSupported);

        EncodeResult enc = encodeCreateOrder(msg, *ticker);
        if (enc.body.empty())
            return reject(in, msg.identity, enc.reason);

        const Response r = m_venue.request("POST", kCreateOrderPath, {}, enc.body);
        if (!r.ok())
        {
            std::cerr << "[kalshi] order " << msg.identity << " rejected: HTTP " << r.status << ' '
                      << r.error << r.body << '\n';
            return reject(in, msg.identity, rejectReasonFor(r.status, r.body));
        }

        const auto venueId = jsonField(r.body, "order_id").value_or("");
        const Qty filled = parseCount(jsonField(r.body, "fill_count").value_or("0"));
        const Qty remaining = parseCount(jsonField(r.body, "remaining_count").value_or("0"));

        Envelope ack = reply(in, MsgType::OrderAccepted);
        ack.body.accepted.identity = msg.identity;
        ack.body.accepted.order_id = ++m_venueSeq;
        m_emit(ack);

        if (filled > 0)
        {
            // Kalshi reports the YES price; flip it back for NO orders.
            Price px = parsePrice(jsonField(r.body, "average_fill_price").value_or("0"));
            if (msg.outcome == Outcome::No)
                px = static_cast<Price>(kPriceTicksPerDollar - px);

            Envelope fill = reply(in, MsgType::Fill);
            fill.body.fill.identity = msg.identity;
            fill.body.fill.fill_qty = filled;
            fill.body.fill.leaves_qty = remaining;
            fill.body.fill.fill_price = px;
            m_emit(fill);
        }

        if (remaining == 0)
            return; // fully filled

        if (msg.tif == Tif::IOC || msg.tif == Tif::FOK)
        {
            // Kalshi already cancelled whatever didn't fill.
            Envelope done = reply(in, MsgType::OrderCancelled);
            done.body.cancelled.identity = msg.identity;
            done.body.cancelled.reason = CancelReason::Expired;
            m_emit(done);
            return;
        }

        m_live.emplace(msg.identity,
                       LiveOrder{std::string(venueId), msg.instrument, msg.outcome, remaining});
    }

    void onCancelOrder(const Envelope &in)
    {
        const OrderId id = in.body.cancel_order.identity;
        auto it = m_live.find(id);
        if (it == m_live.end())
            return cancelReject(in, id, RejectReason::UnknownOrder);

        const auto ticker = m_instruments.ticker(it->second.instrument).value_or("");
        std::string path(kCancelOrderPathPrefix);
        path += it->second.venue_order_id;
        std::string query = "market_ticker=";
        query += ticker;

        const Response r = m_venue.request("DELETE", path, query);
        if (!r.ok())
        {
            std::cerr << "[kalshi] cancel " << id << " rejected: HTTP " << r.status << ' '
                      << r.error << r.body << '\n';
            return cancelReject(in, id, rejectReasonFor(r.status, r.body));
        }

        m_live.erase(it);
        Envelope out = reply(in, MsgType::OrderCancelled);
        out.body.cancelled.identity = id;
        out.body.cancelled.reason = CancelReason::Requested;
        m_emit(out);
    }

    void reject(const Envelope &in, OrderId id, RejectReason reason)
    {
        Envelope out = reply(in, MsgType::OrderRejected);
        out.body.rejected.identity = id;
        out.body.rejected.reason = reason;
        m_emit(out);
    }

    void cancelReject(const Envelope &in, OrderId id, RejectReason reason)
    {
        Envelope out = reply(in, MsgType::CancelRejected);
        out.body.cancel_rejected.identity = id;
        out.body.cancel_rejected.reason = reason;
        m_emit(out);
    }

    Envelope reply(const Envelope &in, MsgType type)
    {
        Envelope out{};
        out.seq = ++m_outSeq;
        out.ts_ns = in.ts_ns; // carry the strategy's timestamp for round-trip timing
        out.type = type;
        return out;
    }

    Venue &m_venue;
    const InstrumentMap &m_instruments;
    RiskLimits m_limits;
    Emit m_emit;
    std::unordered_map<OrderId, LiveOrder> m_live;
    std::uint64_t m_outSeq = 0;
    std::uint64_t m_venueSeq = 0;
};

} // namespace Moocow::Kalshi
