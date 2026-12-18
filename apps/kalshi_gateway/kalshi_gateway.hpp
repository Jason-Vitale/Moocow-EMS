#pragma once

#include "order_handler.hpp"

#include <moocow/affinity.hpp>
#include <moocow/messages.hpp>
#include <moocow/shm_manager.hpp>
#include <moocow/spsc_queue.hpp>

#include <cstdint>
#include <iostream>

namespace Moocow
{

// Spins on the OM's queue and hands each message to the order handler, which
// talks to Kalshi (or the simulator) and pushes the answers back to the OM.
class KalshiGateway
{
    using Q = SPSCQueue<Envelope, 4096>;

    struct ToOm
    {
        KalshiGateway *gw;
        void operator()(const Envelope &e) const { gw->pushToOm(e); }
    };

  public:
    KalshiGateway(Kalshi::Venue &venue, const Kalshi::InstrumentMap &instruments,
                  Kalshi::RiskLimits limits)
        : m_fromOm(ShmRegion::attach("om_to_kalshi_gateway")), m_consumer(attach_to<Q>(m_fromOm)),
          m_toOm(ShmRegion::attach("kalshi_gateway_to_om")), m_producer(attach_to<Q>(m_toOm)),
          m_handler(venue, instruments, limits, ToOm{this})
    {
    }

    void run()
    {
        std::cout << "====Kalshi Gateway====" << std::endl;

        Envelope in;
        while (true)
        {
            if (m_consumer.try_pop(in))
                m_handler.onMessage(in);
        }
    }

  private:
    void pushToOm(const Envelope &e)
    {
        // Never block the loop on the OM. The OM doesn't drain this queue yet,
        // so once it fills we count the drops and say so once.
        if (!m_producer.try_push(e) && m_dropped++ == 0)
            std::cerr << "[kalshi] OM queue full, dropping replies\n";
    }

    // Declaration order must match the initializer list
    ShmRegion m_fromOm;
    Q &m_consumer;
    ShmRegion m_toOm;
    Q &m_producer;
    Kalshi::OrderHandler<ToOm> m_handler;
    std::uint64_t m_dropped = 0;
};

} // namespace Moocow
