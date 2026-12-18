#pragma once

#include <cstdint>
#include <iostream>
#include <memory>

#include <moocow/affinity.hpp>
#include <moocow/messages.hpp>
#include <moocow/order.hpp>
#include <moocow/pool_allocator.hpp>
#include <moocow/shm_manager.hpp>
#include <moocow/spsc_queue.hpp>

namespace Moocow
{

class OrderManager
{
    using Q = SPSCQueue<Envelope, 4096>;
    static constexpr std::size_t SUPPORTED_ORDERS = 4096;

  public:
    OrderManager()
        : m_allocator(std::make_unique<PoolAllocator<Order, SUPPORTED_ORDERS>>()),
          m_stratToOmRegion(ShmRegion::create("moocow_strat1_to_om", region_bytes<Q>())),
          m_fromStrat(create_in<Q>(m_stratToOmRegion)),
          m_omToStratRegion(ShmRegion::create("moocow_om_to_strat1", region_bytes<Q>())),
          m_toStrat(create_in<Q>(m_omToStratRegion)),
          m_omToGatewayRegion(ShmRegion::create("om_to_kalshi_gateway", region_bytes<Q>())),
          m_toGateway(create_in<Q>(m_omToGatewayRegion)),
          m_gatewayToOmRegion(ShmRegion::create("kalshi_gateway_to_om", region_bytes<Q>())),
          m_fromGateway(create_in<Q>(m_gatewayToOmRegion))
    {
    }

    void run()
    {
        std::cout << "====Order Manager Active====" << std::endl;

        Envelope envelopeIn;

        while (true)
        {
            if (m_fromStrat.try_pop(envelopeIn))
            {
                switch (envelopeIn.type)
                {
                case MsgType::NewOrder:
                    onNewOrder(envelopeIn);
                    break;
                default:
                    break;
                }
            }

            // Gateway acks/fills will be handled here later via m_fromGateway
        }
    }

  private:
    void reject(const NewOrderMsg &msg, std::uint64_t ts_ns)
    {
        Envelope out{};
        out.seq = ++m_outSeq;
        out.ts_ns = ts_ns;
        out.type = MsgType::OrderRejected;
        out.body.rejected.identity = msg.identity;
        out.body.rejected.reason = RejectReason::RiskLimit;
        m_toStrat.try_push(out);
    }

    void onNewOrder(const Envelope &envelopeIn)
    {
        const NewOrderMsg &msg = envelopeIn.body.new_order;

        Order *o = m_allocator->allocate();
        if (!o) [[unlikely]]
        {
            reject(msg, envelopeIn.ts_ns);
            return;
        }

        o->identity = msg.identity;
        o->instrument = msg.instrument;
        o->quantity = msg.quantity;
        o->filled_qty = 0;
        o->price = msg.price;
        o->account = msg.account;
        o->venue = msg.venue;
        o->side = msg.side;
        o->outcome = msg.outcome;
        o->ord_type = msg.ord_type;
        o->tif = msg.tif;
        o->status = OrderStatus::New;
        o->ts_ns_time_created = o->ts_ns_last_updated = envelopeIn.ts_ns;

        // Forward the order to the gateway
        Envelope toGw{};
        toGw.seq = ++m_gwSeq;
        toGw.type = MsgType::NewOrder;
        toGw.ts_ns = envelopeIn.ts_ns;
        toGw.body.new_order = msg;

        if (m_toGateway.try_push(toGw))
        {
            Envelope out{};
            out.seq = ++m_outSeq;
            out.ts_ns = envelopeIn.ts_ns;
            out.type = MsgType::OrderAccepted;
            out.body.accepted.identity = msg.identity;
            m_toStrat.try_push(out);
        }
        else
        {
            reject(msg, envelopeIn.ts_ns);
        }

        // No fills/cancels yet, so free immediately. Later: store in
        // m_liveOrders here and free on fill/cancel instead.
        m_allocator->deallocate(o);
    }

    std::unique_ptr<PoolAllocator<Order, SUPPORTED_ORDERS>> m_allocator;

    static_assert((SUPPORTED_ORDERS & (SUPPORTED_ORDERS - 1)) == 0, "power of 2 for mask indexing");
    static constexpr std::size_t m_kLiveMask = SUPPORTED_ORDERS - 1;
    Order *m_liveOrders[SUPPORTED_ORDERS]{};

    // Declaration order must match the initializer list
    ShmRegion m_stratToOmRegion;
    Q &m_fromStrat;
    ShmRegion m_omToStratRegion;
    Q &m_toStrat;
    ShmRegion m_omToGatewayRegion;
    Q &m_toGateway;
    ShmRegion m_gatewayToOmRegion;
    Q &m_fromGateway;

    std::uint64_t m_outSeq = 0;
    std::uint64_t m_gwSeq = 0;
};

} // namespace Moocow